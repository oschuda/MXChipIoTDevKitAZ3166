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

/* WPA2-Anmeldung: nur gepruefter Zufall, sonst keine Verbindung */
int edge_random(uint8_t *out, uint32_t len)
{
    uint32_t v = 0u, i;

    for (i = 0u; i < len; i++) {
        if (i % 4u == 0u && (g_rng == 0 || sys_rng_u32(g_rng, &v) != 0)) return -1;
        out[i] = (uint8_t)(v >> (8u * (i % 4u)));
    }
    return 0;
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
    if (a->halt) { a->st = NA_HALTED; return; }         /* nach Sensorabbruch oder Neustartbefehl startet nichts mehr */
    e = cfg_load(a->p.flash, &cfg);
    if (e != CFG_OK || cfg_check(&cfg) != CFG_OK) { a->st = NA_OFF_NOCONFIG; goto out; }
    a->options = (uint8_t)(cfg.options & CFG_OPT_ALL);
    a->blob_err = (sys_blob_err_t)a->p.blob(a->p.ctx, &fw, &fl, &nv, &nl);
    a->chip_fw_len = a->blob_err == SYS_BLOB_OK ? fl : 0u;
    if (a->blob_err != SYS_BLOB_OK) { a->st = NA_OFF_NOBLOB; goto out; }
    a->nv_factory = nv != fw + ((fl + 3u) & ~3u);
    if (!sys_rng_ok(a->p.rng)) { a->st = NA_OFF_NORNG; goto out; }
    b.fw = fw; b.fw_len = fl; b.nvram = nv; b.nvram_len = nl;
    if (a->shared.restart.code == 0u) a->shared.restart.code = (uint16_t)(1u + edge_rand() % 0xFFFFu);     /* einmal je Startvorgang */
    if (edge_net_start(&a->net, a->p.bus, &b, &cfg, &a->shared) != 0) { a->st = NA_OFF_DRIVER; goto out; }
    a->st = NA_ON;
    a->mode = 1u;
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
static void on_restart(void *ctx) { restart_local(&((sys_netapp_t *)ctx)->shared.restart); }
typedef struct {
    const char *name;
    uint32_t    v;
} pair_t;

/* Namen mit Zahlen, dann Zeilenende */
static void put_pairs(sys_netapp_t *a, const pair_t *p, uint32_t n)
{
    for (; n != 0u; n--, p++) {
        say(a, p->name);
        put_u32(a, p->v);
    }
    say(a, "\r\n");
}
#define PAIRS(a, p) put_pairs(a, p, (uint32_t)(sizeof (p) / sizeof (p)[0]))

static void status_v6(sys_netapp_t *a)
{
    static const char *const mc[] = { "offen", "ok", "ABGELEHNT" }, *const st[] = { "", " wird geprueft", " gueltig", " DOPPELT" };
    char        t[IP6_TEXT];
    uint32_t    i;
    ip6_state_t s;

    if (!a->net.running || (a->options & CFG_OPT_IPV6) == 0u) {
        say(a, "IPv6: aus\r\n");
        return;
    }
    say(a, "IPv6: ein Multicast "); say(a, mc[a->net.drv.mcast]);
    say(a, " Modbus gesperrt "); put_u32(a, modbus_tcp_stats()->blocked);
    for (i = 0u; i < IP6_ADDRS; i++) {
        s = ip_port_addr6(i, t);
        if (s != IP6_NONE) {
            say(a, " Adresse "); say(a, t); say(a, st[s]);
        }
    }
    say(a, "\r\n");
}

static void status_net(sys_netapp_t *a)
{
    static const char *const sub[] = { "keins", "ausstehend", "angenommen", "ABGELEHNT" };
    const modbus_tcp_stats_t *m = modbus_tcp_stats();
    const ip_stats_t         *s = ip_port_stats();
    ip_buffers_t              b;
    char                      t[LED_TEXT_MAX];

    say(a, "Modbus: ");
    if (!a->net.running || (a->options & CFG_OPT_MODBUS) == 0u) {
        say(a, "aus\r\n");
    } else {
        const pair_t t1[] = { { " Gegenstellen ", m->conns }, { " Anfragen ", m->requests }, { " Ausnahmen ", m->exceptions },
                              { " abgewiesen ", m->refused }, { " getrennt ", m->dropped } };

        say(a, m->listening ? "Port 502 offen" : "Port 502 ZU");
        PAIRS(a, t1);
    }
    status_v6(a);
    (void)led_ctl_text(&a->shared.led, LED_IT_COLOR, t);
    say(a, "LED: gelb "); say(a, a->shared.led.user ? "ein" : "aus");
    say(a, " RGB "); say(a, a->shared.led.rgb ? "ein" : "aus");
    say(a, " Farbe "); say(a, t);
    say(a, " MQTT-Abo "); say(a, a->net.running ? sub[s->sub] : sub[0]);
    ip_port_buffers(&b);
    {
        const pair_t t2[] = { { " Befehle ", s->cmd_ok }, { " ungueltig ", s->cmd_bad } };
        const pair_t t4[] = { { "MQTT: Verbindungen ", net_mqtt_connects(&a->net.net) }, { " Messwerte ersetzt ", mqtt_dropped(&a->net.net.mqtt) },
                              { " Meldungen verworfen ", mqtt_lost(&a->net.net.mqtt) } };
        const pair_t t3[] = { { "Netzpuffer: Heap max ", b.heap_max }, { " von ", b.heap_size }, { " Empfang max ", b.rx_max }, { " von ", b.rx_size },
                              { " Fehler Heap ", b.heap_err }, { " Empfang ", b.rx_err }, { " Segmente ", b.seg_err }, { " Verbindungen ", b.pcb_err },
                              { " verworfen ein ", s->rx_dropped }, { " aus ", s->tx_dropped } };

        PAIRS(a, t2);
        say(a, "Fernneustart: ");
        if (!a->net.running || !a->shared.restart.on) {
            say(a, "aus\r\n");
        } else {
            const pair_t t5[] = { { " abgelehnt ", a->shared.restart.rejected } };

            say(a, a->shared.values.uptime_s < RS_LOCK_S ? "Sperrzeit" : "bereit");
            say(a, " MQTT-Abo "); say(a, sub[s->sub2]);
            PAIRS(a, t5);
        }
        say(a, "Fernleistung: MQTT ");
        if (!a->net.running || (!a->shared.txp.mqtt && !a->shared.txp.modbus)) {
            say(a, "aus Modbus aus\r\n");
        } else {
            const txp_ctl_t *x = &a->shared.txp;
            const pair_t t6[] = { { " angefordert ", x->requested }, { " wirksam ", x->target }, { " Chip ", x->read }, { " bestaetigt ", x->lkg },
                                  { " Grenze ", x->cap }, { " Nummer ", x->id }, { " abgelehnt ", x->rejected }, { " Rueckfaelle ", x->rollbacks } };

            say(a, x->mqtt ? "ein, Abo " : "aus"); if (x->mqtt) say(a, sub[s->sub3]);
            say(a, x->modbus ? " Modbus ein " : " Modbus aus ");
            say(a, txp_state_name(x->state)); say(a, " "); say(a, txp_reason_name(x->reason));
            PAIRS(a, t6);
        }
        PAIRS(a, t4);
        PAIRS(a, t3);
    }
}

static void put_dump(sys_netapp_t *a, int text);

/* Warum die Verbindung zuletzt endete. Die Zahlen erklaert docs/wlan-diagnose.md. */
static void put_wlan(sys_netapp_t *a)
{
    const bcm_drv_t *d = &a->net.drv;
    const pair_t     t[] = { { "WLAN: Ausfaelle gesamt ", d->fail_total }, { " Grund ", (uint32_t)d->fail_err }, { " Schritt ", d->fail_step },
                             { " Zustand ", (uint32_t)d->fail_state }, { " Abmeldungen ", d->link_lost }, { " Ereignis ", d->down_event },
                             { " Status ", d->down_status }, { " Grund ", d->down_reason }, { " Nachfragen ", d->checks },
                             { " wiederholt ", d->resends }, { " verworfen ", d->rx_bad } };

    const pair_t     r[] = { { "Bus: erholt ", d->rec_ok[0] }, { " beim zweiten Mal ", d->rec_ok[1] }, { " nicht erholt ", d->rec_fail },
                             { " Abbruch gescheitert ", d->rec_abort_fail }, { " Register ", d->rec_reg }, { " bereit ", d->rec_ready },
                             { " Takt ", d->rec_clock }, { " Statusbyte ", d->rec_byte }, { " Nachrichten ", d->mail_n }, { " letzte ", d->mail } };

    const pair_t     e[] = { { "Empfang: gemeldet ", d->rx_n[0] }, { " Fehler ", d->rx_f[0] }, { " Folge ", d->rx_n[1] }, { " Fehler ", d->rx_f[1] },
                             { " ohne Meldung ", d->rx_n[2] }, { " Fehler ", d->rx_f[2] }, { " Inhalt Fehler ", d->rx_pay_f }, { " gefunden ", d->rx_found },
                             { " verworfen ", d->flush_ok }, { " offen ", d->flush_open }, { " Status ", d->rx_f_st }, { " Rest ", d->rx_f_left } };

    PAIRS(a, t);
    PAIRS(a, r);
    PAIRS(a, e);
    if (a->p.bus_status != 0) a->p.bus_status(a->p.ctx, a->p.puts, a->p.ctx);
    put_dump(a, 0);
}

/* Was der Chip beim letzten Ausfall hinterlassen hat (bcm_dump_t). text = 1: mit seinem Protokoll, sonst nur die Kennzahlen. */
static void put_dump(sys_netapp_t *a, int text)
{
    const bcm_dump_t *u = &a->net.drv.dump;
    const pair_t      t[] = { { "Chipspeicher: Stand ", u->st }, { " Zeiger ", u->ptr }, { " Merker ", u->sh[0] }, { " Zeile ", u->sh[4] },
                              { " Absturz Art ", u->trap[0] }, { " Stelle ", u->trap[19] }, { " von ", u->trap[18] }, { " Stapel ", u->trap[17] },
                              { " Zeichen ", u->n }, { " Schritt ", u->step } };
    char              c[2] = { '\0', '\0' };
    uint32_t          i;
    int               start = 1;

    PAIRS(a, t);
    if (!text) return;
    if (u->expr[0] != '\0') { say(a, "Chip! "); say(a, u->expr); say(a, "\r\n"); }
    for (i = 0u; i < u->n; i++) {
        if (start) say(a, "Chip> ");
        start = u->text[i] == '\n';
        c[0] = u->text[i];
        say(a, start ? "\r\n" : c);
    }
    if (!start) say(a, "\r\n");
}

/* Meldet jeden Ausfall, jede Abmeldung, jede Erholung des Busses und jeden gescheiterten Empfang einmal von selbst, damit ein Mitschnitt den Zeitpunkt zeigt */
static void report_wlan(sys_netapp_t *a)
{
    const bcm_drv_t *d = &a->net.drv;

    uint32_t         rec = d->rec_ok[0] + d->rec_ok[1] + d->rx_f[0] + d->rx_f[1] + d->rx_f[2] + d->rx_pay_f;

    if (d->dump.fresh != 0u) { a->net.drv.dump.fresh = 0u; put_dump(a, 1); }
    if (d->flush != 0u) return;                         /* erst melden, wenn feststeht, ob der Chip den Rahmen verworfen hat */
    if (d->fail_total > a->seen_fail || d->link_lost > a->seen_lost || rec > a->seen_rec) put_wlan(a);
    a->seen_rec = rec;
    a->seen_fail = d->fail_total;                       /* nach einem Neustart des Netzes beginnen die Zaehler bei 0 */
    a->seen_lost = d->link_lost;
}

/* Eigene WPA2-Anmeldung, seit der letzten Verbindung. Letzte: 1 = Nachricht 1, 3 = Nachricht 3, 5 = Gruppenschluessel;
 * Grund: wpa2_err_t der letzten verworfenen Nachricht */
static void put_wpa(sys_netapp_t *a)
{
    const bcm_drv_t *d = &a->net.drv;
    const pair_t     t[] = { { "WPA2: letzte ", d->wpa.last }, { " N1 ", d->wpa.n1 }, { " N3 ", d->wpa.n3 }, { " Gruppe ", d->wpa.n5 },
                             { " verworfen ", d->wpa.bad }, { " Grund ", d->wpa.err }, { " Kennwort ", d->pmk }, { " Schritte ", d->pmk_steps } };

    PAIRS(a, t);
}

static void on_status(void *ctx)
{
    sys_netapp_t *a = (sys_netapp_t *)ctx;

    say(a, "Firmware: " EDGE_VERSION_TAG "\r\n");
    if (a->p.start != 0) { say(a, "Start: "); say(a, a->p.start); say(a, "\r\n"); }
    say(a, "Netz: "); say(a, a->st >= NA_HALTING && a->halt == 2u ? "wird abgeschaltet (Neustart)" : sys_netapp_state_name(a->st)); say(a, "\r\n");
    say(a, "Verbunden: "); say(a, sys_netapp_link_tag(a));
    say(a, "\r\nLaufzeit: "); put_u32(a, a->shared.values.uptime_s); say(a, "\r\n");
    if (a->net.running) {
        say(a, "Treiber: "); say(a, bcm_state_name(a->net.drv.state));
        say(a, " Fehlstarts "); put_u32(a, a->net.drv.start_fails);
        say(a, " Ausfaelle "); put_u32(a, a->net.drv.fails); say(a, "\r\n");
        put_wlan(a);
        put_wpa(a);
    }
    say(a, "Zufall: "); say(a, sys_rng_ok(a->p.rng) ? "ok" : "GESPERRT");
    say(a, " Fehler "); put_u32(a, a->p.rng->errors); say(a, "\r\n");
    say(a, "Chipfirmware: "); say(a, a->blob_err == SYS_BLOB_OK ? "geprueft" : "nicht verwendbar");
    if (a->chip_fw_len == SYS_BLOB_EXT_LEN) say(a, ", externer Flash");
    say(a, "\r\n");
    say(a, "Chipdaten: Firmware Byte "); put_u32(a, a->chip_fw_len); say(a, " Kalibrierdaten ");
    say(a, a->blob_err == SYS_BLOB_OK ? (a->nv_factory ? "Werksbestand" : "Chipbereich") :
           a->blob_err == SYS_BLOB_NO_NVRAM ? "nicht gefunden" : "ungeprueft"); say(a, "\r\n");
    status_net(a);
    if (a->p.extra_status != 0) a->p.extra_status(a->p.ctx, a->p.puts, a->p.ctx);
}

void sys_netapp_init(sys_netapp_t *a, const sys_netapp_ports_t *p)
{
    memset(a, 0, sizeof *a);
    a->p = *p;
    a->blob_err = SYS_BLOB_EMPTY;
    led_ctl_init(&a->shared.led);
    a->shared.values.age_s = 0xFFFFu;
    sys_netapp_bind_rng(p->rng);
    sys_lock_view_init(&a->lv);
    cfg_console_init(&a->con, p->flash, p->puts, a);
    a->con.ctx = a;
    a->con.saved = on_saved;
    a->con.unlock = on_unlock;
    a->con.before = on_before;
    a->con.status = on_status;
    a->con.restart = on_restart;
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
    return sys_netapp_measure_gases(a, temp_tenth_c, hum_tenth_pct, 0);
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
    const mb_values_t *v = &a->shared.values;
    char     j[192];
    uint32_t n;

    if (a->st != NA_ON) return -1;
    n = put_climate(j, temp_tenth_c, hum_tenth_pct);
    if ((v->valid & MB_V_PRESS) != 0u) {
        memcpy(j + n, ",\"p\":", 5u);
        n = put_tenth(j, n + 5u, v->press_tenth_hpa);
    }
    if ((v->valid & MB_V_RSSI) != 0u) {                 /* immer negativ */
        memcpy(j + n, ",\"rssi\":-", 9u);
        n = put_uint(j, n + 9u, (uint32_t)-v->rssi_dbm);
    }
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

static int16_t to_i16(int32_t v)                /* 0x8000 bleibt dem Hinweis "ungueltig" vorbehalten */
{
    return (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
}
static uint16_t to_u16(uint32_t v) { return (uint16_t)(v > 0xFFFFu ? 0xFFFFu : v); }

/* ,"<key>":[x,y,z] */
static uint32_t put_vec(char *j, uint32_t n, const char *key, const int32_t v[3], int tenth)
{
    uint32_t i;

    memcpy(j + n, ",\"", 2u);
    memcpy(j + n + 2u, key, 3u);
    memcpy(j + n + 5u, "\":", 2u);
    n += 7u;
    for (i = 0u; i < 3u; i++) {
        j[n++] = i == 0u ? '[' : ',';
        if (tenth) {
            n = put_tenth(j, n, v[i]);
            continue;
        }
        if (v[i] < 0) j[n++] = '-';
        n = put_uint(j, n, v[i] < 0 ? 0u - (uint32_t)v[i] : (uint32_t)v[i]);
    }
    j[n++] = ']';
    return n;
}

/* {"v":1,"acc":[mg],"gyr":[Grad/s],"mag":[mG]}. Was nicht gueltig ist, fehlt. Hoechstens 3 * 45 + 7 Zeichen */
static void send_motion(sys_netapp_t *a, const sys_sample_t *s)
{
    char     j[160];
    uint32_t n = 6u;

    if (a->st != NA_ON || (!s->lsm_ok && !s->gyr_ok && !s->lis_ok)) return;
    memcpy(j, "{\"v\":1", 6u);
    if (s->lsm_ok) n = put_vec(j, n, "acc", s->acc_mg, 0);
    if (s->gyr_ok) n = put_vec(j, n, "gyr", s->gyr_tenth_dps, 1);
    if (s->lis_ok) n = put_vec(j, n, "mag", s->mag_mG, 0);
    j[n++] = '}';
    (void)edge_net_say(&a->net, "motion", (const uint8_t *)j, n, MQTT_OUTBOX_N);    /* nur bei leerer FIFO: der naechste Rahmen kommt */
}

void sys_netapp_key(sys_netapp_t *a, uint32_t key)
{
    a->shared.values.keys[key != 0u]++;
    if (a->st == NA_ON) (void)edge_net_say(&a->net, key != 0u ? "button/b" : "button/a", (const uint8_t *)"press", 5u, 2u);
}

/* Text ab pos, hoechstens 21 Zeichen je Zeile. Zeichen ausserhalb von ASCII werden zu '?' */
static uint32_t cat(char *l, uint32_t pos, const char *s)
{
    for (; *s != '\0' && pos < 21u; s++) l[pos++] = *s >= ' ' && *s <= '~' ? *s : '?';
    l[pos] = '\0';
    return pos;
}
/* Zahl, bis width mit Nullen aufgefuellt */
static uint32_t cat_num(char *l, uint32_t pos, uint32_t v, uint32_t width)
{
    char     b[12];
    uint32_t n = put_uint(b, 0u, v);

    b[n] = '\0';
    for (; n < width; n++) pos = cat(l, pos, "0");
    return cat(l, pos, b);
}

/* IPv6-Adresse auf zwei Zeilen, getrennt hinter einem Doppelpunkt: Eine ganze hat bis zu 39 Zeichen */
static void page_addr6(char l[2][22], const char *t, ip6_state_t s, const char *none)
{
    uint32_t n = 0u, k;

    l[1][0] = '\0';
    if (s == IP6_NONE) {
        (void)cat(l[0], 0u, none);
        return;
    }
    for (k = 0u; k < 21u && t[k] != '\0'; k++) {
        if (t[k] == ':') n = k + 1u;
    }
    if (t[k] == '\0') n = k;
    memcpy(l[0], t, n);
    l[0][n] = '\0';
    (void)cat(l[1], 0u, s == IP6_CHECKING ? "wird geprueft" : s == IP6_DUPLICATE ? "doppelt vergeben" : t + n);
}

/* Seite 4: oben fe80::, unten die ULA-Adresse, ohne sie die oeffentliche */
static void page_v6(const sys_netapp_t *a, char lines[4][22])
{
    char        t[IP6_TEXT], u[IP6_TEXT];
    ip6_state_t s, su;
    uint32_t    i;

    if (!a->net.running || (a->options & CFG_OPT_IPV6) == 0u) {
        (void)cat(lines[0], 0u, "IPv6 aus");
        lines[1][0] = lines[2][0] = lines[3][0] = '\0';
        return;
    }
    s = ip_port_addr6(0u, t);
    page_addr6(&lines[0], t, s, "IPv6 ---");
    s = ip_port_addr6(1u, t);
    for (i = 2u; i < IP6_ADDRS; i++) {
        su = ip_port_addr6(i, u);
        if (su != IP6_NONE && (s == IP6_NONE || (u[0] == 'F' && t[0] != 'F'))) {
            s = su;
            memcpy(t, u, sizeof t);
        }
    }
    page_addr6(&lines[2], t, s, "kein Praefix");
}

void sys_netapp_page(void *ctx, uint32_t page, char lines[4][22])
{
    static const char *const name[4] = { "IP ", "Maske ", "GW ", "DNS " };
    static const char  hex[] = "0123456789ABCDEF";
    const sys_netapp_t *a = (const sys_netapp_t *)ctx;
    const mb_values_t  *v = &a->shared.values;
    uint8_t  ip[16];
    uint32_t i, k, n, t = v->uptime_s;

    if (page == 4u) {
        page_v6(a, lines);
        return;
    }
    if (page == 2u) {
        if (ip_port_has_addr()) ip_port_info(ip);
        else memset(ip, 0, sizeof ip);
        for (i = 0u; i < 4u; i++) {
            n = cat(lines[i], 0u, name[i]);
            if ((ip[4u * i] | ip[4u * i + 1u] | ip[4u * i + 2u] | ip[4u * i + 3u]) == 0u) {
                (void)cat(lines[i], n, "---");
                continue;
            }
            for (k = 0u; k < 4u; k++) {
                if (k != 0u) n = cat(lines[i], n, ".");
                n = cat_num(lines[i], n, ip[4u * i + k], 0u);
            }
        }
        return;
    }
    n = cat(lines[0], 0u, "MAC ");
    if (a->net.running && a->net.drv.mac_ok) {
        for (k = 0u; k < 6u; k++) {
            char h[4] = { hex[a->net.drv.mac[k] >> 4], hex[a->net.drv.mac[k] & 15u], k < 5u ? ':' : '\0', '\0' };

            n = cat(lines[0], n, h);
        }
    } else {
        (void)cat(lines[0], n, "---");
    }
    n = cat(lines[1], 0u, "Laufzeit ");
    n = cat_num(lines[1], n, t / 86400u, 0u);
    n = cat_num(lines[1], cat(lines[1], n, "d "), t / 3600u % 24u, 2u);
    n = cat_num(lines[1], cat(lines[1], n, ":"), t / 60u % 60u, 2u);
    if (n < 19u) (void)cat_num(lines[1], cat(lines[1], n, ":"), t % 60u, 2u);
    n = cat(lines[2], 0u, "WLAN ");
    (void)cat(lines[2], n, a->net.running && a->net.net.wifi.cred.ssid[0] != '\0' ? a->net.net.wifi.cred.ssid : "---");
    n = cat(lines[3], 0u, "FW " EDGE_VERSION_STRING);
    if ((v->valid & MB_V_RSSI) != 0u) {
        n = cat_num(lines[3], cat(lines[3], n, "  -"), (uint32_t)-v->rssi_dbm, 0u);
        (void)cat(lines[3], n, " dBm");
    }
}

void sys_netapp_sample(sys_netapp_t *a, const sys_sample_t *s)
{
    int8_t       rssi = a->st == NA_ON ? a->net.drv.rssi : 0;
    mb_values_t *v = &a->shared.values;
    uint32_t     i;

    v->valid = (uint16_t)((s->hts_ok ? MB_V_CLIMATE : 0u) | (s->lsm_ok ? MB_V_ACC : 0u) | (s->lis_ok ? MB_V_MAG : 0u) |
                          (s->gas.has_sgp30 ? MB_V_SGP30 : 0u) | (s->gas.has_mgas ? MB_V_MGAS : 0u) |
                          (s->press_ok ? MB_V_PRESS : 0u) | (s->gyr_ok ? MB_V_GYRO : 0u) | (rssi != 0 ? MB_V_RSSI : 0u));
    v->press_tenth_hpa = to_u16(s->press_tenth_hpa);
    v->rssi_dbm = rssi;
    v->temp_tenth_c = to_i16(s->temp_tenth_c);
    v->hum_tenth_pct = to_u16(s->hum_tenth_pct);
    for (i = 0u; i < 3u; i++) {
        v->acc_mg[i] = to_i16(s->acc_mg[i]);
        v->mag_mG[i] = s->mag_mG[i];
        v->gyr_tenth_dps[i] = to_i16(s->gyr_tenth_dps[i]);
    }
    v->eco2_ppm = s->gas.eco2_ppm;
    v->tvoc_ppb = s->gas.tvoc_ppb;
    v->gas[0] = to_u16(s->gas.no2);
    v->gas[1] = to_u16(s->gas.eth);
    v->gas[2] = to_u16(s->gas.voc);
    v->gas[3] = to_u16(s->gas.co);
    if ((v->valid & (MB_V_CLIMATE | MB_V_ACC | MB_V_MAG)) != 0u) {
        v->age_s = 0u;
    }
    send_motion(a, s);
}

static void count_seconds(sys_netapp_t *a, uint32_t now_ms)
{
    mb_values_t *v = &a->shared.values;

    if (!a->has_sec) {
        a->has_sec = 1u;
        a->t_sec = now_ms;
    }
    while (now_ms - a->t_sec >= 1000u) {
        a->t_sec += 1000u;
        v->uptime_s++;
        if (v->age_s < 0xFFFEu) {
            v->age_s++;
        }
    }
}

static void show_leds(sys_netapp_t *a, int user, const uint8_t *mode)
{
    if (a->p.led != 0) a->p.led(a->p.ctx, user);
    if (a->p.rgb != 0) a->p.rgb(a->p.ctx, mode != 0 ? 1 : a->shared.led.rgb, mode != 0 ? mode : a->shared.led.color);
}

/* Eingeschaltete Protokolle: 0 nur MQTT, 1 nur Modbus, 2 beide. Einzige Quelle fuer RGB-LED und Display. */
static unsigned mode_index(const sys_netapp_t *a)
{
    return (a->options & CFG_OPT_MODBUS) == 0u ? 0u : (a->options & CFG_OPT_MQTT_OFF) != 0u ? 1u : 2u;
}

const char *sys_netapp_mode_tag(const sys_netapp_t *a)
{
    static const char tag[3][3] = { "MQ", "MB", "BI" };

    return a->st != NA_ON ? "--" : tag[mode_index(a)];
}

const char *sys_netapp_link_tag(const sys_netapp_t *a)
{
    static const char tag[4][3] = { "--", "MQ", "MB", "BI" };
    unsigned mq = net_mqtt_state(&a->net.net) == MQTT_ST_CONNECTED;
    unsigned mb = modbus_tcp_stats()->conns != 0u;

    return a->st != NA_ON ? "--" : tag[mq | mb << 1];   /* ohne WLAN sind beide Verbindungen schon beendet (ip_port.c) */
}

/* Statusanzeige: dunkel = ausgeschaltet, kurzer Blitz = eingeschaltet, wartet auf Verbindung, dauernd = verbunden */
static int lamp(int on, int linked, uint32_t now_ms)
{
    return on && (linked || now_ms % SYS_LAMP_PERIOD_MS < SYS_LAMP_FLASH_MS);
}

/* Gelb zeigt Modbus, bis die LED zum ersten Mal geschaltet wird. Danach gehoert sie der Gegenstelle. */
static int yellow(const sys_netapp_t *a, uint32_t now_ms)
{
    if (a->shared.led.taken) return a->shared.led.user;
    return lamp(a->st == NA_ON && (a->options & CFG_OPT_MODBUS) != 0u, modbus_tcp_stats()->conns != 0u, now_ms);
}

static void show_net(sys_netapp_t *a, int locked, uint32_t now_ms)
{
    int on = a->st == NA_ON;

    if (a->p.net_led == 0) return;
    a->p.net_led(a->p.ctx, lamp(on && !locked, ip_port_has_addr(), now_ms),
                 lamp(on && (a->options & CFG_OPT_MQTT_OFF) == 0u, net_mqtt_state(&a->net.net) == MQTT_ST_CONNECTED, now_ms));
}

/* Nach jedem Start des Netzes zeigt die RGB-LED kurz, welche Protokolle eingeschaltet sind. Der gemeldete LED-Zustand bleibt
 * davon unberuehrt, und wer die RGB-LED schaltet oder faerbt, sieht das sofort. NULL = keine Anzeige. */
static const uint8_t *mode_color(sys_netapp_t *a, uint32_t now_ms)
{
    static const uint8_t color[2][3] = { { 0u, 0u, 255u }, { 255u, 80u, 0u } };     /* MQTT, Modbus. Gruen gehoert dem WLAN */
    unsigned             i = mode_index(a);

    if (a->mode == 1u) {
        a->mode = 2u;
        a->t_mode = now_ms;
        a->mode_led = a->shared.led;
    }
    if (a->mode != 0u && (a->st != NA_ON || now_ms - a->t_mode >= SYS_MODE_MS ||
                          (led_ctl_diff(&a->mode_led, &a->shared.led) & (1u << LED_IT_RGB | 1u << LED_IT_COLOR)) != 0u)) {
        a->mode = 0u;
    }
    if (i == 2u) {                                      /* beide: im Wechsel */
        i = (now_ms - a->t_mode) / SYS_MODE_SWAP_MS & 1u;
    }
    return a->mode == 0u ? 0 : color[i];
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
        say(a, a->halt == 1u ? "Sensorabbruch" : "Neustart");
        say(a, ": Netz wird abgeschaltet\r\n");
        a->st = NA_HALTING;
        modbus_tcp_stop();                              /* keine Abfragen und keine LED-Befehle mehr */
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

/* Angenommene Anforderung ausfuehren. Der Reset kommt immer, auch wenn das Netz schon aus ist. */
static void restart_step(sys_netapp_t *a, uint32_t now_ms)
{
    uint32_t src = a->shared.restart.src;

    if (src == RS_NONE) return;
    if (a->restart == 0u) {
        say(a, "Neustart angefordert ueber "); say(a, restart_src_name(src)); say(a, "\r\n");
        a->restart = 1u;
        a->t_restart = now_ms;
    }
    if (a->restart == 1u && now_ms - a->t_restart >= SYS_RESTART_MS) {
        a->restart = 2u;
        if (a->halt == 0u) a->halt = 2u;
    }
    if (a->restart == 2u && a->st == NA_HALTED) {
        a->restart = 3u;
        a->t_restart = now_ms;
    }
    if (a->restart == 3u && now_ms - a->t_restart >= 20u) {     /* die letzten Zeichen sind auf dem Draht */
        a->restart = 4u;
        if (a->p.reset != 0) a->p.reset(a->p.ctx, RS_MARK | src);
    }
}

void sys_netapp_step(sys_netapp_t *a, uint32_t now_ms)
{
    int         locked;
    bcm_lock_t  reason;
    char        lines[3][SYS_LV_LINE];
    uint32_t    i;

    count_seconds(a, now_ms);
    restart_step(a, now_ms);
    if (a->halt) {                                      /* Anzeige der Sperre ruht: "entsperren" wirkt nicht mehr */
        led_ctl_off(&a->shared.led);                    /* vor halt_step: MQTT meldet das noch */
        halt_step(a, now_ms);
        led_ctl_off(&a->shared.led);                    /* ein Befehl in diesem Durchlauf aendert nichts */
        show_leds(a, 0, 0);
        show_net(a, 1, now_ms);                         /* st ist nicht mehr NA_ON: beide dunkel */
        return;
    }
    if (a->st == NA_ON && !sys_rng_ok(a->p.rng)) {      /* Quelle ausgefallen: Netz sofort beenden */
        stop_net(a);
        a->st = NA_OFF_NORNG;
    }
    if (a->st == NA_ON) edge_net_step(&a->net, now_ms);
    report_wlan(a);
    locked = a->st == NA_ON && a->net.drv.state == BCM_ST_LOCKED;
    reason = locked ? a->net.drv.lock : BCM_LOCK_NONE;
    if (sys_lock_view_update(&a->lv, locked ? BCM_ST_LOCKED : BCM_ST_OFF, reason, a->p.puts, a->p.ctx)) {
        sys_lock_text(locked, reason, lines);
        for (i = 0; i < 3u; i++) { memcpy(a->oled_last[i], lines[i], SYS_LV_LINE); }
        if (a->p.oled != 0) a->p.oled(a->p.ctx, (const char (*)[SYS_LV_LINE])a->oled_last);
    }
    show_leds(a, locked ? sys_lock_led(locked, reason, now_ms) : yellow(a, now_ms), mode_color(a, now_ms));
    show_net(a, locked, now_ms);
}
