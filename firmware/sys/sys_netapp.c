#include "sys_netapp.h"
#include <string.h>

static sys_rng_t *g_rng;
static uint32_t   g_fallback;

void sys_netapp_bind_rng(sys_rng_t *g) { g_rng = g; }

/* lwIP: Zufall. Ohne Quelle (nie im Betrieb, das Netz wird dann nicht gestartet) kommt ein Zaehler, kein Geheimnis. */
uint32_t edge_rand(void)
{
    uint32_t v;

    if (g_rng != 0 && sys_rng_u32(g_rng, &v) == 0) return v;
    g_fallback = g_fallback * 1664525u + 1013904223u;
    return g_fallback;
}

const char *sys_netapp_state_name(sys_na_state_t s)
{
    switch (s) {
    case NA_OFF_NOCONFIG: return "aus: Konfiguration fehlt";
    case NA_OFF_NOBLOB:   return "aus: Chipfirmware fehlt";
    case NA_OFF_NORNG:    return "aus: Zufallsquelle gesperrt";
    case NA_OFF_DRIVER:   return "aus: Treiber lehnt ab";
    case NA_ON:           return "an";
    default:              return "speichert";
    }
}

static void say(sys_netapp_t *a, const char *s) { a->p.puts(a->p.ctx, s); }

static void put_u32(sys_netapp_t *a, uint32_t v)
{
    char b[11];
    int  i = 10;

    b[i] = '\0';
    do { b[--i] = (char)('0' + v % 10u); v /= 10u; } while (v != 0u);
    say(a, &b[i]);
}

static const char *bcm_state_name(bcm_state_t s)
{
    static const char *const n[] = {"OFF", "BOOT", "CONFIG", "READY", "JOINING", "UP", "FAILED", "LOCKED"};
    return (unsigned)s < sizeof n / sizeof n[0] ? n[s] : "?";
}

static void stop_net(sys_netapp_t *a)
{
    if (a->net.running) edge_net_stop(&a->net);
}

/* Konfiguration laden und, wenn alles stimmt, das Netz starten. Gibt nie Zugangsdaten aus. */
static void try_start(sys_netapp_t *a)
{
    edge_config_t cfg;
    edge_blob_t   b;
    const uint8_t *fw = 0, *nv = 0;
    uint32_t      fl = 0, nl = 0;
    cfg_err_t     e;

    stop_net(a);
    e = cfg_load(a->p.flash, &cfg);
    if (e != CFG_OK || cfg_check(&cfg) != CFG_OK) { a->st = NA_OFF_NOCONFIG; goto out; }
    a->blob_err = (sys_blob_err_t)a->p.blob(a->p.ctx, &fw, &fl, &nv, &nl);
    if (a->blob_err != SYS_BLOB_OK) { a->st = NA_OFF_NOBLOB; goto out; }
    if (!sys_rng_ok(a->p.rng)) { a->st = NA_OFF_NORNG; goto out; }
    b.fw = fw; b.fw_len = fl; b.nvram = nv; b.nvram_len = nl;
    if (edge_net_start(&a->net, a->p.bus, &b, &cfg) != 0) { a->st = NA_OFF_DRIVER; goto out; }
    a->st = NA_ON;
    a->starts++;
out:
    cfg_wipe(&cfg, (uint32_t)sizeof cfg);
}

