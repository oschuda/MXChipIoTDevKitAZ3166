#include "sys_netapp.h"
#include <string.h>
#include "discovery.h"
#include "edge_version.h"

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
    case NA_HALTING:      return "wird abgeschaltet (Sensorabbruch)";
    case NA_HALTED:       return "aus: Sensorabbruch";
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
    a->options = 0u;
    if (a->halt) { a->st = NA_HALTED; return; }         /* nach einem Sensorabbruch startet nichts mehr */
    e = cfg_load(a->p.flash, &cfg);
    if (e != CFG_OK || cfg_check(&cfg) != CFG_OK) { a->st = NA_OFF_NOCONFIG; goto out; }
    a->options = (uint8_t)(cfg.options & CFG_OPT_ALL);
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

    say(a, "Firmware: " EDGE_VERSION_TAG "\r\n");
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

static uint32_t put_uint(char *b, uint32_t pos, uint32_t v)
{
    char d[10];
    int  n = 0;

    do { d[n++] = (char)('0' + v % 10u); v /= 10u; } while (v != 0u);
    while (n > 0) b[pos++] = d[--n];
    return pos;
}

static uint32_t put_climate(char *j, int32_t temp_tenth_c, uint32_t hum_tenth_pct)
{
    uint32_t n;

    memcpy(j, "{\"v\":1,\"t\":", 11u); n = 11u;
    n = put_tenth(j, n, temp_tenth_c);
    memcpy(j + n, ",\"h\":", 5u); n += 5u;
    return put_tenth(j, n, (int32_t)hum_tenth_pct);
}

int sys_netapp_measure(sys_netapp_t *a, int32_t temp_tenth_c, uint32_t hum_tenth_pct)
{
    char     j[40];
    uint32_t n;

    if (a->st != NA_ON) return -1;
    n = put_climate(j, temp_tenth_c, hum_tenth_pct);
    j[n++] = '}';
    return edge_net_state(&a->net, (const uint8_t *)j, n);
}

/* ,"<key>":<Zahl> anhaengen */
static uint32_t put_field(char *j, uint32_t n, const char *key, uint32_t v)
{
    uint32_t l = (uint32_t)strlen(key);

    j[n++] = ',';
    j[n++] = '"';
    memcpy(j + n, key, l); n += l;
    j[n++] = '"';
    j[n++] = ':';
    return put_uint(j, n, v);
}

int sys_netapp_measure_gases(sys_netapp_t *a, int32_t temp_tenth_c, uint32_t hum_tenth_pct, const sys_gas_t *g)
{
    char     j[160];
    uint32_t n;

    if (a->st != NA_ON) return -1;
    n = put_climate(j, temp_tenth_c, hum_tenth_pct);
    if (g != 0 && g->has_sgp30) {
        n = put_field(j, n, "c", g->eco2_ppm);
        n = put_field(j, n, "o", g->tvoc_ppb);
    }
    if (g != 0 && g->has_mgas) {
        n = put_field(j, n, "no2", g->no2);
        n = put_field(j, n, "eth", g->eth);
        n = put_field(j, n, "voc", g->voc);
        n = put_field(j, n, "co", g->co);
    }
    j[n++] = '}';
    return edge_net_state(&a->net, (const uint8_t *)j, n);
}

unsigned sys_netapp_options(const sys_netapp_t *a) { return a->options; }

void sys_netapp_char(sys_netapp_t *a, char c) { cfg_console_char(&a->con, c); }

void sys_netapp_halt(sys_netapp_t *a)
{
    a->halt = 1u;
}

int sys_netapp_quiet(const sys_netapp_t *a) { return !a->net.running; }

static void halt_finish(sys_netapp_t *a)
{
    if (a->net.running) {
        edge_net_stop(&a->net);
        (void)a->p.bus->power(a->p.bus->ctx, 0);        /* in jedem Zustand des Treibers: PA9 low */
        say(a, "WLAN-Chip aus\r\n");
    }
    a->st = NA_HALTED;
}

/* Ein Schritt des Abschaltens. Der Netzautomat (net_tick) laeuft nur, solange "offline" noch hinaus muss. */
static void halt_step(sys_netapp_t *a, uint32_t now_ms)
{
    static const uint8_t off[] = "offline";
    bcm_drv_t           *d = &a->net.drv;

    if (a->st == NA_HALTED) return;
    if (!a->net.running) { halt_finish(a); return; }
    if (a->halt_phase == 0u) {
        say(a, "Sensorabbruch: Netz wird abgeschaltet\r\n");
        a->st = NA_HALTING;
        a->t_halt = now_ms;
        /* Ohne Verbindung gibt es nichts abzumelden, und ein noch aus- oder startender Chip wird nicht erst hochgefahren */
        if (!bcm_drv_is_up(d)) { halt_finish(a); return; }
        a->halt_phase = 1u;
    }
    if (now_ms - a->t_halt >= SYS_HALT_MAX_MS) { halt_finish(a); return; }
    if (a->halt_phase == 1u) {                          /* "offline", solange die Verbindung steht */
        if (net_mqtt_state(&a->net.net) == MQTT_ST_CONNECTED) {
            if (a->halt_sent == 0u) {
                if (net_enqueue(&a->net.net, a->net.disc.avail_topic, off, (uint32_t)sizeof off - 1u, 1) == 0) a->halt_sent = 1u;
            } else if (a->net.net.mqtt.ob_count == 0u) {
                if (a->halt_sent == 1u) { a->halt_sent = 2u; a->t_phase = now_ms; }
                else if (now_ms - a->t_phase >= SYS_HALT_SEND_MS) a->halt_phase = 2u;
            }
            if (a->halt_phase == 1u) { edge_net_step(&a->net, now_ms); return; }
        }
        a->halt_phase = 2u;
    }
    if (a->halt_phase == 2u) {                          /* MQTT schliessen, WLAN abmelden */
        mqtt_disable(&a->net.net.mqtt, &ip_port_mqtt);
        wifi_disable(&a->net.net.wifi, &a->net.wifi);
        a->t_phase = now_ms;
        a->halt_phase = 3u;
    }
    bcm_drv_step(d, now_ms);
    ip_port_step(now_ms, bcm_drv_is_up(d), d->mac);
    if ((d->state == BCM_ST_READY && !d->leave_pending && d->cmd == 0u) || d->state >= BCM_ST_FAILED || d->state == BCM_ST_OFF ||
        now_ms - a->t_phase >= SYS_HALT_LEAVE_MS) {
        halt_finish(a);
    }
}

void sys_netapp_step(sys_netapp_t *a, uint32_t now_ms)
{
    int         locked;
    bcm_lock_t  reason;
    char        lines[3][SYS_LV_LINE];
    uint32_t    i;

    if (a->halt) {                                      /* Anzeige der Sperre ruht: "entsperren" wirkt nicht mehr */
        halt_step(a, now_ms);
        if (a->p.led != 0) a->p.led(a->p.ctx, 0);
        return;
    }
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
