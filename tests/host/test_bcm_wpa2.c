/*
 * test_bcm_wpa2.c - bcm_drv.c mit eigener WPA2-Anmeldung (BCM_HOST_WPA2 1) gegen den simulierten Chip und den Testrouter.
 * Alles, was nicht die Anmeldung betrifft (Start, Land, Leistung, Erholung), prueft test_bcm_drv.c.
 */
#include <stdio.h>
#include <string.h>
#include "bcm_drv.h"
#include "chip_sim.h"
#include "sim_ap.h"

static int g_fail, g_pass;
static const char *g_case = "";
#define CHECK(c) do { if (c) g_pass++; else { if (g_fail++ < 40) printf("FAIL %s: %s (Zeile %d)\n", g_case, #c, __LINE__); } } while (0)

#define FW_LEN 20000u
#define NV_LEN 741u
#define SSID   "TESTNETZ"
#define PSK    "testpass123"

static uint8_t    g_fw[FW_LEN], g_nv[NV_LEN];
static chip_sim_t g_s;
static sim_ap_t   g_a;
static bcm_drv_t  g_d;
static uint32_t   g_now, g_max_ops, g_rnd = 0x43362u, g_eth_n, g_eapol_up, g_keyed_eth, g_early_up;
static int        g_rng_fail;
static uint8_t    g_keep[4][16];            /* Schluessel, nach denen am Ende gesucht wird */

static uint32_t rnd(void) { g_rnd ^= g_rnd << 13; g_rnd ^= g_rnd >> 17; g_rnd ^= g_rnd << 5; return g_rnd * 0x9E3779B1u >> 8; }
static int rng(void *c, uint8_t *o, uint32_t n) { (void)c; if (g_rng_fail) return -1; while (n--) *o++ = (uint8_t)rnd(); return 0; }
static void on_eth(void *ctx, const uint8_t *eth, uint16_t len)
{
    (void)ctx; (void)len; g_eth_n++;
    if (eth[12] == 0x88u && eth[13] == 0x8Eu) g_eapol_up++;
    if (g_s.keyed != 3) g_keyed_eth++;
}
static void swallow(void *ctx, const uint8_t *eth, uint32_t len) { (void)ctx; (void)eth; (void)len; }
static int init(int with_rng, int net)
{
    bcm_bus_t b; bcm_config_t c;
    b.ctx = &g_s; b.power = chip_sim_power; b.enumerate = chip_sim_enumerate; b.write = chip_sim_write; b.read = chip_sim_read; b.irq = chip_sim_irq;
    memset(&c, 0, sizeof c);
    c.fw = g_fw; c.fw_len = FW_LEN; c.nvram = g_nv; c.nvram_len = NV_LEN; c.on_eth = on_eth; memcpy(c.country, "DE", 3u); c.tx_dbm = 10;
    c.net = (uint8_t)net; if (with_rng) c.rng = rng;
    memset(&g_d, 0, sizeof g_d);
    return bcm_drv_init(&g_d, &b, &c);
}
static void fresh(const char *name)
{
    g_case = name; g_rng_fail = 0; g_eth_n = g_eapol_up = g_keyed_eth = g_early_up = 0;
    chip_sim_init(&g_s);
    g_s.fw = g_fw; g_s.fw_len = FW_LEN; g_s.nvram = g_nv; g_s.nvram_len = NV_LEN; g_s.ap_ssid = SSID; g_s.ap_psk = PSK; g_s.on_eth = swallow;
    sim_ap_attach(&g_a, &g_s);
    g_now = 1000u; chip_sim_time(&g_s, g_now);
    CHECK(init(1, 1) == 0);
}
static void run(uint32_t ms)
{
    uint32_t i, o;
    while (ms-- != 0u) {
        g_now++; chip_sim_time(&g_s, g_now);
        for (i = 0; i < 4u; i++) { o = g_s.ops; bcm_drv_step(&g_d, g_now); if (g_s.ops - o > g_max_ops) g_max_ops = g_s.ops - o;
            g_early_up += bcm_drv_is_up(&g_d) && g_s.assoc && g_s.keyed != 3; }
    }
}
static uint32_t until(bcm_state_t st, uint32_t max) { uint32_t t = 0; while (g_d.state != st && t < max) { run(1); t++; } return t; }
static int join(uint32_t ms) { return bcm_drv_join(&g_d, SSID, PSK) == 0 && until(BCM_ST_UP, ms) < ms && bcm_drv_join_status(&g_d) == 0; }
static int find(const void *p, size_t n, const void *k, size_t kn) { size_t i; for (i = 0; i + kn <= n; i++) if (memcmp((const uint8_t *)p + i, k, kn) == 0) return 1; return 0; }
static void done(void)
{
    CHECK(g_a.old_sets == 0u || strcmp(g_case, "Zufallsstoerungen") == 0);
    if (g_s.violations != 0u) printf("  %s: %u Verstoesse, erster: %s\n", g_case, (unsigned)g_s.violations, g_s.what);
    CHECK(g_s.violations == 0u && g_a.reinstalls == 0u && g_a.key_before_m4 == 0u && g_eapol_up == 0u && g_keyed_eth == 0u && g_early_up == 0u);
    CHECK(!find(&g_d, sizeof g_d, PSK, sizeof PSK - 1u));       /* das Kennwort steht nirgends im Treiber */
}
static int secrets(void)                                        /* Sitzungsschluessel noch im Treiber? */
{
    if (!g_a.ap.ptk_ok) return 0;                               /* es gab nie welche */
    return find(&g_d, sizeof g_d, g_a.ap.ptk, 16) || find(&g_d, sizeof g_d, g_a.ap.ptk + 16, 16) || find(&g_d, sizeof g_d, g_a.ap.ptk + 32, 16) ||
           find(&g_d, sizeof g_d, g_a.ap.gtk, 16);
}
static int tx(void) { uint8_t e[60] = { 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0x01, 2, 0, 0, 0, 0, 1, 8, 0 }; return bcm_drv_send(&g_d, e, sizeof e); }

