/*
 * test_sys.c - Bausteine fuer phase2.elf auf dem Host: Ringpuffer, SHA-256, Zufallsquelle, Flash-Port mit Watchdog-Budget,
 * Sperranzeige, Blob-Pruefung, SDIO-Bus (gegen den simulierten Chip) und das Zusammenspiel von Konsole, Konfiguration,
 * Flash, Netz und Anzeige ueber einen simulierten Neustart hinweg.
 *
 * Geprueft wird nur die Logik. Register, DMA, Interrupts, Flash-Zeiten und LEDs auf dem Board sind NICHT geprueft [UNBEKANNT].
 * Alle Namen, Adressen und Kennwoerter sind erfunden.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chip_sim.h"
#include "edge_version.h"
#include "discovery.h"
#include "net_sim.h"
#include "sim_ap.h"
#include "sys_flash.h"
#include "sys_netapp.h"
#include "sys_ring.h"
#include "sys_sdio.h"
#include "sys_sha256.h"

static int g_fail, g_pass;
static const char *g_case = "";
#ifdef EDGE_FAIL_FAST                          /* gegenprobe_sys.py: Der erste rote Punkt genuegt */
#define FAIL_END() exit(1)
#else
#define FAIL_END() ((void)0)
#endif
#define CHECK(c) do { if (c) g_pass++; else { if (g_fail++ < 40) printf("FAIL %s: %s (Zeile %d)\n", g_case, #c, __LINE__); FAIL_END(); } } while (0)

void edge_net_assert(const char *msg) { printf("ASSERT in lwIP (%s): %s\n", g_case, msg); exit(2); }

#define FW_LEN 213732u
#define NV_LEN 1066u
#define SSID   "TESTNETZ"
#define PSK    "testpass123"
#define BPW    "brokerpass456"

/* ------------------------------------------------------------------ Ringpuffer */
static void t_ring(void)
{
    static sys_ring_t r;
    uint32_t i, rnd = 12345u, in = 0, out = 0, model_n = 0;
    uint8_t  model[SYS_RING_SIZE * 2u];
    int      c;

    g_case = "Ringpuffer";
    sys_ring_init(&r);
    CHECK(sys_ring_get(&r) == -1);
    for (i = 0; i < SYS_RING_SIZE - 1u; i++) CHECK(sys_ring_put(&r, (uint8_t)(i + 1u)) == 0);
    CHECK(sys_ring_put(&r, 0xAAu) == -1 && r.overrun == 1u);                 /* voll: neues geht verloren, altes bleibt */
    CHECK(sys_ring_get(&r) == 1 && sys_ring_get(&r) == 2);
    CHECK(sys_ring_put(&r, 0x55u) == 0 && sys_ring_put(&r, 0x56u) == 0 && sys_ring_put(&r, 0x57u) == -1 && r.overrun == 2u);
    while ((c = sys_ring_get(&r)) >= 0) CHECK(c >= 0 && c <= 255);
    CHECK(r.head == r.tail);
    for (i = 0; i < SYS_RING_SIZE; i++) CHECK(r.buf[i] == 0u);               /* nichts bleibt liegen (koennte ein Kennwort sein) */
    sys_ring_init(&r);
    for (i = 0; i < 200000u; i++) {                                         /* gegen ein einfaches Modell */
        rnd = rnd * 1664525u + 1013904223u;
        if ((rnd >> 16) % 3u != 0u) {
            int rc = sys_ring_put(&r, (uint8_t)in);
            if (model_n < SYS_RING_SIZE - 1u) { CHECK(rc == 0); model[(out + model_n) % sizeof model] = (uint8_t)in; model_n++; }
            else CHECK(rc == -1);
            in++;
        } else {
            c = sys_ring_get(&r);
            if (model_n == 0u) CHECK(c == -1);
            else { CHECK(c == model[out % sizeof model]); out++; model_n--; }
        }
    }
}