static void on_before(void *ctx)
{
    sys_netapp_t *a = (sys_netapp_t *)ctx;

    stop_net(a);
    a->st = NA_SAVING;
}
static void on_saved(void *ctx) { try_start((sys_netapp_t *)ctx); }
static void on_unlock(void *ctx)
{
    sys_netapp_t *a = (sys_netapp_t *)ctx;

    if (a->net.running) edge_net_unlock(&a->net);
}
static void on_status(void *ctx)
{
    sys_netapp_t *a = (sys_netapp_t *)ctx;

    say(a, "Netz: "); say(a, sys_netapp_state_name(a->st)); say(a, "\r\n");
    if (a->net.running) {
        say(a, "Treiber: "); say(a, bcm_state_name(a->net.drv.state));
        say(a, " Fehlstarts "); put_u32(a, a->net.drv.start_fails);
        say(a, " Ausfaelle "); put_u32(a, a->net.drv.fails); say(a, "\r\n");
    }
    say(a, "Zufall: "); say(a, sys_rng_ok(a->p.rng) ? "ok" : "GESPERRT");
    say(a, " Fehler "); put_u32(a, a->p.rng->errors); say(a, "\r\n");
    say(a, "Chipfirmware: "); say(a, a->blob_err == SYS_BLOB_OK ? "geprueft" : "nicht verwendbar"); say(a, "\r\n");
    if (a->p.extra_status != 0) a->p.extra_status(a->p.ctx, a->p.puts, a->p.ctx);
}

void sys_netapp_init(sys_netapp_t *a, const sys_netapp_ports_t *p)
{
    memset(a, 0, sizeof *a);
    a->p = *p;
    a->blob_err = SYS_BLOB_EMPTY;
    sys_netapp_bind_rng(p->rng);
    sys_lock_view_init(&a->lv);
    cfg_console_init(&a->con, p->flash, p->puts, a);
    a->con.ctx = a;
    a->con.saved = on_saved;
    a->con.unlock = on_unlock;
    a->con.before = on_before;
    a->con.status = on_status;
    try_start(a);
}

static uint32_t put_tenth(char *b, uint32_t pos, int32_t v)
{
    uint32_t m = v < 0 ? 0u - (uint32_t)v : (uint32_t)v, q = m / 10u;
    char     d[10];
    int      n = 0;

    if (v < 0) b[pos++] = '-';
    do { d[n++] = (char)('0' + q % 10u); q /= 10u; } while (q != 0u);
    while (n > 0) b[pos++] = d[--n];
    b[pos++] = '.';
    b[pos++] = (char)('0' + m % 10u);
    return pos;
}

int sys_netapp_measure(sys_netapp_t *a, int32_t temp_tenth_c, uint32_t hum_tenth_pct)
{
    char     j[40];
    uint32_t n = 0u;

    if (a->st != NA_ON) return -1;
    memcpy(j, "{\"t\":", 5u); n = 5u;
    n = put_tenth(j, n, temp_tenth_c);
    memcpy(j + n, ",\"h\":", 5u); n += 5u;
    n = put_tenth(j, n, (int32_t)hum_tenth_pct);
    j[n++] = '}';
    return edge_net_state(&a->net, (const uint8_t *)j, n);
}

void sys_netapp_char(sys_netapp_t *a, char c) { cfg_console_char(&a->con, c); }

void sys_netapp_step(sys_netapp_t *a, uint32_t now_ms)
{
    int         locked;
    bcm_lock_t  reason;
    char        lines[3][SYS_LV_LINE];
    uint32_t    i;

    if (a->st == NA_ON && !sys_rng_ok(a->p.rng)) {      /* Quelle ausgefallen: Netz sofort beenden */
        stop_net(a);
        a->st = NA_OFF_NORNG;
    }
    if (a->st == NA_ON) edge_net_step(&a->net, now_ms);
    locked = a->st == NA_ON && a->net.drv.state == BCM_ST_LOCKED;
    reason = locked ? a->net.drv.lock : BCM_LOCK_NONE;
    if (sys_lock_view_update(&a->lv, locked ? BCM_ST_LOCKED : BCM_ST_OFF, reason, a->p.puts, a->p.ctx)) {
        sys_lock_text(locked, reason, lines);
        for (i = 0; i < 3u; i++) { memcpy(a->oled_last[i], lines[i], SYS_LV_LINE); }
        if (a->p.oled != 0) a->p.oled(a->p.ctx, (const char (*)[SYS_LV_LINE])a->oled_last);
    }
    if (a->p.led != 0) a->p.led(a->p.ctx, sys_lock_led(locked, reason, now_ms));
}