static void t_good(void)
{
    static const char *const names[] = { "bsscfg:sup_wpa", "wpaie", "", "", "", "", "", "", "wsec_key", "wsec_key" };
    static const uint32_t cmds[] = { 263, 263, 165, 134, 22, 52, 26, 23, 263, 263 };
    uint32_t i, n, steps;

    fresh("Anmeldung");
    CHECK(until(BCM_ST_READY, 6000) < 6000u); n = g_s.trace_n;
    CHECK(join(9000)); steps = g_d.pmk_steps;
    CHECK(steps == SYS_PBKDF2_ROUNDS / BCM_PMK_ROUNDS && g_d.pmk == 2u);
    for (i = 0; i < 10u; i++) { CHECK(g_s.trace[n + i].cmd == cmds[i]); CHECK(strcmp(g_s.trace[n + i].name, names[i]) == 0); }
    CHECK(g_s.trace_n == n + 10u && g_s.trace[n].data[4] == 0u);
    for (i = 0; i < g_s.trace_n; i++) CHECK(g_s.trace[i].cmd != 268u);      /* Kennwort geht nie an den Chip */
    CHECK(g_a.ptk_sets == 1u && g_a.gtk_sets == 1u && g_a.ap.m4 == 1u && g_a.ap.bad == 0u);
    CHECK(!find(&g_d, sizeof g_d, g_a.ap.ptk + 32, 16));        /* Paarschluessel ist nur noch im Chip */
    CHECK(tx() == 0 && g_s.data_frames == 1u);
    run(5000); CHECK(bcm_drv_is_up(&g_d));
    memcpy(g_keep[0], g_d.wpa.kdf.key, 16);
    bcm_drv_leave(&g_d); CHECK(!secrets() && tx() != 0); run(50);
    CHECK(!g_s.assoc && join(1000) && g_d.pmk_steps == steps && g_a.assocs == 2u);      /* PMK bleibt: sofort wieder da */
    bcm_drv_off(&g_d); CHECK(!secrets() && find(&g_d, sizeof g_d, g_keep[0], 16));
    done();

    fresh("anderes Netz rechnet neu");
    CHECK(join(9000)); g_s.ap_ssid = "ANDERES"; memset(g_a.psk, 0, sizeof g_a.psk);
    CHECK(bcm_drv_join(&g_d, "ANDERES", PSK) == 0 && g_d.pmk == 1u && until(BCM_ST_UP, 9000) < 9000u);
    g_s.ap_psk = "zweites-kennwort";
    CHECK(bcm_drv_join(&g_d, "ANDERES", "zweites-kennwort") == 0 && g_d.pmk == 1u);
    run(20); CHECK(bcm_drv_join(&g_d, "ANDERES", "zweites-kennwort") == 0 && g_d.pmk_steps != 0u);      /* dieselbe Rechnung laeuft weiter */
    CHECK(until(BCM_ST_UP, 9000) < 9000u);
    done();

    fresh("Nachricht 1 vor den Meldungen des Chips");
    g_a.early_m1 = 1; CHECK(join(9000) && g_a.sent_m1 == 1u && g_a.ap.m2 == 1u); done();
    fresh("Antwort auf den Gruppenschluessel bleibt aus");      /* solange darf nichts als verbunden gelten */
    CHECK(until(BCM_ST_READY, 6000) < 6000u); g_s.drop_at = g_s.requests + 10u; g_s.drop_n = 1;
    CHECK(join(9000) && g_d.resends == 1u && g_a.gtk_sets == 1u); done();
    fresh("ueberlanger EAPOL-Rahmen, bevor der Router bekannt ist");
    { static uint8_t j[400]; memset(j, 0x5A, sizeof j); memcpy(j, g_s.mac, 6); memcpy(j + 6, g_s.bssid, 6); j[12] = 0x88; j[13] = 0x8E;
      CHECK(bcm_drv_join(&g_d, SSID, PSK) == 0); for (i = 0; i < 9000u && !g_s.assoc; i++) run(1);
      CHECK(!g_d.bssid_ok && chip_sim_eth(&g_s, j, sizeof j, 0u) == 0); run(5); CHECK(g_d.eap_early == 0u && g_d.state == BCM_ST_JOINING && until(BCM_ST_UP, 3000) < 3000u); }
    done();
    fresh("laengste Angaben");
    { static char s[33], p[64]; memset(s, 'S', 32); memset(p, 'P', 63); g_s.ap_ssid = s; g_s.ap_psk = p;
      CHECK(bcm_drv_join(&g_d, s, p) == 0 && until(BCM_ST_UP, 9000) < 9000u); }
    done();
}