/* ------------------------------------------------------------------ SHA-256 */
static void hex(const uint8_t *d, char *o) { int i; for (i = 0; i < 32; i++) sprintf(o + 2 * i, "%02x", d[i]); }
static void sha_of(const char *m, uint32_t n, uint32_t chunk, char *o)
{
    sys_sha256_t s; uint8_t d[32]; uint32_t i;

    sys_sha256_begin(&s);
    for (i = 0; i < n; i += chunk) sys_sha256_add(&s, (const uint8_t *)m + i, n - i < chunk ? n - i : chunk);
    sys_sha256_end(&s, d);
    hex(d, o);
}
static void t_sha(void)
{
    char h[65], h2[65];
    static char mil[1000000];
    const char *m2 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    static const uint32_t edge[] = {55u, 56u, 63u, 64u, 65u, 119u, 120u, 128u};
    uint32_t i;

    g_case = "SHA-256";
    sha_of("", 0, 1, h);    CHECK(strcmp(h, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0);
    sha_of("abc", 3, 3, h); CHECK(strcmp(h, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);
    sha_of(m2, (uint32_t)strlen(m2), 7, h);
    CHECK(strcmp(h, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0);
    memset(mil, 'a', sizeof mil);
    sha_of(mil, (uint32_t)sizeof mil, 1000, h);
    CHECK(strcmp(h, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0);
    for (i = 0; i < sizeof edge / sizeof edge[0]; i++) {                    /* Grenzen des Auffuellens: Stuecke wie am Stueck */
        sha_of(mil, edge[i], edge[i], h); sha_of(mil, edge[i], 1u, h2);
        CHECK(strcmp(h, h2) == 0);
        sha_of(mil, edge[i], 13u, h2);
        CHECK(strcmp(h, h2) == 0);
    }
}

/* ------------------------------------------------------------------ Zufallsquelle */
static struct { uint32_t seq[64]; uint32_t n, i; uint32_t stat_script[16]; uint32_t sn, si; int never; uint32_t recovers; uint32_t x, lastv; int repeat; } g_r;
static uint32_t r_status(void *c)
{
    (void)c;
    if (g_r.never) return 0u;
    if (g_r.si < g_r.sn) return g_r.stat_script[g_r.si++];
    return SYS_RNG_DRDY;
}
static uint32_t r_data(void *c)
{
    (void)c;
    if (g_r.repeat) return g_r.lastv;
    if (g_r.n != 0u) return g_r.lastv = g_r.seq[g_r.i++ % g_r.n];       /* feste Folge */
    g_r.x ^= g_r.x << 13; g_r.x ^= g_r.x >> 17; g_r.x ^= g_r.x << 5;      /* sonst xorshift32 */
    return g_r.lastv = g_r.x * 0x9E3779B1u;
}
static void r_rec(void *c) { (void)c; g_r.recovers++; }
static const sys_rng_hw_t k_rhw = { 0, r_status, r_data, r_rec };
static void r_reset(void)
{
    memset(&g_r, 0, sizeof g_r);
    g_r.x = 0x1234567u;
}
static void t_rng(void)
{
    static sys_rng_t g;
    uint32_t v = 0xDEADBEEFu, i;

    g_case = "Zufallsquelle";
    r_reset();
    CHECK(sys_rng_init(&g, &k_rhw) == 0 && sys_rng_ok(&g) && g.words == SYS_RNG_SELFTEST);
    for (i = 0; i < 1000u; i++) CHECK(sys_rng_u32(&g, &v) == 0);
    CHECK(g.errors == 0u && g.recovers == 0u);

    r_reset(); g_r.stat_script[0] = SYS_RNG_SECS; g_r.sn = 1u;               /* ein Startfehler: Neustart der Quelle, danach ok */
    CHECK(sys_rng_init(&g, &k_rhw) == 0 && g_r.recovers == 1u && g.errors == 1u && sys_rng_ok(&g));

    r_reset(); g_r.stat_script[0] = SYS_RNG_CECS; g_r.stat_script[1] = SYS_RNG_SECS | SYS_RNG_CECS; g_r.sn = 2u;
    CHECK(sys_rng_init(&g, &k_rhw) == 0 && g_r.recovers == 2u);

    r_reset();                                                              /* Dauerfehler: nach SYS_RNG_RECOVERS gesperrt */
    for (i = 0; i < 10u; i++) g_r.stat_script[i] = SYS_RNG_SECS;
    g_r.sn = 10u;
    CHECK(sys_rng_init(&g, &k_rhw) == -1 && !sys_rng_ok(&g) && g_r.recovers == SYS_RNG_RECOVERS);
    v = 77u;
    CHECK(sys_rng_u32(&g, &v) == -1 && v == 77u);                           /* bleibt gesperrt, Ausgabe unveraendert */

    r_reset(); g_r.never = 1;                                               /* nie bereit */
    CHECK(sys_rng_init(&g, &k_rhw) == -1 && !sys_rng_ok(&g));

    r_reset();                                                              /* Wort wiederholt sich */
    CHECK(sys_rng_init(&g, &k_rhw) == 0);
    g_r.repeat = 1;
    CHECK(sys_rng_u32(&g, &v) == -1 && !sys_rng_ok(&g));

    r_reset(); g_r.n = 64u; for (i = 0; i < 64u; i++) g_r.seq[i] = 0x5A5A5A5Au;          /* alles gleich: schon das zweite Wort faellt auf */
    CHECK(sys_rng_init(&g, &k_rhw) == -1);
    r_reset(); g_r.n = 64u; for (i = 0; i < 64u; i++) g_r.seq[i] = (i & 1u) ? 0u : 1u;   /* Wechsel zwischen zwei Werten ist nicht "alle gleich" */
    CHECK(sys_rng_init(&g, &k_rhw) == 0);
    r_reset(); g_r.n = 64u; for (i = 0; i < 64u; i++) g_r.seq[i] = 0u;                   /* alles 0 */
    CHECK(sys_rng_init(&g, &k_rhw) == -1);

    r_reset();                                                              /* Verteilung grob: jedes Bit kippt */
    CHECK(sys_rng_init(&g, &k_rhw) == 0);
    {
        uint32_t ones[32] = {0}, b;

        for (i = 0; i < 4096u; i++) { (void)sys_rng_u32(&g, &v); for (b = 0; b < 32u; b++) ones[b] += (v >> b) & 1u; }
        for (b = 0; b < 32u; b++) CHECK(ones[b] > 1700u && ones[b] < 2400u);
    }
    {                                                                       /* Zufall fuer die WPA2-Anmeldung: kein Ersatz, wenn die Quelle fehlt */
        uint8_t e[40] = { 0 }, z = 0u;

        sys_netapp_bind_rng(&g);
        CHECK(edge_random(e, 33u) == 0 && e[33] == 0u);
        for (i = 0; i < 33u; i++) z |= e[i];
        CHECK(z != 0u && memcmp(e, e + 4, 16u) != 0);
        g_r.repeat = 1;
        CHECK(edge_random(e, 32u) == -1 && !sys_rng_ok(&g) && edge_random(e, 1u) == -1);
        sys_netapp_bind_rng(0);
        CHECK(edge_random(e, 4u) == -1);
    }
}

/* ------------------------------------------------------------------ Flash-Port */
#define SECT 0x20000u
static struct {
    uint8_t  mem[2][SECT];
    uint32_t er_total_us, er_gap_us, pr_total_us, pr_gap_us;
    int      er_abort, pr_flip, er_fail;
    uint32_t erases, programs, overprog;
    int    (*hook)(void);                  /* bei jedem Loeschen und Programmieren; Treffer werden gezaehlt */
    int      hook_hit;
} g_f;
static int f_read(void *c, uint32_t sec, uint32_t off, uint8_t *b, uint32_t len)
{
    (void)c;
    if (sec < 10u || sec > 11u || off > SECT || len > SECT - off) return -1;
    memcpy(b, &g_f.mem[sec - 10u][off], len);
    return 0;
}
static int f_erase(void *c, uint32_t sec, sys_flash_meas_t *m)
{
    (void)c;
    if (sec < 10u || sec > 11u) return -1;
    if (g_f.hook && g_f.hook()) g_f.hook_hit++;
    g_f.erases++;
    m->total_us = g_f.er_total_us; m->max_gap_us = g_f.er_gap_us; m->aborted = (uint8_t)g_f.er_abort;
    if (g_f.er_fail) return -1;
    if (!g_f.er_abort) memset(g_f.mem[sec - 10u], 0xFF, SECT);
    return 0;
}
static int f_prog(void *c, uint32_t sec, uint32_t off, const uint8_t *b, uint32_t len, sys_flash_meas_t *m)
{
    uint32_t i;

    (void)c;
    if (sec < 10u || sec > 11u || off > SECT || len > SECT - off || (off & 3u) || (len & 3u)) return -1;
    if (g_f.hook && g_f.hook()) g_f.hook_hit++;
    g_f.programs++;
    for (i = 0; i < len; i++) {
        if (g_f.mem[sec - 10u][off + i] != 0xFFu) g_f.overprog++;             /* nur auf geloeschtem Platz */
        g_f.mem[sec - 10u][off + i] &= b[i];
    }
    if (g_f.pr_flip) g_f.mem[sec - 10u][off] ^= 1u;
    m->total_us = g_f.pr_total_us; m->max_gap_us = g_f.pr_gap_us; m->aborted = 0u;
    return 0;
}
static const sys_flash_hw_t k_fhw = { 0, f_read, f_erase, f_prog };
static void f_reset(void) { memset(&g_f, 0, sizeof g_f); memset(g_f.mem, 0xFF, sizeof g_f.mem); }

static edge_config_t good_cfg(void)
{
    edge_config_t c;

    memset(&c, 0, sizeof c);
    strcpy(c.node, "edge-test1");
    memcpy(c.country, "DE", 3u);
    c.tx_dbm = 20;
    strcpy(c.ssid, SSID); strcpy(c.psk, PSK); strcpy(c.host, "broker.example"); strcpy(c.user, "edge"); strcpy(c.pass, BPW);
    c.port = 1883u;
    c.ip_mode = CFG_IP_DHCP;
    return c;
}
static void t_flash(void)
{
    static sys_flash_t f;
    edge_config_t      c = good_cfg(), d;
    uint8_t            b[8] = {1, 2, 3, 4, 5, 6, 7, 8}, r[8];
    const cfg_flash_t *cf;

    g_case = "Flash-Port";
    f_reset(); sys_flash_init(&f, &k_fhw); cf = sys_flash_cfg(&f);
    CHECK(f.budget_ok && f.erases == 0u);
    g_f.er_total_us = 2500000u; g_f.er_gap_us = 400u;                        /* 2,5 s Loeschen, in kleinen Luecken getreten */
    CHECK(cfg_erase(cf) == 0 && f.erases == 2u && f.last_erase_us == 2500000u && f.max_erase_us == 2500000u);
    CHECK(f.budget_ok && f.budget_violations == 0u && f.max_gap_us == 400u);
    g_f.er_total_us = 4000000u;                                              /* 4 s: laenger als die Frist, aber getreten: im Budget */
    CHECK(cfg_save(cf, &c) == 0 && f.budget_ok && f.max_erase_us == 4000000u && f.last_erase_us == 4000000u);
    CHECK(cfg_load(cf, &d) == CFG_OK && strcmp(d.ssid, SSID) == 0 && strcmp(d.pass, BPW) == 0 && g_f.overprog == 0u);

    g_f.er_gap_us = (SYS_FLASH_GAP_MS + 1u) * 1000u;                         /* Luecke zu gross: Verstoss, G-F nicht erfuellt */
    CHECK(cf->erase(cf->ctx, 0) == 0 && f.budget_violations == 1u && !f.budget_ok && f.max_gap_us == g_f.er_gap_us);
    g_f.er_gap_us = 400u;
    CHECK(cf->erase(cf->ctx, 1) == 0 && !f.budget_ok);                       /* der Verstoss bleibt stehen */
    g_f.er_gap_us = SYS_FLASH_GAP_MS * 1000u;                                /* genau am Rand: noch ok */
    sys_flash_init(&f, &k_fhw);
    CHECK(cf->erase(cf->ctx, 0) == 0 && f.budget_ok);
    g_f.er_gap_us = 0u; g_f.er_total_us = (SYS_FLASH_ABORT_MS + 1u) * 1000u; /* Gesamtdauer zu lang */
    CHECK(cf->erase(cf->ctx, 0) == 0 && !f.budget_ok);

    sys_flash_init(&f, &k_fhw); g_f.er_total_us = 12000000u; g_f.er_abort = 1;   /* Hardware gibt auf */
    CHECK(cf->erase(cf->ctx, 0) == -1 && !f.budget_ok && f.budget_violations == 1u);
    g_f.er_abort = 0; g_f.er_total_us = 100u; g_f.er_fail = 1;
    CHECK(cf->erase(cf->ctx, 0) == -1);
    g_f.er_fail = 0;

    sys_flash_init(&f, &k_fhw);                                              /* Grenzen und Ausrichtung */
    CHECK(cf->read(cf->ctx, 2u, 0u, r, 4u) == -1 && cf->erase(cf->ctx, 2u) == -1);
    CHECK(cf->write(cf->ctx, 0u, 2u, b, 4u) == -1 && cf->write(cf->ctx, 0u, 0u, b, 6u) == -1);
    CHECK(cf->write(cf->ctx, 0u, SECT - 4u, b, 8u) == -1 && cf->read(cf->ctx, 0u, SECT - 4u, r, 8u) == -1);
    CHECK(cf->read(cf->ctx, 0u, 0xFFFFFFF0u, r, 32u) == -1);                 /* Ueberlauf der Summe */
    CHECK(cf->erase(cf->ctx, 0) == 0 && cf->write(cf->ctx, 0u, 0u, b, 8u) == 0 && cf->read(cf->ctx, 0u, 0u, r, 8u) == 0 && memcmp(r, b, 8u) == 0);
    g_f.pr_flip = 1;                                                         /* Zuruecklesen faengt einen Programmierfehler */
    CHECK(cf->write(cf->ctx, 1u, 0u, b, 8u) == -1);
    g_f.pr_flip = 0;
    g_f.pr_total_us = 1u; g_f.pr_gap_us = 2000000u;                          /* auch das Programmieren wird gemessen */
    CHECK(cf->write(cf->ctx, 1u, 16u, b, 8u) == 0 && !f.budget_ok);
}

/* ------------------------------------------------------------------ Sperranzeige */
static char g_out[8192];
static void out_puts(void *c, const char *s) { (void)c; if (strlen(g_out) + strlen(s) < sizeof g_out) strcat(g_out, s); }
static int count_of(const char *s) { const char *p = g_out; int n = 0; while ((p = strstr(p, s)) != NULL) { n++; p += strlen(s); } return n; }
static void t_lock_view(void)
{
    sys_lock_view_t v;
    char            t[3][SYS_LV_LINE];
    uint32_t        ms, on, n;
    int             prev, edges;

    g_case = "Sperranzeige";
    sys_lock_view_init(&v);
    g_out[0] = '\0';
    CHECK(sys_lock_view_update(&v, BCM_ST_OFF, BCM_LOCK_NONE, out_puts, NULL) == 1 && g_out[0] == '\0');   /* erste Meldung: nichts ausgeben */
    CHECK(sys_lock_view_update(&v, BCM_ST_UP, BCM_LOCK_NONE, out_puts, NULL) == 0);
    CHECK(sys_lock_view_update(&v, BCM_ST_LOCKED, BCM_LOCK_START, out_puts, NULL) == 1 && count_of("gesperrt") == 1);
    CHECK(strstr(g_out, "Start") != NULL && strstr(g_out, "entsperren") != NULL);
    CHECK(sys_lock_view_update(&v, BCM_ST_LOCKED, BCM_LOCK_START, out_puts, NULL) == 0 && count_of("gesperrt") == 1);   /* nicht je Durchlauf */
    CHECK(sys_lock_view_update(&v, BCM_ST_LOCKED, BCM_LOCK_UNSTABLE, out_puts, NULL) == 1 && count_of("gesperrt") == 2 && strstr(g_out, "Ausfaelle") != NULL);
    CHECK(sys_lock_view_update(&v, BCM_ST_READY, BCM_LOCK_NONE, out_puts, NULL) == 1 && count_of("aufgehoben") == 1);
    CHECK(sys_lock_view_update(&v, BCM_ST_READY, BCM_LOCK_NONE, out_puts, NULL) == 0);
    CHECK(sys_lock_view_update(&v, BCM_ST_LOCKED, BCM_LOCK_START, NULL, NULL) == 1);                              /* puts NULL erlaubt */

    for (n = 0; n < 2u; n++) {                                                /* Blinkmuster: 2 oder 3 Blitze je 2 s, 100 ms an */
        bcm_lock_t rsn = n ? BCM_LOCK_UNSTABLE : BCM_LOCK_START;

        for (on = 0, edges = 0, prev = 0, ms = 0; ms < 20000u; ms++) {
            int l = sys_lock_led(1, rsn, ms);

            on += (uint32_t)l;
            if (l && !prev) edges++;
            prev = l;
            CHECK(sys_lock_led(0, rsn, ms) == 0);
        }
        CHECK(edges == (int)(10u * (n ? 3u : 2u)) && on == 10u * (n ? 3u : 2u) * 100u);
    }
    sys_lock_text(1, BCM_LOCK_START, t);
    CHECK(strcmp(t[0], "WLAN GESPERRT") == 0 && strstr(t[2], "entsperren") != NULL);
    for (n = 0; n < 3u; n++) CHECK(strlen(t[n]) <= 21u);
    sys_lock_text(1, BCM_LOCK_UNSTABLE, t);
    CHECK(strstr(t[1], "Ausf") != NULL);
    for (n = 0; n < 3u; n++) CHECK(strlen(t[n]) <= 21u);
    sys_lock_text(0, BCM_LOCK_NONE, t);
    CHECK(t[0][0] == '\0' && t[1][0] == '\0' && t[2][0] == '\0');
}

/* ------------------------------------------------------------------ Blob-Pruefung */
static void le(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint8_t g_fw[FW_LEN], g_nv[NV_LEN];
static uint8_t g_area[SYS_BLOB_SIZE];
static uint8_t g_hfw[32], g_hnv[32];
static void build_area(uint32_t fl, uint32_t nl)
{
    uint32_t fp = (fl + 3u) & ~3u;

    memset(g_area, 0xFF, sizeof g_area);
    g_area[0] = 'W'; g_area[1] = 'B'; g_area[2] = 'L'; g_area[3] = 'B';
    le(g_area + 4, fl); le(g_area + 8, nl); le(g_area + 12, 0u);
    memcpy(g_area + 16, g_fw, fl);
    memcpy(g_area + 16 + fp, g_nv, nl);
}
static void hash_of(const uint8_t *p, uint32_t n, uint8_t *o) { sys_sha256_t s; sys_sha256_begin(&s); sys_sha256_add(&s, p, n); sys_sha256_end(&s, o); }
static uint32_t g_kicks;
static void count_kick(void) { g_kicks++; }
static void t_blob(void)
{
    sys_blob_ref_t ref;
    const uint8_t *fw = 0, *nv = 0;
    uint32_t       fl = 0, nl = 0;

    g_case = "Blob-Pruefung";
    { uint32_t i, x = 99u; for (i = 0; i < FW_LEN; i++) { x = x * 1664525u + 1013904223u; g_fw[i] = (uint8_t)(x >> 24); }
      for (i = 0; i < NV_LEN; i++) { x = x * 1664525u + 1013904223u; g_nv[i] = (uint8_t)(x >> 24); } }
    hash_of(g_fw, FW_LEN, g_hfw); hash_of(g_nv, NV_LEN, g_hnv);
    ref.fw_len = FW_LEN; ref.nv_len = NV_LEN; ref.h_fw = g_hfw; ref.h_nv = g_hnv;

    build_area(FW_LEN, NV_LEN);
    CHECK(sys_blob_check_ref(g_area, sizeof g_area, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_OK);
    CHECK(fl == FW_LEN && nl == NV_LEN && fw == g_area + 16 && nv == g_area + 16 + FW_LEN && memcmp(fw, g_fw, fl) == 0);
    CHECK(sys_blob_check(g_area, sizeof g_area, &fw, &fl, &nv, &nl) == SYS_BLOB_HASH_FW);           /* richtige Laengen, andere Dateien: abgelehnt */

    fw = nv = 0; fl = nl = 0;
    memset(g_area, 0xFF, sizeof g_area);
    CHECK(sys_blob_check_ref(g_area, sizeof g_area, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_EMPTY && fw == 0 && nv == 0);
    CHECK(sys_blob_check_ref(g_area, 8u, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_HEADER);
    build_area(FW_LEN, NV_LEN); g_area[0] = 'X';
    CHECK(sys_blob_check_ref(g_area, sizeof g_area, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_HEADER);
    build_area(FW_LEN, NV_LEN); g_area[12] = 1u;
    CHECK(sys_blob_check_ref(g_area, sizeof g_area, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_HEADER);
    build_area(FW_LEN, NV_LEN); le(g_area + 4, FW_LEN + 4u);
    CHECK(sys_blob_check_ref(g_area, sizeof g_area, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_LENGTH);
    build_area(FW_LEN, NV_LEN);
    CHECK(sys_blob_check_ref(g_area, 16u + FW_LEN, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_LENGTH);      /* Bereich zu klein */
    build_area(FW_LEN, NV_LEN); g_area[16 + 100] ^= 0x01u;
    CHECK(sys_blob_check_ref(g_area, sizeof g_area, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_HASH_FW && fw == 0);
    build_area(FW_LEN, NV_LEN); g_area[16 + FW_LEN + 5] ^= 0x80u;
    CHECK(sys_blob_check_ref(g_area, sizeof g_area, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_HASH_NVRAM && nv == 0);
    build_area(FW_LEN, NV_LEN);
    g_kicks = 0u; sys_blob_set_kick(count_kick);                              /* die Pruefsumme tritt den Watchdog je 4 KB */
    CHECK(sys_blob_check_ref(g_area, sizeof g_area, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_OK);
    CHECK(g_kicks == (FW_LEN + 4095u) / 4096u + 1u);
    sys_blob_set_kick(0);
    build_area(FW_LEN, NV_LEN); g_area[16 + FW_LEN - 1u] ^= 0x01u;                                     /* letztes Byte */
    CHECK(sys_blob_check_ref(g_area, sizeof g_area, &ref, &fw, &fl, &nv, &nl) == SYS_BLOB_HASH_FW);
}

/* ------------------------------------------------------------------ SDIO-Bus gegen den simulierten Chip */
static chip_sim_t  g_s;
static sim_ap_t    g_ap;
static net_sim_t   g_l;
static uint32_t    g_now, g_t0;
static uint32_t    g_cmd52, g_cmd53, g_unaligned;

static void from_chip(void *ctx, const uint8_t *e, uint32_t len) { net_sim_eth(ctx, e, len); }
static int  to_chip(void *ctx, const uint8_t *e, uint32_t len, uint32_t delay) { return chip_sim_eth(ctx, e, len, delay); }
static int  g_assoc_at_off = -1;          /* war der Chip beim Ausschalten noch angemeldet? */
static int  hw_power(void *c, int on) { (void)c; if (!on && g_s.powered) g_assoc_at_off = g_s.assoc; return chip_sim_power(&g_s, on); }
static int  hw_enum(void *c, uint32_t now) { (void)c; (void)now; return chip_sim_enumerate(&g_s); }
static int  hw_cmd52(void *c, int wr, uint8_t fn, uint32_t addr, uint8_t val, uint8_t *out)
{
    uint8_t v = val;

    (void)c; g_cmd52++;
    if (wr) return chip_sim_write(&g_s, fn, addr, &v, 1u);
    if (chip_sim_read(&g_s, fn, addr, &v, 1u) != 0) return -1;
    if (out) *out = v;
    return 0;
}
static int  hw_cmd53(void *c, int wr, uint8_t fn, uint32_t addr, uint32_t *buf, uint32_t len, int blocks)
{
    (void)c; g_cmd53++;
    if (((uintptr_t)buf & 3u) != 0u || (len & 3u) != 0u) g_unaligned++;           /* DMA braucht Worte */
    if (blocks ? (len % 64u) != 0u : (len & (len - 1u)) != 0u) g_unaligned++;     /* Blockmodus: Vielfaches von 64, sonst Zweierpotenz */
    return wr ? chip_sim_write(&g_s, fn, addr, (const uint8_t *)buf, len) : chip_sim_read(&g_s, fn, addr, (uint8_t *)buf, len);
}
static int  hw_wide(void *c) { (void)c; return 0; }
static uint32_t hw_now(void *c) { (void)c; return g_now; }
static const sys_sdio_hw_t k_shw = { 0, hw_power, hw_enum, hw_cmd52, hw_cmd53, hw_wide, 0, hw_now, 0 };

static void world(const char *name)
{
    g_case = name;
    chip_sim_init(&g_s);
    g_s.fw = g_fw; g_s.fw_len = FW_LEN; g_s.nvram = g_nv; g_s.nvram_len = NV_LEN; g_s.ap_ssid = SSID; g_s.ap_psk = PSK;
    sim_ap_attach(&g_ap, &g_s);
    net_sim_init(&g_l, to_chip, &g_s, g_s.mac);
    g_l.user = "edge"; g_l.pass = BPW;
    g_s.on_eth = from_chip; g_s.eth_ctx = &g_l;
    chip_sim_time(&g_s, g_now);
    net_sim_time(&g_l, g_now);
    g_t0 = g_now;
    g_cmd52 = g_cmd53 = g_unaligned = 0u;
}

static int g_bad;                                                            /* ungleich 0: jeder Zugriff scheitert, Wert = Ursache */
static int bad53(void *c, int wr, uint8_t fn, uint32_t addr, uint32_t *buf, uint32_t len, int blocks) { (void)c; (void)wr; (void)fn; (void)addr; (void)buf; (void)len; (void)blocks; return g_bad ? -1 : 0; }
static int bad52(void *c, int wr, uint8_t fn, uint32_t addr, uint8_t val, uint8_t *out) { (void)c; (void)wr; (void)fn; (void)addr; (void)val; if (out) *out = 0u; return g_bad ? -1 : 0; }
static uint32_t bad_code(void *c) { (void)c; return (uint32_t)g_bad; }
static void t_sdio_diag(void)                                                /* gemerkt wird der erste Fehler einer Folge */
{
    static sys_sdio_t s;
    sys_sdio_hw_t     h = k_shw;
    bcm_bus_t         b;
    uint8_t           d[64] = { 0 };
    uint32_t          i;

    g_case = "SDIO-Diagnose";
    h.cmd52 = bad52; h.cmd53 = bad53; h.last_error = bad_code;
    sys_sdio_init(&s, &h); sys_sdio_bus(&s, &b);
    s.stage = 5u;
    CHECK(b.read(b.ctx, 2u, 0u, d, 4u) == 0 && s.errors == 0u && s.err_code == 0u);
    g_bad = 2;
    CHECK(b.write(b.ctx, 2u, 0x8000u, d, 64u) == -1);
    g_bad = 4;
    CHECK(b.write(b.ctx, 0u, 6u, d, 1u) == -1);
    CHECK(s.errors == 2u && s.err_wr == 1u && s.err_fn == 2u && s.err_addr == 0x8000u && s.err_len == 64u && s.err_code == 2u);
    CHECK(s.prev_wr == 0u && s.prev_fn == 2u && s.prev_len == 4u);           /* was dem ersten Fehler vorausging */
    g_bad = 0;
    CHECK(b.read(b.ctx, 1u, 9u, d, 1u) == 0 && s.err_code == 2u);            /* bleibt lesbar */
    g_bad = 8;
    CHECK(b.read(b.ctx, 1u, 9u, d, 1u) == -1 && s.err_wr == 0u && s.err_fn == 1u && s.err_addr == 9u && s.err_len == 1u && s.err_code == 8u && s.errors == 3u && s.prev_fn == 1u && s.prev_len == 1u);
    /* Folge der Fehler: jeder einzeln, auch der gescheiterte Abbruchbefehl */
    CHECK(s.hist_n == 3u && s.hist[0].code == 2u && s.hist[0].len == 64u && s.hist[0].wr == 1u && s.hist[1].fn == 0u && s.hist[1].addr == 6u && s.hist[1].code == 4u && s.hist[2].code == 8u && s.hist[2].wr == 0u);
    CHECK(s.abort_n == 0u);                                                  /* Abbruch an Funktion 2 gehoert zum Datenweg */
    d[0] = 1u; g_bad = 4;
    CHECK(b.write(b.ctx, 0u, 6u, d, 1u) == -1 && s.abort_n == 1u && s.abort_code == 4u);
    g_bad = 0;
    CHECK(b.write(b.ctx, 0u, 6u, d, 1u) == 0 && s.abort_n == 2u && s.abort_code == 0u && s.errors == 4u);
    g_bad = 16;
    for (i = 0; i < SYS_SDIO_HIST; i++) (void)b.read(b.ctx, 1u, i, d, 1u);
    CHECK(s.hist_n == 4u + SYS_SDIO_HIST && s.hist[(s.hist_n - 1u) % SYS_SDIO_HIST].addr == SYS_SDIO_HIST - 1u && s.hist[s.hist_n % SYS_SDIO_HIST].addr == 0u);
    g_bad = 0;
}

static void t_sdio_unit(void)
{
    static sys_sdio_t s;
    bcm_bus_t         b;
    uint8_t           buf[2200], x[4] = {1, 2, 3, 4};

    world("SDIO-Bus Einzeltests");
    sys_sdio_init(&s, &k_shw);
    sys_sdio_bus(&s, &b);
    CHECK(b.read(b.ctx, 1u, 0u, buf, 4u) == -1 && s.bad_len == 1u);          /* vor der Kartensuche: nichts geht */
    CHECK(b.power(b.ctx, 1) == 0);
    g_now += 20u; chip_sim_time(&g_s, g_now);
    CHECK(b.enumerate(b.ctx) == 0 && s.stage == 5u && g_s.violations == 0u);
    CHECK(b.enumerate(b.ctx) == 0);                                         /* wiederholbar */
    CHECK(b.write(b.ctx, 1u, 0x10u, x, 3u) == -1);                          /* 3 Byte */
    CHECK(b.write(b.ctx, 1u, 0x10u, x, 6u) == -1);                          /* nicht Zweierpotenz im Bytemodus */
    CHECK(b.write(b.ctx, 1u, 0x10u, x, 100u) == -1);                        /* kein Vielfaches von 64 */
    CHECK(b.write(b.ctx, 1u, 0x10u, buf, 12u) == -1);                        /* durch 4 teilbar, keine Zweierpotenz */
    CHECK(b.read(b.ctx, 1u, 0x10u, buf, 0u) == -1);
    CHECK(b.read(b.ctx, 8u, 0x10u, buf, 4u) == -1);                         /* Funktion 8 gibt es nicht */
    CHECK(b.read(b.ctx, 1u, 0x20000u, buf, 4u) == -1);
    CHECK(b.read(b.ctx, 1u, 0x10u, buf, 2112u) == -1);                      /* groesser als der Zwischenpuffer */
    CHECK(s.bad_len == 9u && g_cmd53 == 0u);                                /* keiner dieser Zugriffe erreichte die Hardware */
    {
        uint32_t i, n52 = g_cmd52, n53 = g_cmd53;
        static const uint32_t L[] = {1u, 4u, 8u, 64u, 128u, 2048u};

        for (i = 0; i < sizeof L / sizeof L[0]; i++) {                      /* unausgerichteter Puffer: laeuft ueber den Zwischenpuffer */
            (void)b.read(b.ctx, 1u, 0x1000Au, buf + 1u, L[i]);
            (void)b.write(b.ctx, 1u, 0x1000Au, buf + 3u, L[i]);
        }
        CHECK(g_cmd52 > n52 && g_cmd53 > n53 && g_unaligned == 0u);
    }
    CHECK(b.irq(b.ctx) == 0);                                               /* IRQ-Merker */
    sys_sdio_irq_notify(&s);
    CHECK(b.irq(b.ctx) == 1 && b.irq(b.ctx) == 0);
    sys_sdio_irq_notify(&s);
    CHECK(b.power(b.ctx, 0) == 0 && b.irq(b.ctx) == 0);                     /* Ausschalten loescht den Merker */

    world("SDIO-Bus Frist");                                                /* Kartensuche mit Frist */
    g_s.card_silent = 1;
    sys_sdio_init(&s, &k_shw); sys_sdio_bus(&s, &b);
    CHECK(b.power(b.ctx, 1) == 0);
    g_now += 20u; chip_sim_time(&g_s, g_now);
    CHECK(b.enumerate(b.ctx) == 1);
    g_now += 900u; CHECK(b.enumerate(b.ctx) == 1);
    g_now += 200u; CHECK(b.enumerate(b.ctx) == -1 && s.enum_fail == 1u && s.stage == 0u);

    world("SDIO-Bus ohne Karte");
    g_s.no_card = 1;
    sys_sdio_init(&s, &k_shw); sys_sdio_bus(&s, &b);
    CHECK(b.power(b.ctx, 1) == 0);
    g_now += 20u; chip_sim_time(&g_s, g_now);
    CHECK(b.enumerate(b.ctx) == -1 && s.enum_fail == 1u);
}

/* ------------------------------------------------------------------ Gesamtablauf */
static sys_flash_t    g_sf;
static sys_rng_t      g_rng;
static sys_sdio_t     g_sdio;
static bcm_bus_t      g_bus;
/* Chip-Bereich ohne Kalibrierdaten: Suche im nachgestellten Werksbestand, erfundene Daten */
static void t_blob_factory(void)
{
    static uint8_t  flash[0x24000];
    static uint8_t  nvf[NV_LEN];
    sys_blob_ref_t  ref[2];
    uint8_t         hnv[32], other[32];
    const uint8_t  *fw = 0, *nv = 0;
    uint32_t        fl = 0, nl = 0, n = (uint32_t)sizeof flash;

    g_case = "Kalibrierdaten im Werksbestand";
    memcpy(nvf, g_nv, NV_LEN); memcpy(nvf, "manfid=", 7u);
    hash_of(nvf, NV_LEN, hnv); memset(other, 0x5A, sizeof other);
    ref[0].fw_len = FW_LEN - 4u; ref[0].nv_len = NV_LEN; ref[0].h_fw = other; ref[0].h_nv = other;     /* andere bekannte Fassung zuerst */
    ref[1].fw_len = FW_LEN; ref[1].nv_len = NV_LEN; ref[1].h_fw = g_hfw; ref[1].h_nv = hnv;
#define LOAD() sys_blob_load_ref(g_area, sizeof g_area, flash, n, ref, 2u, &fw, &fl, &nv, &nl)
#define PUT(o) memcpy(flash + (o), nvf, NV_LEN)
    build_area(FW_LEN, 0u);
    memset(flash, 0xFF, sizeof flash);
    CHECK(LOAD() == SYS_BLOB_NO_NVRAM && fw == 0 && nv == 0 && fl == 0u && nl == 0u);                 /* fehlt */
    PUT(0x142AAu);
    CHECK(LOAD() == SYS_BLOB_OK && nv == flash + 0x142AAu && nl == NV_LEN && fw == g_area + 16 && fl == FW_LEN);
    CHECK(sys_blob_check_ref(g_area, sizeof g_area, &ref[1], &fw, &fl, &nv, &nl) == SYS_BLOB_NO_NVRAM);  /* ohne Werksbestand */
    memset(flash, 0xFF, sizeof flash); PUT(3u);
    CHECK(LOAD() == SYS_BLOB_OK && nv == flash + 3u);                                                  /* verschoben */
    memset(flash, 0xFF, sizeof flash); PUT(n - NV_LEN);
    CHECK(LOAD() == SYS_BLOB_OK && nv == flash + n - NV_LEN);                                          /* genau am Ende */
    n--; nv = 0; CHECK(LOAD() == SYS_BLOB_NO_NVRAM && nv == 0); n++;                                   /* ein Byte abgeschnitten */
    memset(flash, 0xFF, sizeof flash); PUT(0x200u); flash[0x200u + NV_LEN - 1u] ^= 1u;
    nv = 0; CHECK(LOAD() == SYS_BLOB_NO_NVRAM && nv == 0);                                             /* beschaedigt */
    PUT(0x9001u); CHECK(LOAD() == SYS_BLOB_OK && nv == flash + 0x9001u);                               /* beschaedigt, danach heil */
    PUT(0x200u); CHECK(LOAD() == SYS_BLOB_OK && nv == flash + 0x200u);                                 /* doppelt: die erste */
    memset(flash, 0xFF, sizeof flash); memcpy(flash + 0x100u, nvf, 500u); PUT(0x100u + 500u);
    CHECK(LOAD() == SYS_BLOB_OK && nv == flash + 0x100u + 500u);                                       /* heil mitten in einem Bruchstueck */
    build_area(FW_LEN, 0u); g_area[16 + 7] ^= 1u; nv = 0;
    CHECK(LOAD() == SYS_BLOB_HASH_FW && nv == 0);
    build_area(FW_LEN, NV_LEN); memcpy(g_area + 16 + FW_LEN, nvf, NV_LEN);
    CHECK(LOAD() == SYS_BLOB_OK && nv == g_area + 16 + FW_LEN);                                        /* eigene Daten im Bereich gehen vor */
    g_area[16 + FW_LEN + 20] ^= 1u; nv = 0;
    CHECK(LOAD() == SYS_BLOB_HASH_NVRAM && nv == 0);                                                   /* beschaedigt im Bereich: kein stiller Ersatz */
    build_area(FW_LEN, 0u); memset(flash, 0xFF, sizeof flash);
    g_kicks = 0u; sys_blob_set_kick(count_kick);
    CHECK(LOAD() == SYS_BLOB_NO_NVRAM && g_kicks == (FW_LEN + 4095u) / 4096u + (n - NV_LEN) / 4096u + 1u);
    sys_blob_set_kick(0);
#undef LOAD
#undef PUT
}

/* Chip-Firmware im externen Flash: wann er gefragt wird und was dort gilt */
static uint8_t  g_ext[SYS_BLOB_EXT_OFFSET + FW_LEN];      /* die Testfirmware ist laenger als SYS_BLOB_EXT_LEN */
static uint32_t g_ext_asked;
static const uint8_t *p_ext(void) { g_ext_asked++; return g_ext; }
static const uint8_t *p_none(void) { return 0; }
static void t_blob_ext(void)
{
    static uint8_t  flash[0x9000];
    sys_blob_ref_t  ref;
    uint8_t         hnv[32];
    const uint8_t  *fw = 0, *nv = 0;
    uint32_t        fl = 0, nl = 0;

    g_case = "Chip-Firmware im externen Flash";
    memset(flash, 0xFF, sizeof flash);
    memcpy(flash + 5u, g_nv, NV_LEN); memcpy(flash + 5u, "manfid=", 7u);
    hash_of(flash + 5u, NV_LEN, hnv);
    ref.fw_len = FW_LEN; ref.nv_len = NV_LEN; ref.h_fw = g_hfw; ref.h_nv = hnv;
#define RAW() sys_blob_raw_ref(g_fw, flash, sizeof flash, &ref, &fw, &fl, &nv, &nl)
    CHECK(RAW() == SYS_BLOB_OK && fw == g_fw && fl == FW_LEN && nv == flash + 5u && nl == NV_LEN);
    g_fw[FW_LEN - 1u] ^= 1u; fw = nv = 0; CHECK(RAW() == SYS_BLOB_HASH_FW && fw == 0 && nv == 0); g_fw[FW_LEN - 1u] ^= 1u;
    flash[60] ^= 1u; CHECK(RAW() == SYS_BLOB_NO_NVRAM && fw == 0 && nv == 0); flash[60] ^= 1u;
#undef RAW
#define EXT(e, x) sys_blob_ext_ref(e, g_area, sizeof g_area, flash, sizeof flash, x, &ref, &fw, &fl, &nv, &nl)
    memset(g_area, 0xFF, sizeof g_area); memset(g_ext, 0x5A, sizeof g_ext); memcpy(g_ext + SYS_BLOB_EXT_OFFSET, g_fw, FW_LEN);
    fw = nv = 0; fl = nl = 0u;
    CHECK(EXT(SYS_BLOB_EMPTY, p_ext) == SYS_BLOB_OK && fw == g_ext + SYS_BLOB_EXT_OFFSET && fl == FW_LEN && nv == flash + 5u && nl == NV_LEN);
    fw = nv = 0;
    CHECK(EXT(SYS_BLOB_EMPTY, p_none) == SYS_BLOB_EMPTY && EXT(SYS_BLOB_HASH_FW, p_ext) == SYS_BLOB_HASH_FW && EXT(SYS_BLOB_OK, p_ext) == SYS_BLOB_OK && fw == 0);
    flash[60] ^= 1u; CHECK(EXT(SYS_BLOB_EMPTY, p_ext) == SYS_BLOB_NO_NVRAM && fw == 0); flash[60] ^= 1u;       /* sagt, was wirklich fehlt */
    g_ext[SYS_BLOB_EXT_OFFSET] ^= 1u; CHECK(EXT(SYS_BLOB_EMPTY, p_ext) == SYS_BLOB_EMPTY && fw == 0);
#undef EXT
#define SEL(x) (g_ext_asked = 0u, g_kicks = 0u, sys_blob_select(g_area, sizeof g_area, flash, sizeof flash, x, &fw, &fl, &nv, &nl))
    sys_blob_set_kick(count_kick);
    memset(g_ext, 0x5A, sizeof g_ext);
    memset(g_area, 0xFF, sizeof g_area);
    CHECK(SEL(p_ext) == SYS_BLOB_EMPTY && g_ext_asked == 1u && fw == 0);                              /* leer: gefragt, falsche Pruefsumme, nichts angenommen */
    CHECK(g_kicks == (SYS_BLOB_EXT_LEN + 4095u) / 4096u);                                             /* der ganze Umfang wird geprueft */
    CHECK(SEL(0) == SYS_BLOB_EMPTY);
    memset(g_area, 0x00, 64u);
    CHECK(SEL(p_ext) == SYS_BLOB_HEADER && g_ext_asked == 1u);                                        /* Werksinhalt ohne Kopf: ebenso */
    build_area(FW_LEN, NV_LEN);
    CHECK(SEL(p_ext) == SYS_BLOB_HASH_FW && g_ext_asked == 0u);                                       /* unser Kopf, falscher Inhalt: kein stiller Ersatz */
    g_area[4] ^= 4u; CHECK(SEL(p_ext) == SYS_BLOB_LENGTH && g_ext_asked == 0u);
    build_area(FW_LEN, NV_LEN); g_area[12] = 1u; CHECK(SEL(p_ext) == SYS_BLOB_HEADER && g_ext_asked == 0u);
    CHECK(sys_blob_may_replace(SYS_BLOB_HEADER, g_area, 3u) && !sys_blob_may_replace(SYS_BLOB_OK, g_area, 64u));
    CHECK(!sys_blob_may_replace(SYS_BLOB_NO_NVRAM, g_area, 64u) && !sys_blob_may_replace(SYS_BLOB_HASH_NVRAM, g_area, 64u));
    sys_blob_set_kick(0);
#undef SEL
}

static sys_netapp_t   g_app;
static int            g_blob_area;            /* 1: Kalibrierdaten liegen hinter der Firmware */
static int            g_blob_err, g_led, g_oled_n;
static char           g_oled[3][SYS_LV_LINE];
static uint32_t       g_led_edges;
static int            g_rgb = -1;
static uint8_t        g_rgb_c[3];

static int p_blob(void *c, const uint8_t **fw, uint32_t *fl, const uint8_t **nv, uint32_t *nl)
{
    (void)c;
    if (g_blob_err != SYS_BLOB_OK) return g_blob_err;
    *fw = g_fw; *fl = FW_LEN; *nv = g_nv; *nl = NV_LEN;
    if (g_blob_area) { *fw = g_area + 16; *nv = g_area + 16 + FW_LEN; }
    return SYS_BLOB_OK;
}
static void p_led(void *c, int on) { (void)c; if (on && !g_led) g_led_edges++; g_led = on; }
static int  g_wifi = -1, g_mqtt = -1;
static void p_net(void *c, int wifi, int mqtt) { (void)c; g_wifi = wifi; g_mqtt = mqtt; }
static void p_rgb(void *c, int on, const uint8_t col[3]) { (void)c; g_rgb = on; memcpy(g_rgb_c, col, 3u); }
static void p_bus(void *c, void (*puts)(void *, const char *), void *x) { (void)c; puts(x, "SDIO: Test\r\n"); }
static void p_oled(void *c, const char l[3][SYS_LV_LINE]) { (void)c; memcpy(g_oled, l, sizeof g_oled); g_oled_n++; }
static uint32_t g_resets, g_marker, g_reset_at;
static void p_reset(void *c, uint32_t marker) { (void)c; if (g_resets++ == 0u) { g_marker = marker; g_reset_at = g_now; } }
static int  flash_hook(void) { return g_app.net.running; }
static void p_extra(void *c, void (*pu)(void *, const char *), void *pc) { (void)c; pu(pc, "Flash-Loeschzeit: ungemessen\r\n"); }

static void app_up(void)        /* Neustart: gleicher Flash, frischer Chip, frische Zustaende */
{
    sys_netapp_ports_t p;

    world(g_case);
    sys_sdio_init(&g_sdio, &k_shw);
    sys_sdio_bus(&g_sdio, &g_bus);
    sys_flash_init(&g_sf, &k_fhw);
    memset(&p, 0, sizeof p);
    p.flash = sys_flash_cfg(&g_sf); p.rng = &g_rng; p.bus = &g_bus; p.puts = out_puts; p.blob = p_blob;
    p.led = p_led; p.net_led = p_net; p.rgb = p_rgb; p.oled = p_oled; p.extra_status = p_extra; p.bus_status = p_bus; p.reset = p_reset; p.start = "Einschalten";
    g_resets = 0u;
    g_out[0] = '\0';
    sys_netapp_init(&g_app, &p);
}
static void typ(const char *s) { for (; *s; s++) sys_netapp_char(&g_app, *s); sys_netapp_char(&g_app, '\r'); }
static void app_run(uint32_t ms)
{
    uint32_t end = g_now + ms, dt;

    while (g_now != end) {
        dt = g_s.q_n != 0u || g_l.c.out_n != 0u || g_app.net.drv.cmd != 0u || (g_app.net.drv.state >= BCM_ST_BOOT && g_app.net.drv.state <= BCM_ST_CONFIG) ? 1u : 10u - (g_now - g_t0) % 10u;
        g_now += dt < end - g_now ? dt : end - g_now;
        chip_sim_time(&g_s, g_now); net_sim_time(&g_l, g_now);
        sys_netapp_step(&g_app, g_now);
        sys_netapp_step(&g_app, g_now);
    }
}
/* auch der Treiber muss laufen: nach einem Chipausfall steht der MQTT-Zustand noch bis zum naechsten Takt auf verbunden */
static int online(void) { return g_app.st == NA_ON && bcm_drv_is_up(&g_app.net.drv) && net_mqtt_state(&g_app.net.net) == MQTT_ST_CONNECTED && g_l.online; }
static uint32_t until_online(uint32_t max) { uint32_t t; for (t = 0; t < max && !online(); t += 10u) app_run(10); return t; }
static int leaked(void) { return strstr(g_out, SSID) || strstr(g_out, PSK) || strstr(g_out, BPW) || strstr(g_out, "broker.example"); }
static int sent_state(const char *text)
{
    uint32_t       n = 0;
    uint8_t        r = 0, q = 0;
    const uint8_t *d = net_sim_last(&g_l, "homesphere/edge/edge-test1/telemetry", &n, &r, &q);

    return d != NULL && n == strlen(text) && memcmp(d, text, n) == 0;
}
static uint32_t until_quiet(uint32_t max) { uint32_t t; for (t = 0; t < max && !(sys_netapp_quiet(&g_app) && g_app.st == NA_HALTED); t += 10u) app_run(10); return t; }
static int avail_is(const char *text)
{
    uint32_t       n = 0;
    uint8_t        r = 0, q = 0;
    const uint8_t *d = net_sim_last(&g_l, "homesphere/edge/edge-test1/availability", &n, &r, &q);

    return d != NULL && n == strlen(text) && memcmp(d, text, n) == 0 && r == 1u && q == 1u;
}
static void configure(const char *land, const char *leistung)
{
    typ("verwerfen");
    if (land) { char l[16]; strcpy(l, "land "); strcat(l, land); typ(l); }
    if (leistung) { char l[24]; strcpy(l, "leistung "); strcat(l, leistung); typ(l); }
    typ("knoten edge-test1"); typ("ssid " SSID); typ("kennwort " PSK); typ("broker broker.example 1883"); typ("benutzer edge"); typ("brokerkennwort " BPW); typ("ip dhcp");
}

static void t_app(void)
{
    uint32_t i, t, starts;

    g_blob_err = SYS_BLOB_OK;

    /* 1. Leerer Flash: nichts startet, der Chip bleibt aus (Pflichtangaben ohne Vorgabe) */
    f_reset(); g_f.hook = flash_hook; r_reset(); (void)sys_rng_init(&g_rng, &k_rhw);
    g_case = "App ohne Konfiguration";
    app_up();
    CHECK(g_app.st == NA_OFF_NOCONFIG && !g_app.net.running);
    app_run(60000);
    CHECK(g_s.power_ups == 0u && g_s.ops == 0u && g_cmd52 == 0u && g_cmd53 == 0u);
    typ("status"); CHECK(strstr(g_out, "Konfiguration fehlt") != NULL && strstr(g_out, "ungemessen") != NULL);

    /* 2. Eingabe ohne Land: speichern wird abgelehnt, Netz bleibt aus (fail-closed) */
    g_case = "App ohne Land";
    g_out[0] = '\0';
    configure(NULL, NULL);
    typ("zeigen"); CHECK(strstr(g_out, "Land: fehlt") != NULL);
    typ("speichern");
    CHECK(strstr(g_out, "nicht gespeichert") != NULL && g_f.erases == 0u && g_app.st == NA_OFF_NOCONFIG && g_s.power_ups == 0u);
    CHECK(!leaked());

    /* 3. Vollstaendig eingeben, speichern: Netz startet und geht online. Beim Loeschen laeuft das Netz nicht mehr. */
    g_case = "App Erstkonfiguration";
    typ("land DE"); typ("leistung 20");
    g_f.hook_hit = 0;
    typ("speichern");
    CHECK(strstr(g_out, "gespeichert") != NULL && g_app.st == NA_ON && g_app.net.running && g_f.hook_hit == 0);
    CHECK(until_online(200000) < 80000u);
    CHECK(g_app.net.drv.tx_qdbm == 54u);                                     /* 13,5 dBm EU: 20 wurde geklemmt */
    CHECK(g_f.overprog == 0u && g_sf.budget_ok == 1u && g_s.violations == 0u);
    CHECK(!leaked());
    CHECK(g_unaligned == 0u && g_sdio.bad_len == 0u && g_sdio.errors == 0u && g_sdio.max_len <= SYS_SDIO_BUF_WORDS * 4u && g_cmd53 > 100u);
    typ("status"); CHECK(strstr(g_out, "Netz: an") != NULL && strstr(g_out, "Treiber: UP") != NULL && strstr(g_out, "Zufall: ok") != NULL && !leaked());

    /* 4. "speichern" bei laufendem Netz: das Netz endet VOR dem Schreiben, danach Neustart mit neuer Konfiguration */
    g_case = "App neu speichern";
    starts = g_app.starts;
    typ("leistung 8"); g_out[0] = '\0';
    g_f.hook_hit = 0;
    typ("speichern");
    CHECK(g_f.erases >= 2u && g_f.hook_hit == 0 && g_app.starts == starts + 1u && g_app.st == NA_ON);
    CHECK(until_online(200000) < 80000u && g_app.net.drv.tx_qdbm == 32u);   /* 8 dBm */

    /* 5. Neustart (gleicher Flash): startet von allein mit der gespeicherten Konfiguration */
    g_case = "App Neustart";
    app_up();
    CHECK(g_app.st == NA_ON && until_online(200000) < 80000u && g_app.net.drv.tx_qdbm == 32u);
    CHECK(!leaked());

    /* 6. Anderes Land: Obergrenze 10 dBm. Ungueltige Eingaben aendern nichts. */
    g_case = "App Land US";
    typ("land US"); typ("leistung 20"); typ("speichern");
    CHECK(until_online(200000) < 80000u && g_app.net.drv.tx_qdbm == 40u);
    typ("land D"); typ("land"); typ("zeigen");
    CHECK(strstr(g_out, "Land: US") != NULL);                               /* zu kurz oder leer: Entwurf bleibt */
    typ("land 12"); typ("speichern");                                       /* ungueltiges Land: nicht gespeichert, laufendes Netz bleibt */
    CHECK(strstr(g_out, "nicht gespeichert") != NULL && g_app.st == NA_ON && g_app.net.running && g_app.net.drv.tx_qdbm == 40u);

    /* 7. Sperre: fuenf Ausfaelle -> BCM_ST_LOCKED mit Anzeige, "entsperren" gibt frei */
    g_case = "App Sperre";
    typ("land DE"); typ("leistung 10"); typ("speichern");
    CHECK(until_online(200000) < 80000u);
    g_out[0] = '\0'; g_oled_n = 0;
    for (i = 0; i < BCM_LOCK_FAILS; i++) {
        CHECK(until_online(200000) < 80000u);
        g_s.hang = 1;
        for (t = 0; t < 60000u && bcm_drv_is_up(&g_app.net.drv); t += 10u) app_run(10);
        g_s.hang = 0;
    }
    CHECK(g_app.net.drv.state == BCM_ST_LOCKED && g_app.net.drv.lock == BCM_LOCK_UNSTABLE && !g_s.powered);
    CHECK(count_of("WLAN gesperrt") == 1 && strstr(g_out, "entsperren") != NULL);
    CHECK(count_of("WLAN: Ausfaelle gesamt ") == BCM_LOCK_FAILS && strstr(g_out, "WLAN: Ausfaelle gesamt 5 Grund ") != NULL && g_app.net.drv.fail_err != BCM_ERR_NONE && g_app.net.drv.fail_state == BCM_ST_UP);
    CHECK(strcmp(g_oled[0], "WLAN GESPERRT") == 0 && g_oled_n >= 1);
    g_led_edges = 0u;
    app_run(20000);                                                         /* 20 s = 10 Perioden, 3 Blitze (Ausfaelle) */
    CHECK(g_led_edges >= 29u && g_led_edges <= 31u);
    CHECK(count_of("WLAN gesperrt") == 1);                                  /* nur einmal gemeldet */
    typ("status"); CHECK(strstr(g_out, "Treiber: LOCKED") != NULL);
    typ("entsperren");
    CHECK(until_online(200000) < 80000u && count_of("aufgehoben") == 1 && g_oled[0][0] == '\0');
    CHECK(!leaked());

    /* 8. Sperre nach Startfehlern: toter Chip */
    g_case = "App toter Chip";
    app_up();
    g_s.no_card = 1; g_out[0] = '\0';
    app_run(300000);
    CHECK(g_app.net.drv.state == BCM_ST_LOCKED && g_app.net.drv.lock == BCM_LOCK_START && g_s.power_ups == BCM_LOCK_STARTS);
    CHECK(count_of("Start scheiterte") == 1 && strstr(g_oled[1], "Start") != NULL);
    g_s.no_card = 0;
    typ("entsperren");
    CHECK(until_online(200000) < 80000u);

    /* 9. Chip-Firmware fehlt oder falsch: Netz bleibt aus, der Chip wird nie eingeschaltet */
    g_case = "App ohne Chipfirmware";
    g_blob_err = SYS_BLOB_HASH_FW;
    app_up();
    CHECK(g_app.st == NA_OFF_NOBLOB && !g_app.net.running);
    app_run(30000); CHECK(g_s.power_ups == 0u && g_s.ops == 0u);
    typ("status"); CHECK(strstr(g_out, "nicht verwendbar") != NULL);
    CHECK(strstr(g_out, "Chipdaten: Firmware Byte 0 Kalibrierdaten ungeprueft\r\n") != NULL);
    g_blob_err = SYS_BLOB_NO_NVRAM;
    app_up(); CHECK(g_app.st == NA_OFF_NOBLOB); app_run(3000); CHECK(g_s.power_ups == 0u);
    typ("status"); CHECK(strstr(g_out, "Chipdaten: Firmware Byte 0 Kalibrierdaten nicht gefunden\r\n") != NULL);
    g_blob_err = SYS_BLOB_EMPTY;
    app_up(); CHECK(g_app.st == NA_OFF_NOBLOB && g_s.power_ups == 0u);
    g_blob_err = SYS_BLOB_OK;
    app_up(); CHECK(g_app.st == NA_ON && until_online(200000) < 80000u);
    typ("status"); CHECK(strstr(g_out, "Chipdaten: Firmware Byte 213732 Kalibrierdaten Werksbestand\r\n") != NULL);
    CHECK(strstr(g_out, "Chipfirmware: geprueft\r\n") != NULL);
    g_app.chip_fw_len = SYS_BLOB_EXT_LEN; typ("status"); CHECK(strstr(g_out, "Chipfirmware: geprueft, externer Flash\r\n") != NULL);
    build_area(FW_LEN, NV_LEN); g_blob_area = 1;
    app_up(); CHECK(g_app.st == NA_ON && until_online(200000) < 80000u);
    typ("status"); CHECK(strstr(g_out, "Kalibrierdaten Chipbereich\r\n") != NULL);
    g_blob_area = 0;

    /* 10. Zufallsquelle faellt aus: laufendes Netz wird beendet, Neustart bleibt aus */
    g_case = "App Zufallsquelle";
    g_r.never = 1;
    { uint32_t v; for (i = 0; i < 4u && sys_rng_ok(&g_rng); i++) (void)sys_rng_u32(&g_rng, &v); }
    CHECK(!sys_rng_ok(&g_rng));
    app_run(100);
    CHECK(g_app.st == NA_OFF_NORNG && !g_app.net.running && !g_s.powered);
    typ("status"); CHECK(strstr(g_out, "GESPERRT") != NULL);
    app_up(); CHECK(g_app.st == NA_OFF_NORNG && g_s.power_ups == 0u);
    r_reset(); (void)sys_rng_init(&g_rng, &k_rhw);
    app_up(); CHECK(g_app.st == NA_ON && until_online(200000) < 80000u);

    /* 11. Loeschen: Netz endet vor dem Loeschen, danach bleibt alles aus */
    g_case = "App loeschen";
    g_f.hook_hit = 0;
    typ("loeschen ja");
    CHECK(strstr(g_out, "geloescht") != NULL && g_f.hook_hit == 0 && g_app.st == NA_OFF_NOCONFIG && !g_s.powered);
    app_up(); CHECK(g_app.st == NA_OFF_NOCONFIG && g_s.power_ups == 0u);

    /* 12. Flash defekt: Speichern schlaegt fehl, kein Start mit halber Konfiguration */
    g_case = "App Flashfehler";
    configure("DE", "10");
    g_f.er_fail = 1;
    typ("speichern");
    CHECK(strstr(g_out, "nicht gespeichert") != NULL && g_app.st != NA_ON);
    g_f.er_fail = 0;
    app_up(); CHECK(g_app.st == NA_OFF_NOCONFIG);
    CHECK(!leaked());

    /* 13. Speichern scheitert bei gueltigem altem Stand: das Netz laeuft mit diesem wieder an */
    g_case = "App Flashfehler mit altem Stand";
    configure("DE", "10"); typ("speichern");
    CHECK(until_online(200000) < 80000u);
    typ("leistung 8"); g_f.er_fail = 1; typ("speichern"); g_f.er_fail = 0;
    CHECK(g_app.st == NA_ON && until_online(200000) < 80000u && g_app.net.drv.tx_qdbm == 40u);

    /* 14. Messwerte kommen beim Broker an, auch negative */
    g_case = "App Messwerte";
    CHECK(sys_netapp_measure(&g_app, 215, 450u) == 0);
    app_run(3000);
    CHECK(sent_state("{\"v\":1,\"t\":21.5,\"h\":45.0}"));
    CHECK(sys_netapp_measure(&g_app, -5, 1000u) == 0);
    app_run(3000);
    CHECK(sent_state("{\"v\":1,\"t\":-0.5,\"h\":100.0}"));
    {
        sys_gas_t gv;
        memset(&gv, 0, sizeof gv);
        gv.has_sgp30 = 1u; gv.eco2_ppm = 612u; gv.tvoc_ppb = 35u;
        CHECK(sys_netapp_measure_gases(&g_app, 215, 450u, &gv) == 0);
        app_run(3000);
        CHECK(sent_state("{\"v\":1,\"t\":21.5,\"h\":45.0,\"c\":612,\"o\":35}"));
        gv.has_sgp30 = 0u; gv.has_mgas = 1u; gv.no2 = 310u; gv.eth = 420u; gv.voc = 388u; gv.co = 1023u;
        CHECK(sys_netapp_measure_gases(&g_app, 215, 450u, &gv) == 0);
        app_run(3000);
        CHECK(sent_state("{\"v\":1,\"t\":21.5,\"h\":45.0,\"no2\":310,\"eth\":420,\"voc\":388,\"co\":1023}"));
        gv.has_sgp30 = 1u;
        CHECK(sys_netapp_measure_gases(&g_app, 215, 450u, &gv) == 0);
        app_run(3000);
        CHECK(sent_state("{\"v\":1,\"t\":21.5,\"h\":45.0,\"c\":612,\"o\":35,\"no2\":310,\"eth\":420,\"voc\":388,\"co\":1023}"));
        CHECK(sys_netapp_measure_gases(&g_app, 215, 450u, NULL) == 0);
        app_run(3000);
        CHECK(sent_state("{\"v\":1,\"t\":21.5,\"h\":45.0}"));
    }
    typ("loeschen ja");
    CHECK(sys_netapp_measure(&g_app, 215, 450u) == -1);
}

/* ------------------------------------------------------------------ Sensorabbruch: Netz und Funk aus */
static void stored_and_online(const char *name)
{
    g_case = name;
    r_reset(); (void)sys_rng_init(&g_rng, &k_rhw);
    g_blob_err = SYS_BLOB_OK;
    f_reset(); g_f.hook = flash_hook;
    app_up();
    configure("DE", "10"); typ("speichern");
    CHECK(until_online(200000) < 80000u);
    app_run(2000);                                                          /* "online" und Discovery sind beim Broker */
    g_out[0] = '\0';
}
static void stays_off(void)
{
    uint32_t ups = g_s.power_ups, ops = g_s.ops;

    app_run(60000);
    CHECK(g_s.power_ups == ups && g_s.ops == ops && !g_s.powered && !g_app.net.running && g_app.st == NA_HALTED);
    typ("entsperren"); typ("speichern"); app_run(10000);
    CHECK(g_s.power_ups == ups && !g_s.powered && g_app.st == NA_HALTED && sys_netapp_quiet(&g_app));
    CHECK(sys_netapp_measure(&g_app, 215, 450u) == -1 && g_led == 0 && g_rgb == 0 && !g_app.shared.led.user && !g_app.shared.led.rgb);
}
static void t_halt(void)
{
    uint32_t t;

    stored_and_online("Abbruch bei stehender Verbindung");
    CHECK(avail_is("online"));
    g_assoc_at_off = -1;
    sys_netapp_halt(&g_app);
    CHECK(!sys_netapp_quiet(&g_app));                                       /* noch an, bis die Schritte gelaufen sind */
    t = until_quiet(10000);
    CHECK(t >= SYS_HALT_SEND_MS && t < SYS_HALT_MAX_MS);
    CHECK(avail_is("offline"));                                             /* ausdruecklich gesendet, nicht nur letzter Wille */
    CHECK(g_assoc_at_off == 0);                                             /* vor dem Ausschalten vom WLAN abgemeldet */
    CHECK(!g_s.powered && g_s.violations == 0u && g_l.violations == 0u);
    CHECK(count_of("Netz wird abgeschaltet") == 1 && count_of("WLAN-Chip aus") == 1 && !leaked());
    sys_netapp_halt(&g_app); app_run(100);                                  /* mehrfach gerufen: nichts Neues */
    CHECK(count_of("WLAN-Chip aus") == 1);
    typ("status"); CHECK(strstr(g_out, "aus: Sensorabbruch") != NULL && !leaked());
    stays_off();
    typ("loeschen ja"); CHECK(strstr(g_out, "geloescht") != NULL && g_app.st == NA_HALTED);  /* Konsole bleibt bedienbar */

    stored_and_online("Abbruch vor dem ersten Schritt");
    app_up();                                                               /* Neustart: Konfiguration da, Chip noch aus */
    CHECK(g_app.st == NA_ON);
    sys_netapp_halt(&g_app);
    app_run(10);
    CHECK(g_s.power_ups == 0u && g_s.ops == 0u && g_app.st == NA_HALTED && sys_netapp_quiet(&g_app));
    stays_off();

    stored_and_online("Abbruch waehrend des Chipstarts");
    app_up();
    app_run(60);
    CHECK(g_s.powered && !bcm_drv_is_up(&g_app.net.drv));
    sys_netapp_halt(&g_app);
    app_run(20);
    CHECK(!g_s.powered && g_app.st == NA_HALTED);
    stays_off();

    stored_and_online("Abbruch bei verstummtem Broker");
    g_l.dead = 1;
    sys_netapp_halt(&g_app);
    CHECK(until_quiet(10000) <= SYS_HALT_MAX_MS + 100u && !g_s.powered);
    stays_off();

    stored_and_online("Abbruch bei haengendem Chip");
    g_s.hang = 1;
    sys_netapp_halt(&g_app);
    CHECK(until_quiet(10000) <= SYS_HALT_MAX_MS + 100u && !g_s.powered);
    g_s.hang = 0;
    stays_off();

    stored_and_online("Abbruch bei verweigertem Senden");                    /* "offline" kommt nie an: trotzdem aus */
    g_s.no_credit = 1;
    sys_netapp_halt(&g_app);
    CHECK(until_quiet(10000) <= SYS_HALT_MAX_MS + 100u && !g_s.powered);
    g_s.no_credit = 0;
    stays_off();

    stored_and_online("Abbruch bei voller Warteschlange");
    { static const uint8_t x[] = "x"; uint32_t i; for (i = 0; i < 8u; i++) (void)net_enqueue(&g_app.net.net, "test/fuellung", x, 1u, 0); }
    sys_netapp_halt(&g_app);
    CHECK(until_quiet(10000) < SYS_HALT_MAX_MS && avail_is("offline") && !g_s.powered);

    stored_and_online("Abbruch, Warteschlange leert sich nie");             /* dann beendet nur noch die Gesamtfrist */
    sys_netapp_halt(&g_app);
    {
        static const uint8_t x[] = "x";

        for (t = 0; t < 10000u && g_app.st != NA_HALTED; t += 10u) {
            app_run(10);
            (void)net_enqueue(&g_app.net.net, "test/fuellung", x, 1u, 0);
        }
    }
    CHECK(t >= SYS_HALT_MAX_MS - 20u && t <= SYS_HALT_MAX_MS + 100u && !g_s.powered);
    stays_off();

    stored_and_online("Abbruch im gesperrten Zustand");
    { uint32_t i, k; for (i = 0; i < BCM_LOCK_FAILS; i++) { CHECK(until_online(200000) < 80000u); g_s.hang = 1; for (k = 0; k < 60000u && bcm_drv_is_up(&g_app.net.drv); k += 10u) app_run(10); g_s.hang = 0; } }
    CHECK(g_app.net.drv.state == BCM_ST_LOCKED);
    g_out[0] = '\0';
    sys_netapp_halt(&g_app);
    app_run(10);
    CHECK(g_app.st == NA_HALTED && sys_netapp_quiet(&g_app) && count_of("aufgehoben") == 0);
    g_led_edges = 0u; app_run(10000);
    CHECK(g_led_edges == 0u && g_led == 0);
    stays_off();
}

/* ------------------------------------------------------------------ LEDs und Modbus im Gesamtablauf */
#define LED "homesphere/edge/edge-test1/led/"
static void led_cmd(const char *name, const char *text)
{
    char t[80];

    (void)snprintf(t, sizeof t, LED "%s/set", name);
    CHECK(net_sim_publish(&g_l, t, text, (uint32_t)strlen(text), 1, 0) == 1);
    app_run(1500);
}
static int led_topic(const char *name, const char *text)
{
    char           t[80];
    uint32_t       n = 0;
    const uint8_t *d;

    (void)snprintf(t, sizeof t, LED "%s", name);
    d = net_sim_last(&g_l, t, &n, NULL, NULL);
    return d != NULL && n == strlen(text) && memcmp(d, text, n) == 0;
}
static int out_is(int user, int rgb) { return g_led == user && g_rgb == rgb && g_app.shared.led.user == user && g_app.shared.led.rgb == rgb; }
static uint32_t status_uptime(void) { const char *p = strstr(g_out, "Laufzeit: "); return p != NULL ? (uint32_t)strtoul(p + 10, NULL, 10) : 0u; }
static int tag_is(const char *t) { return strcmp(sys_netapp_mode_tag(&g_app), t) == 0; }
static int link_is(const char *t) { return strcmp(sys_netapp_link_tag(&g_app), t) == 0; }
static int rgb_shows(int r, int g, int b) { return g_rgb == 1 && g_rgb_c[0] == r && g_rgb_c[1] == g && g_rgb_c[2] == b; }
static int mode_is(int r, int g, int b) { return tag_is(b ? "MQ" : "MB") && rgb_shows(r, g, b); }                 /* Protokollanzeige, ein Protokoll */
static int mode_both(void) { return tag_is("BI") && (rgb_shows(0, 0, 255) || rgb_shows(255, 80, 0)); }             /* beide: Blau oder Orange */
/* Statusanzeige ueber 4 s: je Lampe '0' dunkel, 'b' zwei kurze Blitze, '1' dauernd, '?' sonst. Reihenfolge Wi-Fi, MQTT, gelb */
static int lamps_are(const char *want)
{
    int      last[3] = { g_wifi, g_mqtt, g_led }, i;
    uint32_t on[3] = { 0 }, rise[3] = { 0 }, t;
    char     got[4] = "???";

    for (t = 0; t < 4000u; t += 10u) {
        const int *v[3] = { &g_wifi, &g_mqtt, &g_led };

        app_run(10);
        for (i = 0; i < 3; i++) { on[i] += *v[i] != 0; rise[i] += *v[i] && !last[i]; last[i] = *v[i]; }
    }
    for (i = 0; i < 3; i++) got[i] = on[i] == 0u ? '0' : on[i] == 400u ? '1' : rise[i] >= 1u && rise[i] <= 3u && on[i] >= 16u && on[i] <= 24u ? 'b' : '?';
    if (strcmp(got, want) == 0) return 1;
    printf("  Lampen %s statt %s (an %u %u %u, Blitze %u %u %u)\n", got, want, on[0], on[1], on[2], rise[0], rise[1], rise[2]);
    return 0;
}
static uint32_t mb_read(uint32_t i, uint32_t at)                             /* ein Register, 0x10000 = keine Antwort */
{
    uint8_t      q[12] = { 0, 1, 0, 0, 0, 6, 1, 3, 0, 0, 0, 1 };
    ns_client_t *c = &g_l.mc[i];

    q[9] = (uint8_t)at;
    c->in_n = 0u;
    net_sim_mc_send(&g_l, i, q, 12u);
    app_run(300);
    return c->in_n == 11u && c->in[7] == 3u ? (uint32_t)c->in[9] << 8 | c->in[10] : 0x10000u;
}
static int topic_is(const char *name, const char *text)                       /* zuletzt gesendet, nicht retained */
{
    char           t[80];
    uint32_t       n = 0;
    uint8_t        r = 9, q = 9;
    const uint8_t *d;

    (void)snprintf(t, sizeof t, "homesphere/edge/edge-test1/%s", name);
    d = net_sim_last(&g_l, t, &n, &r, &q);
    if (text == NULL) return d == NULL;
    if (d == NULL || n != strlen(text) || memcmp(d, text, n) != 0) { printf("  %s: %.*s\n", name, (int)n, d != NULL ? (const char *)d : ""); return 0; }
    return r == 0u && q == 0u;
}
static int page_is(uint32_t page, const char *a, const char *b, const char *c, const char *d)
{
    char l[4][22];

    memset(l, '#', sizeof l);
    sys_netapp_page(&g_app, page, l);
    if (strcmp(l[0], a) == 0 && strcmp(l[1], b) == 0 && strcmp(l[2], c) == 0 && strcmp(l[3], d) == 0) return 1;
    printf("  Seite %u: %.21s|%.21s|%.21s|%.21s\n", (unsigned)page, l[0], l[1], l[2], l[3]);
    return 0;
}
static char g_page[4][22];
/* Luftdruck, Drehrate, Empfangspegel, Tasten und Displayseiten */
static void t_more(void)
{
    sys_sample_t s;
    uint32_t     n;

    stored_and_online("weitere Messwerte und Tasten");
    typ("modbus ein"); typ("speichern");
    CHECK(until_online(200000) < 80000u);
    app_run(4000);
    net_sim_mc_open(&g_l, 0u, NS_BROKER); app_run(500);
    memset(&s, 0, sizeof s);
    sys_netapp_sample(&g_app, &s); app_run(1000);                            /* nichts gueltig: keine Nachricht */
    CHECK(topic_is("motion", NULL) && mb_read(0u, 1u) == 0x80u && mb_read(0u, 29u) == 0xFFCCu && mb_read(0u, 25u) == 0xFFFFu && mb_read(0u, 26u) == 0x8000u);
    s.hts_ok = s.lsm_ok = s.lis_ok = s.gyr_ok = s.press_ok = 1;
    s.press_tenth_hpa = 10132u; s.acc_mg[0] = 12; s.acc_mg[1] = -7; s.acc_mg[2] = 1003; s.gyr_tenth_dps[0] = -3; s.gyr_tenth_dps[1] = 20000; s.mag_mG[0] = -212; s.mag_mG[1] = 49152;
    sys_netapp_sample(&g_app, &s);
    CHECK(sys_netapp_measure(&g_app, 215, 450u) == 0);                       /* Reihenfolge wie in phase2_main.cpp */
    app_run(2000);
    CHECK(topic_is("motion", "{\"v\":1,\"acc\":[12,-7,1003],\"gyr\":[-0.3,2000.0,0.0],\"mag\":[-212,49152,0]}"));
    CHECK(sent_state("{\"v\":1,\"t\":21.5,\"h\":45.0,\"p\":1013.2,\"rssi\":-52}"));
    CHECK(mb_read(0u, 1u) == 0xE7u && mb_read(0u, 25u) == 10132u && mb_read(0u, 26u) == 0xFFFDu && mb_read(0u, 27u) == 20000u && mb_read(0u, 28u) == 0u);
    s.lsm_ok = s.lis_ok = 0;                                                 /* was fehlt, fehlt auch in der Nachricht */
    sys_netapp_sample(&g_app, &s); app_run(2000);
    CHECK(topic_is("motion", "{\"v\":1,\"gyr\":[-0.3,2000.0,0.0]}"));
    s.lsm_ok = s.lis_ok = 1;
    for (n = 0; n < 3u; n++) { s.acc_mg[n] = s.mag_mG[n] = INT32_MIN; s.gyr_tenth_dps[n] = -2147483647; }       /* laengster Fall: kein Ueberlauf */
    sys_netapp_sample(&g_app, &s); app_run(2000);
    CHECK(topic_is("motion", "{\"v\":1,\"acc\":[-2147483648,-2147483648,-2147483648],\"gyr\":[-214748364.7,-214748364.7,-214748364.7],\"mag\":[-2147483648,-2147483648,-2147483648]}"));

    CHECK(topic_is("button/a", NULL) && topic_is("button/b", NULL) && mb_read(0u, 30u) == 0u && mb_read(0u, 31u) == 0u);
    n = g_l.pubs;
    sys_netapp_key(&g_app, 0u); app_run(1000);
    CHECK(topic_is("button/a", "press") && topic_is("button/b", NULL) && g_l.pubs == n + 1u && mb_read(0u, 30u) == 1u && mb_read(0u, 31u) == 0u);
    sys_netapp_key(&g_app, 1u); sys_netapp_key(&g_app, 1u); app_run(1000);
    CHECK(topic_is("button/b", "press") && g_l.pubs == n + 3u && mb_read(0u, 30u) == 1u && mb_read(0u, 31u) == 2u);

    CHECK(page_is(2u, "IP 192.0.2.50", "Maske 255.255.255.0", "GW 192.0.2.1", "DNS 192.0.2.1"));
    g_app.shared.values.uptime_s = 93784u;
    CHECK(page_is(3u, "MAC 02:00:00:43:36:2A", "Laufzeit 1d 02:03:04", "WLAN " SSID, "FW " EDGE_VERSION_STRING "  -52 dBm"));
    g_app.shared.values.uptime_s = 1234u * 86400u;                           /* passt nicht mehr ganz: ohne Sekunden */
    CHECK(page_is(3u, "MAC 02:00:00:43:36:2A", "Laufzeit 1234d 00:00", "WLAN " SSID, "FW " EDGE_VERSION_STRING "  -52 dBm"));

    CHECK(page_is(4u, "IPv6 aus", "", "", ""));
    typ("status"); CHECK(strstr(g_out, "\r\nIPv6: aus\r\n") != NULL);
    g_l.v6 = 1; g_l.prefixes = 2u;
    g_l.prefix[0][0] = 0x20u; g_l.prefix[0][1] = 1u; g_l.prefix[0][2] = 0x0Du; g_l.prefix[0][3] = 0xB8u;
    memset(g_l.prefix[1], 0x5Au, 8u); g_l.prefix[1][0] = 0xFDu;
    typ("ipv6 ein"); typ("speichern");
    CHECK(until_online(200000) < 80000u); app_run(8000);
    CHECK(page_is(4u, "FE80::FF:FE43:362A", "", "FD5A:5A5A:5A5A:5A5A:", "0:FF:FE43:362A"));
    typ("status");
    CHECK(strstr(g_out, "\r\nIPv6: ein Multicast ok Modbus gesperrt 0 Adresse FE80::FF:FE43:362A gueltig Adresse 2001:DB8::FF:FE43:362A gueltig Adresse FD5A:5A5A:5A5A:5A5A:0:FF:FE43:362A gueltig\r\n") != NULL);

    typ("loeschen ja"); app_run(2000);                                       /* Netz aus: Die Tasten zaehlen weiter, die Seiten bleiben lesbar */
    n = g_l.pubs;
    sys_netapp_key(&g_app, 0u); app_run(1000);
    sys_netapp_sample(&g_app, &s);
    CHECK(g_l.pubs == n && g_app.shared.values.keys[0] == 2u && (g_app.shared.values.valid & MB_V_RSSI) == 0u);
    CHECK(page_is(2u, "IP ---", "Maske ---", "GW ---", "DNS ---"));
    sys_netapp_page(&g_app, 3u, g_page); CHECK(strcmp(g_page[0], "MAC ---") == 0 && strcmp(g_page[2], "WLAN ---") == 0 && strcmp(g_page[3], "FW " EDGE_VERSION_STRING) == 0);
    CHECK(g_s.violations == 0u && g_l.violations == 0u);
}
static void t_leds(void)
{
    sys_sample_t s;
    uint32_t     i, t, up;

    stored_and_online("LEDs im Betrieb");
    app_run(SYS_MODE_MS);
    CHECK(out_is(0, 0) && g_rgb_c[0] == 255u && g_rgb_c[2] == 255u);
    led_cmd("user", "ON"); led_cmd("rgb", "ON"); led_cmd("farbe", "10,20,30");
    CHECK(out_is(1, 1) && g_rgb_c[0] == 10u && g_rgb_c[1] == 20u && g_rgb_c[2] == 30u);
    typ("status");
    CHECK(strstr(g_out, "LED: gelb ein RGB ein Farbe 10,20,30 MQTT-Abo angenommen Befehle 3 ungueltig 0\r\n") != NULL && strstr(g_out, "Modbus: aus\r\n") != NULL && strstr(g_out, "Netzpuffer: Heap max ") != NULL);
    CHECK(strstr(g_out, "Netzpuffer:") < strstr(g_out, "Flash-Loeschzeit") && !leaked());
    typ("modbus ein"); typ("speichern");                                     /* Speichern aendert die LEDs nicht */
    app_run(20);
    CHECK(link_is("--"));                              /* noch keine Verbindung */
    CHECK(mode_both() && g_app.shared.led.color[0] == 10u);                  /* beide Protokolle, der Zustand bleibt */
    app_run(SYS_MODE_MS);
    CHECK(out_is(1, 1) && g_rgb_c[0] == 10u && until_online(200000) < 80000u);
    app_run(4000);
    CHECK(out_is(1, 1) && led_topic("user", "ON") && led_topic("farbe", "10,20,30"));
    g_out[0] = '\0';
    g_s.stall = 1; app_run(2000);                                            /* Aussetzer: einmal gemeldet, die Verbindung bleibt */
    CHECK(online() && g_s.stall == 0 && count_of("Bus: erholt 1 beim zweiten Mal 0 nicht erholt 0 Abbruch gescheitert 0 Register 1 bereit 6 Takt ") == 1);
    g_out[0] = '\0';
    g_s.rx_stall = 1u; app_run(2000);                                        /* gescheiterter Empfang: ebenso */
    CHECK(online() && g_s.rx_stall == 0u && count_of("Empfang: gemeldet ") == 1 && count_of(" Inhalt Fehler 0 gefunden 0 verworfen 1 offen 0 ") == 1);
    g_out[0] = '\0';
    chip_sim_lose(&g_s, 5u, 7u); app_run(2000);
    CHECK(count_of("WLAN: Ausfaelle gesamt 0 Grund 0 Schritt 0 Zustand 0 Abmeldungen 1 Ereignis 5 Status 0 Grund 7 ") == 1 && count_of("SDIO: Test") == 1);   /* genau einmal gemeldet */
    CHECK(link_is("--"));
    CHECK(!online() && out_is(1, 1) && until_online(200000) < 80000u && out_is(1, 1));

    /* Messwerte: ungueltig bis zum ersten Rahmen, dann je Rahmen, einzelne Ausfaelle nur am Gueltig-Bit */
    CHECK(link_is("MQ"));                              /* BI: nur MQTT verbunden */
    net_sim_mc_open(&g_l, 0u, NS_BROKER); app_run(500);
    CHECK(link_is("BI"));                              /* und eine Gegenstelle */
    g_l.tcp_reset = 1; net_sim_close(&g_l); app_run(500);                    /* Broker weg, Modbus steht: oben BI, unten MB */
    g_out[0] = '\0'; typ("status");
    CHECK(tag_is("BI") && link_is("MB") && strstr(g_out, "\r\nVerbunden: MB\r\n") != NULL);
    g_l.tcp_reset = 0;
    CHECK(until_online(200000) < 80000u && link_is("BI"));
    CHECK(mb_read(0u, 1u) == 0u && mb_read(0u, 21u) == 0xFFFFu && mb_read(0u, 4u) == 0x8000u);
    memset(&s, 0, sizeof s);
    s.hts_ok = s.lsm_ok = s.lis_ok = 1; s.temp_tenth_c = -12; s.hum_tenth_pct = 456u; s.acc_mg[0] = -40000; s.acc_mg[1] = 40000; s.acc_mg[2] = -5; s.mag_mG[0] = -70000;
    s.gas.has_mgas = 1u; s.gas.no2 = 70000u; s.gas.co = 5u;
    sys_netapp_sample(&g_app, &s);
    CHECK(mb_read(0u, 1u) == 0x97u && mb_read(0u, 4u) == 0xFFF4u && mb_read(0u, 5u) == 456u && mb_read(0u, 6u) == 0x8001u && mb_read(0u, 7u) == 0x7FFFu && mb_read(0u, 8u) == 0xFFFBu);
    CHECK(mb_read(0u, 9u) == 0xFFFEu && mb_read(0u, 10u) == 0xEE90u && mb_read(0u, 15u) == 0xFFFFu && mb_read(0u, 17u) == 0xFFFFu && mb_read(0u, 20u) == 5u);
    app_run(7000);
    CHECK(mb_read(0u, 21u) >= 7u && mb_read(0u, 21u) <= 12u);
    up = mb_read(0u, 3u); app_run(10000);
    CHECK(mb_read(0u, 3u) >= up + 9u && mb_read(0u, 3u) <= up + 11u && up > 20u);
    s.hts_ok = 0;                                                            /* kurzer Sensorfehler: LEDs und Verbindung bleiben */
    sys_netapp_sample(&g_app, &s);
    CHECK(mb_read(0u, 1u) == 0x96u && mb_read(0u, 4u) == 0x8000u && mb_read(0u, 21u) <= 1u && out_is(1, 1) && g_l.mc[0].st == 2);
    g_out[0] = '\0'; typ("status");
    CHECK(strstr(g_out, "Modbus: Port 502 offen Gegenstellen 1 Anfragen ") != NULL);

    /* Sensorabbruch: Zustand aus UND Ausgang mit "aus" gerufen, MQTT meldet es noch, Modbus endet */
    g_led = g_rgb = 7;
    sys_netapp_halt(&g_app);
    app_run(10);
    CHECK(!g_app.shared.led.user && !g_app.shared.led.rgb);
    CHECK(g_led == 0 && g_rgb == 0);
    CHECK(until_quiet(10000) < SYS_HALT_MAX_MS && avail_is("offline") && led_topic("user", "OFF") && led_topic("rgb", "OFF") && led_topic("farbe", "10,20,30"));
    CHECK(!modbus_tcp_stats()->listening && modbus_tcp_stats()->conns == 0u && g_l.mc[0].st == 9);
    stays_off();
    app_up();                                                                /* Neustart: aus und Weiss */
    app_run(20);
    CHECK(mode_both() && !g_app.shared.led.user && !g_app.shared.led.rgb);
    app_run(SYS_MODE_MS - 100u);
    CHECK(mode_both());
    app_run(100);
    CHECK(g_rgb == 0 && g_rgb_c[0] == 255u && g_rgb_c[1] == 255u && g_rgb_c[2] == 255u);

    /* Protokollanzeige: ein Befehl beendet sie, ein Sensorabbruch auch, ohne laufendes Netz gibt es sie nicht */
    app_up(); app_run(20);
    CHECK(mode_both());
    g_app.shared.led.user = g_app.shared.led.taken = 1u; app_run(10);
    CHECK(mode_both() && g_led == 1);
    g_app.shared.led.color[1] = 9u; app_run(10);
    CHECK(out_is(1, 0) && g_rgb_c[1] == 9u);
    app_run(1000);
    CHECK(out_is(1, 0));
    app_up(); app_run(20);
    CHECK(mode_both());
    sys_netapp_halt(&g_app); app_run(10);
    CHECK(out_is(0, 0) && tag_is("--"));
    app_run(1000);
    CHECK(out_is(0, 0));

    stored_and_online("Blinken der Sperre hat Vorrang");
    app_up(); app_run(20);
    CHECK(mode_is(0, 0, 255) && link_is("--"));        /* nur MQTT: blau */
    CHECK(until_online(200000) < 80000u && link_is("MQ"));
    app_run(1000);
    led_cmd("user", "ON"); led_cmd("rgb", "ON");
    for (i = 0; i < BCM_LOCK_FAILS; i++) { CHECK(until_online(200000) < 80000u); g_s.hang = 1; for (t = 0; t < 60000u && bcm_drv_is_up(&g_app.net.drv); t += 10u) app_run(10); g_s.hang = 0; }
    app_run(200);                                                            /* bis zum naechsten Netztakt */
    CHECK(g_app.net.drv.state == BCM_ST_LOCKED && tag_is("MQ") && link_is("--") && strcmp(g_oled[0], "WLAN GESPERRT") == 0);
    g_led_edges = 0u; app_run(20000);
    CHECK(g_led_edges >= 29u && g_led_edges <= 31u && g_rgb == 1 && g_app.shared.led.user);
    typ("entsperren"); app_run(100);
    CHECK(out_is(1, 1));

    stored_and_online("nur Modbus");
    typ("broker"); typ("mqtt aus"); typ("modbus ein"); typ("speichern");
    app_run(20);
    CHECK(mode_is(255, 80, 0));                                              /* nur Modbus: orange */
    app_run(8000);
    CHECK(link_is("--"));
    net_sim_mc_open(&g_l, 0u, NS_BROKER); app_run(500);
    CHECK(link_is("MB"));
    chip_sim_lose(&g_s, 5u, 7u);
    for (i = 0; i < 2000u && net_wifi_state(&g_app.net.net) == WIFI_ST_CONNECTED; i += 10u) app_run(10);
    app_run(10);                                                             /* WLAN weg: Die Gegenstelle ist sofort abgemeldet */
    CHECK(net_wifi_state(&g_app.net.net) != WIFI_ST_CONNECTED && modbus_tcp_stats()->conns == 0u && link_is("--"));
    for (i = 0; i < 80000u && net_wifi_state(&g_app.net.net) != WIFI_ST_CONNECTED; i += 10u) app_run(10);
    app_run(3000);
    net_sim_mc_open(&g_l, 0u, NS_BROKER); app_run(500);
    CHECK(link_is("MB"));                              /* nach der Rueckkehr wieder erreichbar */
    net_sim_mc_rst(&g_l, 0u); app_run(500);                                  /* Gegenstelle weg */
    CHECK(link_is("--"));
    net_sim_mc_open(&g_l, 0u, NS_BROKER); app_run(500);
    CHECK(g_app.st == NA_ON && mb_read(0u, 0u) == 1u && !leaked());
    CHECK(sys_netapp_measure(&g_app, 215, 450u) == 0);
    t = g_l.pubs; app_run(5000);
    CHECK(g_l.pubs == t && g_s.violations == 0u && g_l.violations == 0u);
    sys_netapp_halt(&g_app);
    CHECK(until_quiet(10000) < SYS_HALT_MAX_MS && g_l.mc[0].st == 9 && g_assoc_at_off == 0);
    stays_off();
}

/* ------------------------------------------------------------------ Statusanzeige: gruen WLAN, blau MQTT, gelb Modbus */
static void t_lamps(void)
{
    uint32_t i, t, blue = 0, orange = 0, swaps = 0;
    int      was = -1;

    stored_and_online("Statusanzeige");
    CHECK(lamps_are("110"));                                                 /* nur MQTT: gelb bleibt dunkel */
    g_l.tcp_reset = 1; net_sim_close(&g_l);
    for (i = 0; i < 2000u && net_mqtt_state(&g_app.net.net) == MQTT_ST_CONNECTED; i += 10u) app_run(10);
    app_run(10);
    CHECK(i < 1200u);                                                        /* der Automat prueft nur ab und zu */
    CHECK(lamps_are("1b0"));                                                 /* Broker weg */
    g_l.tcp_reset = 0;
    CHECK(until_online(200000) < 80000u);
    typ("modbus ein"); typ("speichern");
    app_run(20);
    for (t = 20u; t < SYS_MODE_MS - 20u; t += 10u) {                         /* beide: Blau und Orange im Wechsel, nie Gruen */
        int b = rgb_shows(0, 0, 255), o = rgb_shows(255, 80, 0);

        CHECK(b != o);
        blue += (uint32_t)b; orange += (uint32_t)o; swaps += was >= 0 && was != b; was = b;
        app_run(10);
    }
    CHECK(swaps == 9u && blue >= 240u && orange >= 240u);
    CHECK(until_online(200000) < 80000u);
    CHECK(lamps_are("11b"));                                                 /* keine Gegenstelle */
    net_sim_mc_open(&g_l, 0u, NS_BROKER); app_run(500);
    CHECK(lamps_are("111") && !g_app.shared.led.user);                       /* gemeldet wird der geschaltete Zustand, nicht die Anzeige */
    led_cmd("rgb", "ON"); led_cmd("rgb", "OFF");
    CHECK(lamps_are("111"));                                                 /* die RGB-LED nimmt Gelb nicht weg */
    chip_sim_lose(&g_s, 5u, 7u); app_run(1000);
    for (i = 0; i < 2000u && ip_port_has_addr(); i += 10u) app_run(10);
    CHECK(g_wifi != 1 || g_now % 2000u < 120u);
    CHECK(until_online(200000) < 80000u && lamps_are("11b"));
    net_sim_mc_open(&g_l, 0u, NS_BROKER); app_run(500);
    led_cmd("user", "OFF");
    CHECK(lamps_are("110"));                                                 /* ab dem ersten Befehl gehoert Gelb der Gegenstelle */
    led_cmd("user", "ON");
    CHECK(lamps_are("111"));
    typ("speichern"); CHECK(until_online(200000) < 80000u && lamps_are("111"));       /* auch nach einem Neustart des Netzes */

    for (i = 0; i < BCM_LOCK_FAILS; i++) { CHECK(until_online(200000) < 80000u); g_s.hang = 1; for (t = 0; t < 60000u && bcm_drv_is_up(&g_app.net.drv); t += 10u) app_run(10); g_s.hang = 0; }
    app_run(200);
    CHECK(g_app.net.drv.state == BCM_ST_LOCKED);
    t = 0; was = g_mqtt; g_led_edges = 0u;
    for (i = 0; i < 20000u; i += 10u) { app_run(10); CHECK(g_wifi == 0); t += g_mqtt && !was; was = g_mqtt; }
    CHECK(t >= 9u && t <= 11u && g_led_edges >= 29u && g_led_edges <= 31u);  /* Gelb: Muster der Sperre, drei Blitze */
    typ("entsperren"); app_run(10);
    CHECK(until_online(200000) < 80000u);
    app_up();                                                                /* Neustart gibt Gelb wieder frei */
    CHECK(until_online(200000) < 80000u && lamps_are("11b"));
    sys_netapp_halt(&g_app); app_run(10);
    CHECK(g_wifi == 0 && g_mqtt == 0 && g_led == 0 && lamps_are("000"));

    stored_and_online("Statusanzeige nur Modbus");
    typ("broker"); typ("mqtt aus"); typ("modbus ein"); typ("speichern");
    app_run(8000);
    CHECK(lamps_are("10b"));
    net_sim_mc_open(&g_l, 0u, NS_BROKER); app_run(500);
    CHECK(lamps_are("101"));
    typ("loeschen ja"); app_run(100);
    CHECK(lamps_are("000"));                                                 /* ohne Konfiguration dunkel */
}

/* ------------------------------------------------------------------ Neustart auf Anforderung */
static uint32_t until_reset(uint32_t max)
{
    uint32_t t0 = g_now;

    while (g_now - t0 < max && g_resets == 0u) app_run(10);
    return g_resets != 0u ? g_reset_at - t0 : max;
}
static uint32_t mb_write(uint32_t i, uint32_t v)                             /* Register 111: 0 = Echo, sonst Ausnahme, 99 = keine Antwort */
{
    uint8_t      q[12] = { 0, 2, 0, 0, 0, 6, 1, 6, 0, 111, 0, 0 };
    ns_client_t *c = &g_l.mc[i];

    q[10] = (uint8_t)(v >> 8); q[11] = (uint8_t)v;
    c->in_n = 0u;
    net_sim_mc_send(&g_l, i, q, 12u);
    app_run(300);
    return c->in_n == 12u && memcmp(c->in + 6, q + 6, 6u) == 0 ? 0u : c->in_n == 9u && c->in[7] == 0x86u ? c->in[8] : 99u;
}
static void t_restart(void)
{
    uint32_t code, t;

    stored_and_online("Neustart an der Konsole");                            /* auch ohne Schalter und in der Sperrzeit */
    typ("status");
    CHECK(strstr(g_out, "Start: Einschalten\r\nNetz: an\r\nVerbunden: MQ\r\nLaufzeit: ") != NULL && status_uptime() == g_app.shared.values.uptime_s && strstr(g_out, "Fernneustart: aus\r\nFernleistung: MQTT aus Modbus aus\r\n") != NULL && g_l.subs == 1u);
    typ("neustart jetzt"); app_run(5000);
    CHECK(g_resets == 0u && online());
    g_out[0] = '\0'; g_assoc_at_off = -1;
    typ("neustart");
    CHECK(strcmp(g_out, "ok\r\n") == 0 && g_resets == 0u);
    t = until_reset(10000);
    CHECK(t >= SYS_RESTART_MS + SYS_HALT_SEND_MS && t < SYS_RESTART_MS + SYS_HALT_MAX_MS + 100u && g_marker == (RS_MARK | RS_CONSOLE));
    CHECK(avail_is("offline") && g_assoc_at_off == 0 && !g_s.powered && g_s.violations == 0u && g_l.violations == 0u);
    CHECK(count_of("Neustart angefordert ueber Konsole\r\n") == 1 && count_of("Neustart: Netz wird abgeschaltet") == 1 && count_of("Sensorabbruch") == 0 && !leaked());
    app_run(5000);
    CHECK(g_resets == 1u);                                                   /* genau einmal */

    stored_and_online("Neustart ueber MQTT");
    typ("fernneustart ein"); typ("modbus ein"); typ("speichern");
    CHECK(until_online(200000) < 80000u);
    app_run(2000);
    CHECK(g_app.shared.restart.on && g_app.shared.restart.code != 0u);
    code = g_app.shared.restart.code;
    app_up();                                                                /* neuer Startvorgang: Sperrzeit und neuer Code */
    CHECK(until_online(200000) < 50000u && g_app.shared.restart.code != 0u && g_app.shared.restart.code != code);
    app_run(1000);
    code = g_app.shared.restart.code;
    CHECK(net_sim_publish(&g_l, "homesphere/edge/edge-test1/sys/reboot/set", "RESET", 5u, 1, 0) == 1);
    app_run(6000);
    CHECK(g_resets == 0u && online() && g_app.shared.restart.rejected == 1u);
    g_out[0] = '\0'; typ("status");
    CHECK(strstr(g_out, "Fernneustart: Sperrzeit MQTT-Abo angenommen abgelehnt 1\r\n") != NULL && strstr(g_out, "Fernneustart:") < strstr(g_out, "Flash-Loeschzeit"));
    typ("leistung 8"); typ("speichern");                                     /* Netz neu gestartet, nicht das Board: derselbe Code */
    CHECK(until_online(200000) < 80000u && g_app.shared.restart.code == code);
    while (g_app.shared.values.uptime_s < RS_LOCK_S) app_run(1000);
    CHECK(until_online(200000) < 80000u);
    app_run(2000);
    g_out[0] = '\0'; typ("status");
    CHECK(strstr(g_out, "Fernneustart: bereit MQTT-Abo angenommen abgelehnt 1\r\n") != NULL);
    g_l.pubacks = 0u;
    CHECK(net_sim_publish(&g_l, "homesphere/edge/edge-test1/sys/reboot/set", "RESET", 5u, 1, 0) == 1);
    t = until_reset(10000);
    CHECK(t < SYS_RESTART_MS + SYS_HALT_MAX_MS + 300u && g_marker == (RS_MARK | RS_MQTT) && g_l.pubacks == 1u && avail_is("offline"));

    stored_and_online("Neustart ueber Modbus");
    typ("fernneustart ein"); typ("modbus ein"); typ("mqtt aus"); typ("speichern");
    app_run(10000);
    net_sim_mc_open(&g_l, 0u, NS_BROKER); net_sim_mc_open(&g_l, 1u, NS_OTHER); app_run(500);
    code = mb_read(0u, 110u);
    CHECK(code != 0u && code < 0x10000u && mb_read(1u, 110u) == code && mb_read(0u, 111u) == 0u);        /* fuer alle gleich */
    g_app.shared.values.uptime_s = RS_LOCK_S - 5u;
    CHECK(mb_write(0u, code) == 6u && mb_write(0u, code ^ 1u) == 3u);
    app_run(6000);
    CHECK(g_resets == 0u && mb_read(1u, 110u) == code && g_app.shared.restart.rejected == 2u);
    t = g_now;
    CHECK(mb_write(1u, code) == 0u && g_resets == 0u);                       /* die Antwort geht vor dem Abschalten hinaus */
    CHECK(mb_write(0u, code) != 0u);                                         /* die zweite Anforderung kommt zu spaet */
    (void)until_reset(10000);
    CHECK(g_resets == 1u && g_reset_at - t < SYS_RESTART_MS + SYS_HALT_MAX_MS + 300u && g_marker == (RS_MARK | RS_MODBUS) && g_l.mc[1].st == 9);

    stored_and_online("Neustart bei haengendem Chip");                       /* die Frist gilt immer */
    g_s.hang = 1; typ("neustart");
    CHECK(until_reset(10000) <= SYS_RESTART_MS + SYS_HALT_MAX_MS + 100u && g_resets == 1u);
    g_s.hang = 0;
    stored_and_online("Neustart bei verstummtem Broker");
    g_l.dead = 1; typ("neustart");
    CHECK(until_reset(10000) <= SYS_RESTART_MS + SYS_HALT_MAX_MS + 100u && g_resets == 1u);

    stored_and_online("Neustart nach Sensorabbruch");                        /* nur noch an der Konsole */
    sys_netapp_halt(&g_app);
    CHECK(until_quiet(10000) < SYS_HALT_MAX_MS);
    app_run(1000); CHECK(g_resets == 0u);
    typ("neustart");
    CHECK(until_reset(10000) <= SYS_RESTART_MS + 100u && g_marker == (RS_MARK | RS_CONSOLE));
    stored_and_online("Sensorabbruch waehrend des Neustarts");
    typ("neustart"); app_run(600);
    sys_netapp_halt(&g_app);
    CHECK(until_reset(10000) <= SYS_HALT_MAX_MS + 100u && g_resets == 1u);

    stored_and_online("Neustart ohne Netz");
    typ("loeschen ja"); CHECK(g_app.st == NA_OFF_NOCONFIG);
    typ("neustart");
    CHECK(until_reset(10000) <= SYS_RESTART_MS + 100u && g_resets == 1u);
}

static void ram32(uint32_t a, uint32_t v) { le(g_s.ram + a, v); }
static void t_dump(void)                                                     /* Hinterlassenschaft des Chips auf der Konsole */
{
    stored_and_online("Chipspeicher");
    CHECK(g_app.net.drv.dump.st == 0u && count_of("Chipspeicher") == 0);
    ram32(SIM_RAM - 4u, 0x30000u);
    memset(g_s.ram + 0x30000u, 0, 0x4000u);
    ram32(0x30000u, 0x603u); ram32(0x30004u, 0x31000u); ram32(0x30008u, 0x31100u); ram32(0x30010u, 77u); ram32(0x30014u, 0x31200u);
    ram32(0x31000u, 4u); ram32(0x31044u, 17u); ram32(0x31048u, 18u); ram32(0x3104Cu, 19u);
    strcpy((char *)g_s.ram + 0x31100u, "x < y");
    ram32(0x31208u, 0x32000u); ram32(0x3120Cu, 512u); ram32(0x31210u, 15u);
    memcpy(g_s.ram + 0x32000u, "erste\r\nzweite\r", 15u);
    g_out[0] = '\0';
    g_s.stall = 3;                                                           /* Register nicht mehr lesbar */
    app_run(5000);
    CHECK(count_of("Chipspeicher: Stand 2 Zeiger 196608 Merker 1539 Zeile 77 Absturz Art 4 Stelle 19 von 18 Stapel 17 Zeichen 12 Schritt 0\r\nChip! x < y\r\nChip> erste\r\nChip> zweite\r\n") == 1);
    CHECK(count_of("Chip> ") == 2 && !leaked());
    g_out[0] = '\0';
    typ("status");                                                           /* status nennt nur die Kennzahlen */
    CHECK(count_of("Chipspeicher: Stand 2 ") == 1 && count_of("Chip> ") == 0 && count_of("Chip! ") == 0 && !leaked());
}

int main(void)
{
    r_reset();
    t_ring();
    t_sha();
    t_rng();
    t_flash();
    t_lock_view();
    t_blob();
    t_blob_factory();
    t_blob_ext();
    t_sdio_unit();
    t_sdio_diag();
    r_reset();
    t_app();
    t_halt();
    t_leds();
    t_lamps();
    t_more();
    t_restart();
    t_dump();
    printf("test_sys: %d Pruefungen, %d Fehler\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