static void t_loss(void)
{
    fresh("Nachricht 1 verloren"); g_a.lose_m1 = 2; CHECK(join(12000) && g_a.sent_m1 == 3u); done();
    fresh("Nachricht 2 verloren"); g_a.lose_m2 = 2; CHECK(join(12000) && g_a.sent_m1 == 3u); done();
    fresh("Nachricht 3 verloren"); g_a.lose_m3 = 2; CHECK(join(12000) && g_a.sent_m3 == 3u && g_a.ptk_sets == 1u); done();
    fresh("Nachricht 4 verloren (KRACK)"); g_a.lose_m4 = 2; CHECK(join(12000)); run(4000);
    CHECK(g_a.sent_m3 == 3u && g_a.ap.m4 == 1u && g_a.ptk_sets == 1u && g_a.gtk_sets == 1u && bcm_drv_is_up(&g_d)); done();
}

static void t_wrong(void)
{
    uint32_t t;
    fresh("falsches Kennwort"); g_s.ap_psk = "anderespass";
    CHECK(until(BCM_ST_READY, 6000) < 6000u && bcm_drv_join(&g_d, SSID, PSK) == 0);
    for (t = 0; t < 15000u && bcm_drv_join_status(&g_d) == 1; t++) run(1);
    CHECK(t < 9000u && bcm_drv_join_status(&g_d) == -1 && g_d.join_err == BCM_JOIN_KEY && g_d.state == BCM_ST_READY && g_a.ptk_sets == 0u && g_a.ap.m2 == 0u && g_a.sent_m1 == 4u);
    CHECK(g_d.fail_total == 0u); g_s.ap_psk = PSK; CHECK(join(9000)); done();

    fresh("Router schweigt nach Nachricht 2, Frist des Aufrufers"); g_a.stop_after_m2 = 1;
    CHECK(until(BCM_ST_READY, 6000) < 6000u && bcm_drv_join(&g_d, SSID, PSK) == 0); run(3500);
    CHECK(g_d.state == BCM_ST_JOINING); bcm_drv_leave(&g_d); CHECK(g_d.join_err == BCM_JOIN_KEY && !secrets()); run(20); CHECK(!g_s.assoc); done();

    fresh("Netz verlangt TKIP"); g_a.tkip = 1;
    CHECK(bcm_drv_join(&g_d, SSID, PSK) == 0); for (t = 0; t < 15000u && bcm_drv_join_status(&g_d) == 1; t++) run(1);
    CHECK(bcm_drv_join_status(&g_d) == -1 && g_d.join_err == BCM_JOIN_KEY && g_d.wpa.err == WPA2_E_CIPHER && g_a.ptk_sets == 0u); done();

    fresh("Netz fehlt"); g_s.ap_ssid = "WEG"; CHECK(bcm_drv_join(&g_d, SSID, PSK) == 0); run(5000);
    CHECK(bcm_drv_join_status(&g_d) == -1 && g_d.join_err == BCM_JOIN_NO_NET); done();

    fresh("kein Zufall"); g_rng_fail = 1; CHECK(bcm_drv_join(&g_d, SSID, PSK) == 0);
    for (t = 0; t < 15000u && bcm_drv_join_status(&g_d) == 1; t++) run(1);
    CHECK(bcm_drv_join_status(&g_d) == -1 && g_d.wpa.err == WPA2_E_RNG && g_a.ap.m2 == 0u && g_a.ap.bad == 0u); run(20); CHECK(!g_s.assoc); done();
    g_case = "Pflichtangaben"; CHECK(init(0, 1) == 0 && bcm_drv_join(&g_d, SSID, PSK) == -1); CHECK(init(1, 0) == 0 && bcm_drv_join(&g_d, SSID, PSK) == -1);

    for (t = 0; t < 4u; t++) {
        static const char *const nm[] = { "wsec_key", "wpaie", "bsscfg:sup_wpa", NULL };
        fresh("Chip lehnt ab"); g_s.bad_name = nm[t]; if (t == 3u) g_s.bad_cmd = 23u;
        g_s.bad_status = 0xFFFFFFE9u; CHECK(bcm_drv_join(&g_d, SSID, PSK) == 0); run(5000);
        CHECK(bcm_drv_join_status(&g_d) == -1 && g_d.join_err == BCM_JOIN_CHIP && !bcm_drv_is_up(&g_d) && !secrets() && !g_s.assoc); done();
    }
}

static void t_before_keys(void)                                 /* vor den Schluesseln geht nur EAPOL */
{
    uint8_t e[60] = { 2, 0, 0, 0, 0, 1, 2, 9, 9, 9, 9, 9, 8, 0 };
    uint32_t t, seen = 0;
    fresh("Datenrahmen vor den Schluesseln"); g_s.leak = 1; g_a.lose_m1 = 1; g_a.lose_m3 = 1;
    CHECK(bcm_drv_join(&g_d, SSID, PSK) == 0);
    for (t = 0; t < 9000u && !bcm_drv_is_up(&g_d); t++) {
        if (g_s.assoc && t % 50u == 0u) { (void)chip_sim_eth(&g_s, e, sizeof e, 0u); seen++; }
        CHECK(tx() != 0);
        run(1);
    }
    CHECK(bcm_drv_is_up(&g_d) && seen > 20u && g_eth_n == 0u && g_s.data_frames == 0u);
    run(5); (void)chip_sim_eth(&g_s, e, sizeof e, 0u); run(200); CHECK(g_eth_n == 1u); done();
}

static void t_rekey(void)
{
    uint8_t e[60] = { 2, 0, 0, 0, 0, 1, 2, 9, 9, 9, 9, 9, 8, 0 };
    uint32_t i;
    fresh("Gruppenschluessel erneuern"); CHECK(join(9000)); g_a.group_ms = 3000;
    for (i = 0; i < 60000u; i++) { run(1); if (i % 100u == 0u) { (void)tx(); (void)chip_sim_eth(&g_s, e, sizeof e, 0u); } CHECK(bcm_drv_is_up(&g_d)); }
    CHECK(g_a.groups >= 19u && g_a.gtk_sets == g_a.groups + 1u && g_a.ap.g2 == g_a.groups && g_a.ptk_sets == 1u && g_eth_n > 590u && g_d.link_lost == 0u);
    done();
    fresh("neuer Handschlag im Betrieb"); CHECK(join(9000)); g_a.again_ms = 4000; g_a.group_ms = 2500;
    run(60000); CHECK(bcm_drv_is_up(&g_d) && g_a.ptk_sets >= 14u && g_a.ap.m4 == g_a.ptk_sets && g_d.link_lost == 0u && !find(&g_d, sizeof g_d, g_a.ap.ptk + 32, 16)); done();
    fresh("Chip lehnt den neuen Gruppenschluessel ab"); CHECK(join(9000)); g_a.group_ms = 1000; g_s.bad_name = "wsec_key"; g_s.bad_status = 0xFFFFFFFFu;
    run(3000); CHECK(!bcm_drv_is_up(&g_d) && bcm_drv_join_status(&g_d) == -1 && !g_s.assoc && !secrets()); g_s.bad_name = NULL; g_a.group_ms = 0; CHECK(join(3000)); done();
    fresh("Router meldet ab"); CHECK(join(9000)); chip_sim_lose(&g_s, 6u, 2u); run(20);
    CHECK(!bcm_drv_is_up(&g_d) && g_d.join_err == BCM_JOIN_LOST && g_d.link_lost == 1u && !secrets()); CHECK(join(3000)); done();
}

static void t_chaos(void)                                       /* zufaellige Stoerungen: nie ein Verstoss, am Ende geht es wieder */
{
    uint32_t r, i, ok = 0;
    uint8_t  j[200];
    fresh("Zufallsstoerungen");
    for (r = 0; r < 400u; r++) {
        if (!bcm_drv_is_up(&g_d) && bcm_drv_join_status(&g_d) != 1) {
            if (g_d.state == BCM_ST_LOCKED) bcm_drv_lock_reset(&g_d);
            g_s.hang = 0; (void)bcm_drv_join(&g_d, SSID, PSK);
        }
        switch (rnd() % 14u) {
        case 0: g_a.lose_m1 = rnd() % 3u; break;
        case 1: g_a.lose_m2 = rnd() % 3u; break;
        case 2: g_a.lose_m3 = rnd() % 3u; break;
        case 3: g_a.lose_m4 = rnd() % 3u; break;
        case 4: g_a.early_m1 = (int)(rnd() % 2u); break;
        case 5: g_a.group_ms = rnd() % 3u * 700u; break;
        case 6: g_a.again_ms = rnd() % 3u * 900u; break;
        case 7: if (g_s.assoc) chip_sim_lose(&g_s, 5u + rnd() % 2u, 1u + rnd() % 8u); break;
        case 8: bcm_drv_leave(&g_d); break;
        case 9: (void)bcm_drv_join(&g_d, SSID, PSK); break;
        case 10: if (rnd() % 8u == 0u) g_s.hang = 1; break;
        case 11: g_s.slow_at = g_s.requests + 1u + rnd() % 4u; g_s.slow_ms = rnd() % 900u; break;
        case 12: for (i = 0; i < sizeof j; i++) { j[i] = (uint8_t)rnd(); } memcpy(j, g_s.mac, 6); memcpy(j + 6, g_s.bssid, 6); j[12] = 0x88; j[13] = 0x8E; j[15] = 3; j[18] = 2;
                 (void)chip_sim_eth(&g_s, j, 14u + rnd() % 180u, 0u); break;
        default: g_s.rx_stall = rnd() % 2u; break;
        }
        run(rnd() % 1500u); (void)tx(); ok += (uint32_t)bcm_drv_is_up(&g_d);
    }
    g_s.hang = 0; g_a.lose_m1 = g_a.lose_m2 = g_a.lose_m3 = g_a.lose_m4 = 0; g_a.group_ms = g_a.again_ms = 0;
    bcm_drv_lock_reset(&g_d); (void)bcm_drv_join(&g_d, SSID, PSK); run(20000); if (!bcm_drv_is_up(&g_d)) { bcm_drv_lock_reset(&g_d); (void)bcm_drv_join(&g_d, SSID, PSK); run(20000); }
    CHECK(bcm_drv_is_up(&g_d) && ok > 100u && memcmp(g_a.tk, g_a.ap.ptk + 32, 16) == 0 && memcmp(g_a.gtk, g_a.ap.gtk, 16) == 0);      /* am Ende gelten die neuesten */
    printf("Zufallsstoerungen: %u von 400 Mal verbunden, %u Anmeldungen, %u Verstoesse\n", (unsigned)ok, (unsigned)g_a.assocs, (unsigned)g_s.violations);
    done();
}

int main(void)
{
    uint32_t i;
    for (i = 0; i < FW_LEN; i++) g_fw[i] = (uint8_t)rnd();
    for (i = 0; i < NV_LEN; i++) g_nv[i] = (uint8_t)(rnd() | 1u);
    t_good(); t_loss(); t_wrong(); t_before_keys(); t_rekey(); t_chaos();
    CHECK(g_max_ops <= BCM_STEP_BUS_MAX);
    printf("test_bcm_wpa2: %d Pruefungen, %d Fehler, Treiber %u Byte RAM\n", g_pass + g_fail, g_fail, (unsigned)sizeof g_d);
    return g_fail != 0;
}
