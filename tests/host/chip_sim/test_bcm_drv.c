/*
 * test_bcm_drv.c - Stufe 2: Treiberablauf bcm_drv.c gegen den simulierten Chip chip_sim.c.
 * Kein Board, kein SDIO, kein Funk. Firmware und NVRAM sind Zufallsbytes, Zugangsdaten synthetisch.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bcm_drv.h"
#include "chip_sim.h"
#include "port_adapter.h"
#include "wifi_step.h"

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(name, cond) do { \
    if (cond) { g_pass++; } \
    else { if (g_fail++ < 30) printf("FAIL %s: %s (Zeile %d)\n", name, #cond, __LINE__); } \
} while (0)

#define FW_LEN 213732u          /* Groesse der echten Chip-Firmware, Inhalt ist Zufall */
#define NV_LEN 741u
#define SSID   "TESTNETZ"
#define PSK    "testpass123"

static uint8_t    g_fw[FW_LEN];
static uint8_t    g_nv[NV_LEN];
static chip_sim_t g_s;
static bcm_drv_t  g_d;
static uint32_t   g_now;
static uint32_t   g_max_ops;
static uint32_t   g_rnd = 0x43362u;
static uint32_t   g_eth_n;
static uint32_t   g_eth_bad;

static uint32_t rnd(void)
{
    g_rnd ^= g_rnd << 13;
    g_rnd ^= g_rnd >> 17;
    g_rnd ^= g_rnd << 5;
    return g_rnd * 0x9E3779B1u >> 8;
}

static void on_eth(void *ctx, const uint8_t *eth, uint16_t len)
{
    uint16_t i;

    (void)ctx;
    g_eth_n++;
    for (i = 1; i < len; i++) {
        if (eth[i] != (uint8_t)(eth[0] + i)) {
            g_eth_bad++;
            break;
        }
    }
}

static void swallow(void *ctx, const uint8_t *eth, uint32_t len) { (void)ctx; (void)eth; (void)len; }

static bcm_bus_t make_bus(void)
{
    bcm_bus_t b;

    b.ctx = &g_s;
    b.power = chip_sim_power;
    b.enumerate = chip_sim_enumerate;
    b.write = chip_sim_write;
    b.read = chip_sim_read;
    b.irq = chip_sim_irq;
    return b;
}

static uint8_t g_net;           /* 1: Treiber im Netzbetrieb */

static bcm_config_t make_cfg(void)
{
    bcm_config_t c;

    memset(&c, 0, sizeof c);
    c.fw = g_fw;
    c.fw_len = FW_LEN;
    c.nvram = g_nv;
    c.nvram_len = NV_LEN;
    c.on_eth = on_eth;
    memcpy(c.country, "DE", 3u);
    c.tx_dbm = 10;
    c.net = g_net;
    return c;
}

static uint32_t g_answer_ms;    /* Antwortzeit des Chips, 0 = sofort wie gemessen */
static int g_cores_running;     /* 1: Kerne laufen nach dem Einschalten, Gegenfall zum echten Chip */

/* wie nach einem Neustart des Mikrocontrollers: Speicher genullt */
static int new_driver(const bcm_bus_t *b, const bcm_config_t *c)
{
    memset(&g_d, 0, sizeof g_d);
    return bcm_drv_init(&g_d, b, c);
}

static void fresh(void)
{
    bcm_bus_t    b = make_bus();
    bcm_config_t c = make_cfg();

    chip_sim_init(&g_s);
    g_s.fw = g_fw;
    g_s.fw_len = FW_LEN;
    g_s.nvram = g_nv;
    g_s.nvram_len = NV_LEN;
    g_s.ap_ssid = SSID;
    g_s.ap_psk = PSK;
    g_s.cores_running = g_cores_running;
    g_s.answer_ms = g_answer_ms;
    g_now = 1000u;
    chip_sim_time(&g_s, g_now);
    (void)new_driver(&b, &c);
}

static void one_step(void)
{
    uint32_t before = g_s.ops;

    bcm_drv_step(&g_d, g_now);
    if (g_s.ops - before > g_max_ops) {
        g_max_ops = g_s.ops - before;
    }
}

/* Millisekunden laufen lassen, vier Treiberschritte je ms */
static void run(uint32_t ms)
{
    uint32_t i;

    while (ms-- != 0u) {
        g_now++;
        chip_sim_time(&g_s, g_now);
        for (i = 0; i < 4u; i++) {
            one_step();
        }
    }
}

static uint32_t run_until(bcm_state_t st, uint32_t max_ms)
{
    uint32_t t = 0;

    while (g_d.state != st && t < max_ms) {
        run(1);
        t++;
    }
    return t;
}

static void clear_faults(void)
{
    g_s.no_card = g_s.card_silent = g_s.no_fn1 = g_s.no_alp = g_s.wrong_chip = g_s.arm_dead = 0;
    g_s.no_fn2 = g_s.no_ht = g_s.corrupt_ram_write = g_s.irq_dead = g_s.no_credit = g_s.hang = 0;
    g_s.stall = g_s.abort_refused = 0;
    g_s.rx_stall = g_s.flush_polls = g_s.flush_left = 0u;
    g_s.bus_fail_n = g_s.drop_n = g_s.slow_at = g_s.bad_cmd = 0;
    g_s.bad_name = NULL;
    g_s.ap_silent = g_s.dup_answers = 0;
    g_s.ap_status = g_s.lose_after = 0u;
    g_s.country_busy = 0u;
    g_s.country_other = NULL;
    g_s.tx_other = 0u;
    g_s.tx_zero = g_s.tx_reset_at_up = 0;
    g_s.ap_ssid = SSID;
    g_s.ap_psk = PSK;
}

static int connect_now(uint32_t ms)
{
    return bcm_drv_join(&g_d, SSID, PSK) == 0 && run_until(BCM_ST_UP, ms) < ms &&
           bcm_drv_join_status(&g_d) == 0 && bcm_drv_is_up(&g_d);
}

static int has_secret(const void *p, size_t n)
{
    const char *c = p;
    size_t      i;

    for (i = 0; i + sizeof PSK - 1u <= n; i++) {
        if (memcmp(c + i, PSK, sizeof PSK - 1u) == 0) {
            return 1;
        }
    }
    return 0;
}

static void violations(const char *name)
{
    if (g_s.violations != 0u) {
        printf("  %s: %lu Verstoesse, erster: %s\n", name, (unsigned long)g_s.violations, g_s.what);
    }
    CHECK(name, g_s.violations == 0u && g_s.radio_no_country == 0u && g_s.radio_no_limit == 0u);
}

/* --- Start --- */

static void s01_boot(void)
{
    static const uint32_t cmds[] = { 263, 86, 110, 20, 263, 263, 262, 263, 263, 262, 263, 262, 2, 262 };
    uint32_t t, i;

    fresh();
    t = run_until(BCM_ST_READY, 5000);
    printf("  Start bis bereit, Kerne %s: %lu ms simuliert, %lu Buszugriffe\n",
           g_cores_running ? "laufend" : "im Reset", (unsigned long)t, (unsigned long)g_s.ops);
    CHECK("S01", g_d.state == BCM_ST_READY && g_d.err == BCM_ERR_NONE);
    CHECK("S01", g_s.boots == 1u && g_s.mail_acks <= 1u);
    CHECK("S01", memcmp(g_s.ram, g_fw, FW_LEN) == 0);
    CHECK("S01", strcmp(g_d.version, "wl0: Aug 12 2020 08:18:58 version 5.90.230.38 FWID 01-0\n") == 0);
    CHECK("S01", g_s.trace_n == 14u);
    for (i = 0; i < 14u; i++) {
        CHECK("S01", g_s.trace[i].cmd == cmds[i]);
    }
    CHECK("S01", g_s.hostmask == 0xF0u && g_s.funcmask == 2u);
    CHECK("S01", bcm_drv_join_status(&g_d) == -1 && !bcm_drv_is_up(&g_d));
    run(5);                                             /* die Startmeldung wird genau einmal quittiert */
    CHECK("S01", g_s.mail_acks == 1u && (g_s.intstatus & 0xC0u) == 0u);
    violations("S01");
}

static void s02_options(void)
{
    bcm_bus_t    b = make_bus();
    bcm_config_t c = make_cfg();

    fresh();
    c.verify = 1u;
    c.oob_irq = 1u;
    memcpy(c.country, "SI", 3u);
    CHECK("S02", new_driver(&b, &c) == 0);
    (void)run_until(BCM_ST_READY, 5000);
    CHECK("S02", g_d.state == BCM_ST_READY && g_s.f0[0xF2] == 7u);
    CHECK("S02", g_s.trace_n == 14u && strcmp(g_s.trace[8].name, "country") == 0 && memcmp(g_s.trace[8].data, "SI\0", 4u) == 0);
    violations("S02");
}

static void s03_boot_faults(void)
{
    struct { const char *n; int *flag; bcm_err_t err; } t[8];
    uint32_t i;

    t[0].n = "keine Karte";        t[0].flag = &g_s.no_card;     t[0].err = BCM_ERR_ENUM;
    t[1].n = "Karte schweigt";     t[1].flag = &g_s.card_silent; t[1].err = BCM_ERR_ENUM;
    t[2].n = "Funktion 1 fehlt";   t[2].flag = &g_s.no_fn1;      t[2].err = BCM_ERR_FN1;
    t[3].n = "kein Grundtakt";     t[3].flag = &g_s.no_alp;      t[3].err = BCM_ERR_ALP;
    t[4].n = "falscher Chip";      t[4].flag = &g_s.wrong_chip;  t[4].err = BCM_ERR_CHIP;
    t[5].n = "Kern startet nicht"; t[5].flag = &g_s.arm_dead;    t[5].err = BCM_ERR_CORE;
    t[6].n = "Funktion 2 fehlt";   t[6].flag = &g_s.no_fn2;      t[6].err = BCM_ERR_FN2;
    t[7].n = "kein schneller Takt"; t[7].flag = &g_s.no_ht;      t[7].err = BCM_ERR_HT;
    for (i = 0; i < 8u; i++) {
        fresh();
        *t[i].flag = 1;
        CHECK("S03", bcm_drv_join(&g_d, SSID, PSK) == 0 && bcm_drv_join_status(&g_d) == 1);
        (void)run_until(BCM_ST_FAILED, 10000);
        CHECK(t[i].n, g_d.state == BCM_ST_FAILED && g_d.err == t[i].err);
        CHECK(t[i].n, bcm_drv_join_status(&g_d) == -1 && !g_s.powered && !has_secret(&g_d, sizeof g_d));
        run(500);
        CHECK(t[i].n, g_d.state == BCM_ST_FAILED);      /* kein selbsttaetiger Neustart */
        clear_faults();
        CHECK(t[i].n, connect_now(8000));               /* naechster Join startet neu */
        violations(t[i].n);
    }
}

static void s04_images(void)
{
    bcm_bus_t    b = make_bus();
    bcm_config_t c;
    int          i;

    for (i = 0; i < 6; i++) {
        fresh();
        c = make_cfg();
        if (i == 0) c.fw = NULL;
        if (i == 1) c.fw_len = 0u;
        if (i == 2) c.nvram = NULL;
        if (i == 3) c.nvram_len = BCM_NVRAM_MAX + 1u;
        if (i == 4) c.fw_len = BCM_RAM_SIZE - 4u - 768u + 1u;
        if (i == 5) c.fw_len = 0xFFFFFFFFu;
        CHECK("S04", new_driver(&b, &c) == 0);
        run(5);
        CHECK("S04", g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_IMAGE && g_s.ops == 0u);
    }
    /* Ein gekipptes Bit: mit Ruecklesen sofort erkannt, ohne erst beim Warten auf Funktion 2 */
    fresh();
    c = make_cfg();
    c.verify = 1u;
    CHECK("S04", new_driver(&b, &c) == 0);
    g_s.corrupt_ram_write = 50;
    (void)run_until(BCM_ST_FAILED, 10000);
    CHECK("S04", g_d.err == BCM_ERR_VERIFY && g_s.boots == 0u);
    fresh();
    g_s.corrupt_ram_write = 50;
    (void)run_until(BCM_ST_FAILED, 10000);
    CHECK("S04", g_d.err == BCM_ERR_FN2 && g_s.boots == 0u);
    violations("S04");
    b.read = NULL;
    CHECK("S04", bcm_drv_init(&g_d, &b, &c) == -1 && bcm_drv_init(NULL, &b, &c) == -1);
}

/* Jeder einzelne Buszugriff des Starts schlaegt einmal fehl */
static void s05_boot_bus_sweep(void)
{
    uint32_t total, k, ok = 0, up = 0;

    fresh();
    while (g_d.state == BCM_ST_BOOT) {                  /* genau bis zum letzten Zugriff des Starts */
        g_now++;
        chip_sim_time(&g_s, g_now);
        for (k = 0; k < 4u && g_d.state == BCM_ST_BOOT; k++) {
            one_step();
        }
    }
    total = g_s.ops;
    for (k = 1; k <= total; k++) {
        fresh();
        g_s.bus_fail_at = k;
        g_s.bus_fail_n = 1u;
        (void)run_until(BCM_ST_FAILED, 1500);
        ok += (uint32_t)(g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_BUS && g_s.violations == 0u);
        if (k % 16u == 0u) {
            up += (uint32_t)connect_now(8000);
        }
    }
    printf("  Busfehler beim Start, Kerne %s: %lu Stellen, %lu sauber erkannt\n",
           g_cores_running ? "laufend" : "im Reset", (unsigned long)total, (unsigned long)ok);
    CHECK("S05", total > 100u && ok == total && up == total / 16u);
}

/* --- Join --- */

static void s06_join(void)
{
    static const uint32_t cmds[] = { 263, 165, 134, 22, 52, 268, 26 };
    uint32_t i;
    int      order;

    for (order = 0; order < 2; order++) {
        fresh();
        g_s.psk_first = order;
        (void)run_until(BCM_ST_READY, 5000);
        g_s.trace_n = 0u;
        CHECK("S06", connect_now(3000));
        CHECK("S06", g_s.trace_n == 7u);
        for (i = 0; i < 7u; i++) {
            CHECK("S06", g_s.trace[i].cmd == cmds[i]);
        }
        CHECK("S06", !has_secret(&g_d, sizeof g_d));    /* Kennwort nach dem Join nirgends mehr im Treiber */
        run(5000);
        CHECK("S06", bcm_drv_is_up(&g_d));
        violations("S06");
    }
    /* Erst beide Ereignisse zusammen gelten als verbunden, ein Link-Abbruch dazwischen zaehlt neu */
    for (order = 0; order < 2; order++) {
        uint32_t first = order ? 46u : 0u;
        uint32_t second = order ? 0u : 46u;

        fresh();
        g_s.ap_silent = 1;
        (void)bcm_drv_join(&g_d, SSID, PSK);
        run(1000);
        chip_sim_event(&g_s, first, 0u, 0u, 0u);
        run(20);
        CHECK("S06", g_d.state == BCM_ST_JOINING && bcm_drv_join_status(&g_d) == 1);
        chip_sim_event(&g_s, 16u, 0u, 0u, 0u);
        chip_sim_event(&g_s, second, 0u, 0u, 0u);
        run(20);
        CHECK("S06", g_d.state == BCM_ST_JOINING);
        chip_sim_event(&g_s, first, 0u, 0u, 0u);
        run(20);
        CHECK("S06", bcm_drv_is_up(&g_d) && bcm_drv_join_status(&g_d) == 0);
        violations("S06");
    }
    /* Join schon vor Ende des Starts */
    fresh();
    run(20);
    CHECK("S06", g_d.state == BCM_ST_BOOT && connect_now(5000));
    violations("S06");
}

static void s07_rejected(void)
{
    int i;

    for (i = 0; i < 2; i++) {
        fresh();
        if (i == 0) g_s.ap_psk = "anderespass"; else g_s.ap_ssid = "ANDERESNETZ";
        CHECK("S07", bcm_drv_join(&g_d, SSID, PSK) == 0);
        run(5000);
        CHECK("S07", g_d.state == BCM_ST_READY && bcm_drv_join_status(&g_d) == -1 && !has_secret(&g_d, sizeof g_d));
        clear_faults();
        CHECK("S07", connect_now(3000));
        violations("S07");
    }
    CHECK("S07", bcm_drv_join(&g_d, "", PSK) == -1 && bcm_drv_join(&g_d, SSID, "kurz") == -1 &&
                 bcm_drv_join(&g_d, NULL, PSK) == -1);
    CHECK("S07", bcm_drv_is_up(&g_d));                  /* ungueltiger Aufruf aendert nichts */
}

static void s08_silent_ap(void)
{
    fresh();
    g_s.ap_silent = 1;
    CHECK("S08", bcm_drv_join(&g_d, SSID, PSK) == 0);
    run(20000);
    CHECK("S08", bcm_drv_join_status(&g_d) == 1 && g_d.state == BCM_ST_JOINING);
    bcm_drv_leave(&g_d);
    CHECK("S08", bcm_drv_join_status(&g_d) == -1);
    g_s.trace_n = 0u;
    run(100);
    CHECK("S08", g_s.trace_n == 1u && g_s.trace[0].cmd == 52u && g_d.state == BCM_ST_READY);
    clear_faults();
    CHECK("S08", connect_now(3000));
    violations("S08");
}

/* Trennen und neuer Join an jeder Stelle des laufenden Joins */
static void s09_interrupted_join(void)
{
    uint32_t t, bad = 0;

    for (t = 0; t < 320u; t++) {
        fresh();
        (void)run_until(BCM_ST_READY, 5000);
        (void)bcm_drv_join(&g_d, SSID, "erstespasswort");
        run(t / 2u);
        one_step();
        if ((t & 1u) != 0u) {
            bcm_drv_leave(&g_d);
            run(t % 7u);
        }
        bad += (uint32_t)!(connect_now(4000) && g_s.violations == 0u && g_d.resends == 0u);
    }
    CHECK("S09", bad == 0u);
}

/* --- Anfragen --- */

static void s10_lost_answers(void)
{
    uint32_t k;

    for (k = 1; k <= 21u; k++) {                        /* jede der 14 + 7 Anfragen */
        fresh();
        g_s.drop_at = k;
        g_s.drop_n = 1u;
        CHECK("S10", connect_now(8000) && g_d.resends == 1u);
        fresh();
        g_s.drop_at = k;
        g_s.drop_n = 2u;
        (void)bcm_drv_join(&g_d, SSID, PSK);
        (void)run_until(BCM_ST_FAILED, 10000);
        CHECK("S10", g_d.err == BCM_ERR_CTRL_TIMEOUT && bcm_drv_join_status(&g_d) == -1);
        CHECK("S10", !has_secret(&g_d, sizeof g_d));
        fresh();
        g_s.slow_at = k;                                /* Antwort kommt erst nach der Wiederholung */
        g_s.slow_ms = 1500u;
        CHECK("S10", connect_now(9000) && g_d.resends == 1u && g_d.rx_bad == 1u);
        violations("S10");
    }
    fresh();
    g_s.dup_answers = 1;
    CHECK("S10", connect_now(8000) && g_d.rx_bad == g_s.requests && g_d.resends == 0u);
    violations("S10");
}

static void s11_bad_status(void)
{
    static const char *const names[] = { "bus:txglom", "roam_off", "bsscfg:sup_wpa2_eapver", "ver", "event_msgs", "country", "qtxpower" };
    static const uint32_t    cfg[] = { 86, 110, 20, 2 };
    static const uint32_t    joi[] = { 165, 134, 22, 268, 26 };
    uint32_t i;

    for (i = 0; i < 11u; i++) {
        fresh();
        if (i < 7u) g_s.bad_name = names[i]; else g_s.bad_cmd = cfg[i - 7u];
        g_s.bad_status = 0xFFFFFFE9u;
        (void)run_until(BCM_ST_FAILED, 5000);
        CHECK("S11", g_d.err == BCM_ERR_CTRL_STATUS);
    }
    for (i = 0; i < 6u; i++) {
        fresh();
        if (i == 5u) g_s.bad_name = "bsscfg:sup_wpa"; else g_s.bad_cmd = joi[i];
        g_s.bad_status = 0xFFFFFFE9u;
        (void)bcm_drv_join(&g_d, SSID, PSK);
        run(4000);
        CHECK("S11", g_d.state == BCM_ST_READY && bcm_drv_join_status(&g_d) == -1);
        clear_faults();
        CHECK("S11", connect_now(3000));
    }
    fresh();
    g_s.disassoc_error = 1;
    CHECK("S11", connect_now(5000));                    /* Trennen ohne Verbindung ist kein Fehler */
    violations("S11");
}

/* --- Betrieb --- */

static void s12_link_loss(void)
{
    static const struct { uint32_t type, reason; uint16_t flags; int down; } e[] = {
        { 5, 0, 0, 1 }, { 6, 7, 0, 1 }, { 11, 0, 0, 1 }, { 12, 8, 0, 1 }, { 16, 1, 0, 1 },
        { 16, 0, 0, 1 }, { 46, 527, 0, 1 }, { 16, 0, 1, 0 }, { 46, 0, 0, 0 }, { 46, 512, 0, 0 }, { 0, 0, 0, 0 }
    };
    uint32_t i;

    for (i = 0; i < sizeof e / sizeof e[0]; i++) {
        fresh();
        CHECK("S12", connect_now(5000));
        chip_sim_event(&g_s, e[i].type, 0u, e[i].reason, e[i].flags);
        run(20);
        CHECK("S12", bcm_drv_is_up(&g_d) == !e[i].down && g_d.link_lost == (uint32_t)e[i].down);
        if (e[i].down) {
            CHECK("S12", connect_now(3000));
        }
        violations("S12");
    }
    /* Der Chip faellt aus: der naechste Auftrag merkt es, der uebernaechste startet neu */
    fresh();
    CHECK("S12", connect_now(5000));
    g_s.hang = 1;
    run(1000);
    CHECK("S12", bcm_drv_is_up(&g_d));                  /* Grenze: ohne Anfrage nicht erkennbar */
    bcm_drv_leave(&g_d);
    (void)run_until(BCM_ST_FAILED, 5000);
    CHECK("S12", g_d.err == BCM_ERR_CTRL_TIMEOUT);
    g_s.hang = 0;
    CHECK("S12", connect_now(8000) && g_s.boots == 2u);
    violations("S12");
}

static void s13_no_irq(void)
{
    fresh();
    g_s.irq_dead = 1;
    CHECK("S13", connect_now(8000) && g_d.resends == 0u);
    violations("S13");
}

static void s14_bad_frames(void)
{
    uint8_t  f[64];
    uint32_t i;

    fresh();
    CHECK("S14", connect_now(5000));
    memset(f, 0x5A, sizeof f);
    for (i = 0; i < BCM_RX_ERR_MAX - 1u; i++) {
        chip_sim_raw(&g_s, f, sizeof f);
    }
    run(20);
    CHECK("S14", bcm_drv_is_up(&g_d) && g_d.rx_bad == BCM_RX_ERR_MAX - 1u);
    for (i = 0; i < BCM_RX_ERR_MAX; i++) {
        chip_sim_raw(&g_s, f, sizeof f);
    }
    run(20);
    CHECK("S14", g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_RX && !bcm_drv_is_up(&g_d));
    CHECK("S14", connect_now(8000));
    violations("S14");
}

static void s15_credit(void)
{
    uint8_t  eth[1500];
    uint32_t i, n, blocked = 0;

    fresh();
    g_s.no_credit = 1;
    (void)run_until(BCM_ST_FAILED, 10000);
    CHECK("S15", g_d.err == BCM_ERR_CTRL_TIMEOUT && g_s.requests == 0u);
    violations("S15");

    for (n = 1; n <= 4u; n += 3u) {
        fresh();
        g_s.credit_window = (uint8_t)(n + g_net);       /* im Netzbetrieb bleibt einer fuer Steuerbefehle frei */
        CHECK("S15", bcm_drv_send(&g_d, eth, 100) == BCM_E_ARG);
        CHECK("S15", connect_now(5000));
        g_eth_n = g_eth_bad = 0;
        for (i = 0; i < 600u; i++) {                    /* Sendenummer laeuft mehrfach ueber */
            uint16_t len = (uint16_t)(14u + rnd() % 1487u);
            uint32_t k;
            int      rc;
            eth[0] = (uint8_t)rnd();
            for (k = 1; k < len; k++) {
                eth[k] = (uint8_t)(eth[0] + k);
            }
            while ((rc = bcm_drv_send(&g_d, eth, len)) == BCM_E_CREDIT) {
                blocked++;
                run(1);
            }
            CHECK("S15", rc == 0);
        }
        run(50);
        CHECK("S15", g_s.data_frames == 600u && g_eth_n == 600u && g_eth_bad == 0u && bcm_drv_is_up(&g_d));
        violations("S15");
    }
    CHECK("S15", blocked > 100u);
    CHECK("S15", bcm_drv_send(&g_d, eth, 1515) == BCM_E_SPACE);
}

/* Ein einzelner Busfehler an jeder Stelle zwischen "bereit" und "verbunden" wird ueberstanden */
static void s16_run_bus_sweep(void)
{
    uint32_t a, b, k, up = 0, again = 0, viol = 0;

    fresh();
    (void)run_until(BCM_ST_READY, 5000);
    a = g_s.ops;
    CHECK("S16", connect_now(3000));
    b = g_s.ops;
    for (k = a + 1u; k <= b; k++) {
        fresh();
        (void)run_until(BCM_ST_READY, 5000);
        g_s.bus_fail_at = k;
        g_s.bus_fail_n = 1u;
        if (connect_now(5000)) {
            up++;
        } else {                                        /* z. B. ein verlorenes Ereignis: neuer Versuch */
            bcm_drv_leave(&g_d);
            again += (uint32_t)connect_now(5000);
        }
        viol += g_s.violations;
    }
    printf("  Busfehler beim Join: %lu Stellen, %lu sofort verbunden, %lu im zweiten Versuch\n",
           (unsigned long)(b - a), (unsigned long)up, (unsigned long)again);
    CHECK("S16", up + again == b - a && viol == 0u);

    fresh();
    CHECK("S16", connect_now(5000));
    g_s.bus_fail_at = g_s.ops + 1u;
    g_s.bus_fail_n = 1000u;
    (void)run_until(BCM_ST_FAILED, 2000);
    CHECK("S16", g_d.err == BCM_ERR_BUS);
}

static void s17_time_wrap_and_off(void)
{
    uint32_t k, ok = 0;

    for (k = 0; k < 400u; k++) {                        /* Ueberlauf auf jeder ms von Start und Join */
        fresh();
        g_now = 0xFFFFFFFFu - k;
        chip_sim_time(&g_s, g_now);
        ok += (uint32_t)(connect_now(5000) && g_s.violations == 0u && g_now < 10000u);
    }
    CHECK("S17", ok == 400u);

    fresh();
    g_now = 0xFFFFFFFFu - 200u;                         /* Ueberlauf mitten im Start */
    chip_sim_time(&g_s, g_now);
    CHECK("S17", connect_now(5000) && g_now < 10000u);
    violations("S17");
    bcm_drv_off(&g_d);
    CHECK("S17", g_d.state == BCM_ST_OFF && !g_s.powered && !bcm_drv_is_up(&g_d));
    run(100);
    CHECK("S17", g_d.state == BCM_ST_OFF);
    CHECK("S17", connect_now(5000));
    violations("S17");
    bcm_drv_step(NULL, 0);
    bcm_drv_leave(NULL);
    bcm_drv_off(NULL);
    CHECK("S17", bcm_drv_join_status(NULL) == -1 && bcm_drv_is_up(NULL) == 0 && bcm_drv_join(NULL, SSID, PSK) == -1);
}

/* --- Ganze Kette: wifi_step -> Port-Adapter -> Shim -> Treiber -> simulierter Chip --- */

static uint32_t g_inits;

/* wifi_step ruft init() nach JEDER Wartezeit auf. Dass nur der erste Aufruf den Chip startet,
 * stellt bcm_drv_init() selbst sicher. */
static int  sh_init(void)
{
    bcm_bus_t    b = make_bus();
    bcm_config_t c = make_cfg();

    g_inits++;
    return bcm_drv_init(&g_d, &b, &c) < 0 ? -1 : 0;
}
static int  sh_start(const char *s, const char *p) { return bcm_drv_join(&g_d, s, p); }
static int  sh_poll(void)  { return bcm_drv_join_status(&g_d); }
static int  sh_up(void)    { return bcm_drv_is_up(&g_d); }
static void sh_leave(void) { bcm_drv_leave(&g_d); }

static wifi_t         g_w;
static wifi_port_t    g_wp;
static wifi_adapter_t g_wa;
static wlan_shim_t    g_shim;

static void chain_begin(void)
{
    fresh();
    memset(&g_d, 0, sizeof g_d);
    g_inits = 0;
    memset(&g_shim, 0, sizeof g_shim);
    g_shim.init = sh_init;
    g_shim.join_start = sh_start;
    g_shim.join_poll = sh_poll;
    g_shim.is_up = sh_up;
    g_shim.leave = sh_leave;
    adapter_wifi_port(&g_wp, &g_wa, &g_shim);
    wifi_init(&g_w);
    (void)wifi_set_credentials(&g_w, SSID, PSK);
    wifi_enable(&g_w);
}

static uint32_t chain_until(wifi_state_t st, uint32_t max_ms)
{
    uint32_t t;

    for (t = 0; t < max_ms; t++) {
        if (t % 200u == 0u) {                           /* Takt wie in net_tick: alle 200 ms WLAN */
            if (wifi_step(&g_w, g_now, &g_wp) == st) {
                return t;
            }
        }
        run(1);
    }
    return max_ms;
}

static void s18_chain(void)
{
    uint32_t t;

    chain_begin();
    t = chain_until(WIFI_ST_CONNECTED, 15000);
    printf("  Ganze Kette: nach %lu ms verbunden (Frist des Automaten 15000 ms)\n", (unsigned long)t);
    CHECK("S18", t < 5000u && g_w.errors == 0u);

    chip_sim_event(&g_s, 6u, 0u, 7u, 0u);               /* AP meldet uns ab */
    CHECK("S18", chain_until(WIFI_ST_BACKOFF, 2000) < 2000u);
    CHECK("S18", chain_until(WIFI_ST_CONNECTED, 10000) < 10000u && g_s.boots == 1u);
    violations("S18");

    chain_begin();                                      /* AP schweigt: Frist des Automaten */
    g_s.ap_silent = 1;
    t = chain_until(WIFI_ST_BACKOFF, 20000);
    CHECK("S18", t >= 15000u && t < 16000u);
    g_s.ap_silent = 0;
    CHECK("S18", chain_until(WIFI_ST_CONNECTED, 10000) < 10000u && g_s.boots == 1u);
    violations("S18");

    chain_begin();                                      /* Chip tot, dann wieder da */
    g_s.no_card = 1;                                    /* zwei Fehlstarts, einer unter der Sperre */
    (void)chain_until(WIFI_ST_BACKOFF, 5000);
    CHECK("S18", g_w.errors == 1u && g_d.start_fails == BCM_LOCK_STARTS - 1u && g_d.state == BCM_ST_FAILED);
    g_s.no_card = 0;
    CHECK("S18", chain_until(WIFI_ST_CONNECTED, 30000) < 30000u && g_s.boots == 1u);
    violations("S18");
}

/* Die Sperre haelt ohne Auftrag und ohne Buszugriff, dann wird sie aufgehoben. 1 = wie erwartet */
static int chain_unlock(void)
{
    uint32_t ops = g_s.ops, ups = g_s.power_ups;
    int      ok;

    (void)chain_until(WIFI_ST_CONNECTED, 70000);
    ok = g_d.state == BCM_ST_LOCKED && g_s.ops == ops && g_s.power_ups == ups;
    bcm_drv_lock_reset(&g_d);
    return ok;
}

/* Zufaellige Stoerungen. Danach muss die Kette ohne Eingriff wieder verbinden. */
static void s19_random(void)
{
    uint32_t seed, viol = 0, stuck = 0, first = 0, locked = 0, late = 0;

    for (seed = 1; seed <= 300u; seed++) {
        uint8_t  junk[32];
        uint32_t i;

        g_rnd = seed * 7919u;
        chain_begin();
        for (i = 0; i < 12u; i++) {
            switch (rnd() % 16u) {
            case 0:  g_s.bus_fail_at = g_s.ops + rnd() % 200u; g_s.bus_fail_n = 1u + rnd() % 5u; break;
            case 1:  g_s.drop_at = g_s.requests + 1u + rnd() % 8u; g_s.drop_n = 1u + rnd() % 3u; break;
            case 2:  g_s.hang = 1; break;
            case 3:  g_s.ap_silent = 1; break;
            case 4:  chip_sim_event(&g_s, rnd() % 129u, rnd() % 4u, rnd() % 3u, (uint16_t)(rnd() % 2u)); break;
            case 5:  g_s.slow_at = g_s.requests + 1u; g_s.slow_ms = rnd() % 2500u; break;
            case 6:  g_s.irq_dead = 1; break;
            case 7:  g_s.ap_psk = "anderespass"; break;
            case 8:
                memset(junk, (int)(rnd() & 0xFFu), sizeof junk);
                junk[0] |= 1u;
                chip_sim_raw(&g_s, junk, sizeof junk);
                break;
            case 9:  g_s.corrupt_ram_write = (int)(rnd() % 100u); break;
            case 10: g_s.no_fn2 = 1; break;
            case 11: g_s.dup_answers = 1; break;
            default: clear_faults(); break;
            }
            (void)chain_until(WIFI_ST_NO_PORT, 200u + rnd() % 4000u);
        }
        clear_faults();
        if (g_s.violations != 0u && viol++ == 0u) {
            first = seed;
            printf("  S19 Startwert %lu: %s\n", (unsigned long)seed, g_s.what);
        }
        g_s.violations = 0u;
        /* Gesperrt: bleibt ohne Auftrag gesperrt und ohne Buszugriff, danach geht es weiter */
        if (g_d.state == BCM_ST_LOCKED) {
            locked++;
            stuck += (uint32_t)!chain_unlock();
        }
        /* Ein haengender Chip faellt erst bei einer Anfrage auf. Deshalb hier Verbindung abmelden. */
        if (bcm_drv_is_up(&g_d)) {
            chip_sim_event(&g_s, 6u, 0u, 1u, 0u);
            run(200);
            (void)chain_until(WIFI_ST_BACKOFF, 1000);
        }
        i = chain_until(WIFI_ST_CONNECTED, 120000);
        if (i >= 120000u && g_d.state == BCM_ST_LOCKED) {
            late++;                                     /* ein noch gestoert begonnener Start war der letzte erlaubte */
            stuck += (uint32_t)!chain_unlock();
            i = chain_until(WIFI_ST_CONNECTED, 120000);
        }
        if (i >= 120000u || g_s.violations != 0u) {
            if (stuck++ == 0u) {
                printf("  S19 Startwert %lu haengt: Treiber %d, Fehler %d, %s\n", (unsigned long)seed,
                       (int)g_d.state, (int)g_d.err, g_s.what);
            }
        }
    }
    printf("  Zufallsfolgen: 300, davon %lu bis zur Sperre, %lu erst nach dem Beheben\n",
           (unsigned long)(locked + late), (unsigned long)late);
    CHECK("S19", viol == 0u && stuck == 0u && first == 0u && locked > 0u && locked < 300u);
}

/* --- Verhalten des Simulators nach dem Befund am echten Chip (tests/board/sdio_basis, tests/board/fw_upload) --- */

static void at(uint32_t ms) { g_now += ms; chip_sim_time(&g_s, g_now); }

static int wr8(uint8_t fn, uint32_t a, uint8_t v) { return chip_sim_write(&g_s, fn, a, &v, 1u); }
static int rd8(uint8_t fn, uint32_t a)
{
    uint8_t v = 0x5Au;
    return chip_sim_read(&g_s, fn, a, &v, 1u) == 0 ? (int)v : -1;
}
static int reg(int write, uint32_t a, uint32_t *v)
{
    uint8_t b[4] = { (uint8_t)*v, (uint8_t)(*v >> 8), (uint8_t)(*v >> 16), (uint8_t)(*v >> 24) };
    int     rc = wr8(1u, 0x1000Au, (uint8_t)(a >> 8 & 0x80u)) | wr8(1u, 0x1000Bu, (uint8_t)(a >> 16)) |
                 wr8(1u, 0x1000Cu, (uint8_t)(a >> 24));

    if (rc != 0) {
        return rc;
    }
    if (write) {
        return chip_sim_write(&g_s, 1u, (a & 0x7FFFu) | 0x8000u, b, 4u);
    }
    rc = chip_sim_read(&g_s, 1u, (a & 0x7FFFu) | 0x8000u, b, 4u);
    *v = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    return rc;
}
static int reg_is(uint32_t a, uint32_t want) { uint32_t v = ~want; return reg(0, a, &v) == 0 && v == want; }
static int reg_set(uint32_t a, uint32_t v) { return reg(1, a, &v) == 0; }

/* Einschalten bis Grundtakt, ohne Treiber */
static int bring_up(void)
{
    fresh();
    (void)chip_sim_power(&g_s, 1);
    at(16u);                                            /* gemessen: Erkennung 16 ms nach dem Reset */
    if (chip_sim_enumerate(&g_s) != 0 || wr8(0u, 2u, 2u) != 0) {
        return 0;
    }
    at(5u);
    if (rd8(0u, 3u) != 2 || wr8(1u, 0x1000Eu, 0x29u) != 0) {
        return 0;
    }
    at(5u);
    return rd8(1u, 0x1000Eu) == 0x69;
}

static void s20_measured(void)
{
    static const uint8_t cccr[] = { 0x32, 0x02, 0x02, 0x02, 0, 0, 0, 0x40, 0x02, 0x70, 0x10, 0, 0, 0, 0, 0, 0, 0, 1, 1 };
    static const uint16_t idle[] = { 1, 2, 10, 50, 100, 500 };
    uint8_t  b[4];
    uint32_t i, v = 0u;

    /* Kerne nach dem Reset und nach Anhalten (ARM) und Starten (RAM) */
    CHECK("S20", bring_up());
    CHECK("S20", reg_is(0x18103408u, 0u) && reg_is(0x18103800u, 1u) && reg_is(0x18104408u, 0u) && reg_is(0x18104800u, 1u));
    CHECK("S20", reg_is(0x18002020u, 0x00020000u));
    CHECK("S20", reg_set(0x18103408u, 3u) && reg_set(0x18104408u, 3u) && reg_set(0x18104800u, 0u) && reg_set(0x18104408u, 1u));
    CHECK("S20", reg_is(0x18103408u, 3u) && reg_is(0x18103800u, 1u) && reg_is(0x18104408u, 1u) && reg_is(0x18104800u, 0u));

    /* 0x18000508 scheitert beim Lesen, der naechste Zugriff geht wieder */
    CHECK("S20", reg(0, 0x18000508u, &v) != 0 && reg_is(0x18000000u, 0x1591A962u));

    /* Kennung ohne 32-Bit-Kennzeichen und byteweise */
    CHECK("S20", chip_sim_read(&g_s, 1u, 0x0000u, b, 4u) == 0 && b[0] == 0x62u && b[1] == 0xA9u && b[2] == 0x91u && b[3] == 0x15u);
    CHECK("S20", rd8(1u, 0u) == 0x62 && rd8(1u, 1u) == 0xA9 && rd8(1u, 2u) == 0x91 && rd8(1u, 3u) == 0x15);

    /* Funktion 0 */
    for (i = 0; i < sizeof cccr; i++) {
        CHECK("S20", rd8(0u, i) == (int)cccr[i]);
    }
    CHECK("S20", rd8(0u, 0xF0u) == 0 && rd8(0u, 0xF1u) == 1 && rd8(0u, 0xF2u) == 4 && rd8(0u, 0xF3u) == 0);
    CHECK("S20", wr8(0u, 0x110u, 0x55u) == 0 && rd8(0u, 0x110u) == 0x55 && rd8(0u, 0x111u) == 0);
    violations("S20");

    /* Takt: Ohne Anforderung bleibt das Bit stehen und das RAM erreichbar, gemessen bis 500 ms (Schritt A) */
    CHECK("S20", wr8(0u, 0x110u, 64u) == 0 && wr8(0u, 0x111u, 0u) == 0);
    CHECK("S20", wr8(1u, 0x1000Au, 0u) == 0 && wr8(1u, 0x1000Bu, 0u) == 0 && wr8(1u, 0x1000Cu, 0u) == 0);
    for (i = 0; i < sizeof idle / sizeof idle[0]; i++) {
        uint8_t w[64], r[64];

        memset(w, (int)(0xA0u + i), sizeof w);
        CHECK("S20", wr8(1u, 0x1000Eu, 0x29u) == 0);
        at(5u);
        CHECK("S20", rd8(1u, 0x1000Eu) == 0x69 && wr8(1u, 0x1000Eu, 0u) == 0);
        at(idle[i]);
        CHECK("S20", chip_sim_write(&g_s, 1u, 0x100u, w, sizeof w) == 0);       /* erster Zugriff nach der Pause */
        CHECK("S20", chip_sim_read(&g_s, 1u, 0x100u, r, sizeof r) == 0 && memcmp(w, r, sizeof w) == 0);
        CHECK("S20", rd8(1u, 0x1000Eu) == 0x40);
    }
    CHECK("S20", wr8(1u, 0x1000Eu, 0u) == 0 && rd8(1u, 0x1000Eu) == 0x40);      /* nochmals zuruecknehmen aendert nichts */
    violations("S20");

    /* Ein Neustart des Chips loescht den Takt, er kommt erst mit neuer Anforderung */
    (void)chip_sim_power(&g_s, 0);
    (void)chip_sim_power(&g_s, 1);
    at(16u);
    CHECK("S20", chip_sim_enumerate(&g_s) == 0 && wr8(0u, 2u, 2u) == 0);
    at(500u);
    CHECK("S20", rd8(1u, 0x1000Eu) == 0x00);
    violations("S20");

    /* Gegenfall: Der Takt endet kurz nach der Ruecknahme, der innere Bus antwortet dann nicht */
    CHECK("S20", bring_up());
    g_s.bus_needs_alp = 1;
    CHECK("S20", wr8(1u, 0x1000Eu, 0u) == 0);
    at(1u);
    CHECK("S20", rd8(1u, 0x1000Eu) == 0x40 && reg_is(0x18000000u, 0x1591A962u));
    at(1u);
    CHECK("S20", rd8(1u, 0x1000Eu) == 0x00 && !reg_is(0x18000000u, 0x1591A962u));
    CHECK("S20", wr8(1u, 0x1000Eu, 0x29u) == 0 && rd8(1u, 0x1000Eu) == 0x29);
    at(5u);
    CHECK("S20", rd8(1u, 0x1000Eu) == 0x69 && reg_is(0x18000000u, 0x1591A962u));
    violations("S20");
    g_s.bus_needs_alp = 0;

    /* Antwort wie am Chip, aber weiter als Fehler des Treibers gezaehlt */
    CHECK("S20", rd8(0u, 0x1FFFFu) == 0 && g_s.violations == 1u);
    CHECK("S20", rd8(7u, 0u) == -1 && wr8(7u, 0u, 0u) == -1 && g_s.violations == 3u);
    CHECK("S20", reg_is(0x18002020u, 0x00020000u) && chip_sim_read(&g_s, 1u, 0x2020u, b, 4u) == -1 && g_s.violations == 4u);
    CHECK("S20", bring_up() && reg_set(0x18104800u, 1u) && rd8(1u, 0x1000Eu) == 0x69);
    CHECK("S20", wr8(1u, 0x1000Au, 0u) == 0 && wr8(1u, 0x1000Bu, 0u) == 0 && wr8(1u, 0x1000Cu, 0u) == 0);
    CHECK("S20", g_s.violations == 0u && rd8(1u, 0u) == 0xEE && g_s.violations == 1u);  /* RAM-Kern steht noch */

    /* Der Treiber laedt ohne Taktanforderung. Am echten Chip geht das (Schritt A). Im Gegenfall
     * endet der Start sauber mit einem Busfehler. */
    fresh();
    g_s.bus_needs_alp = 1;
    (void)run_until(BCM_ST_FAILED, 5000);
    CHECK("S20", g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_BUS && g_s.boots == 0u && !g_s.powered);
    g_s.bus_needs_alp = 0;
    CHECK("S20", connect_now(8000));
    violations("S20");
}

/* --- Sperre gegen endlose Neustarts --- */

static void locked_stays(const char *n, bcm_lock_t why)
{
    bcm_bus_t    b = make_bus();
    bcm_config_t c = make_cfg();
    uint32_t     ops = g_s.ops, ups = g_s.power_ups, starts = g_d.starts;
    uint8_t      eth[60] = { 0 };
    uint32_t     i;

    CHECK(n, g_d.state == BCM_ST_LOCKED && g_d.lock == why && g_d.err != BCM_ERR_NONE && !g_s.powered);
    clear_faults();                                     /* Chip waere wieder in Ordnung */
    for (i = 0; i < 20u; i++) {
        CHECK(n, bcm_drv_join(&g_d, SSID, PSK) == -1 && bcm_drv_join_status(&g_d) == -1);
        run(1000);
    }
    bcm_drv_leave(&g_d);
    bcm_drv_off(&g_d);
    CHECK(n, bcm_drv_init(&g_d, &b, &c) == 1);          /* zweites init() hebt nichts auf */
    run(1000);
    CHECK(n, bcm_drv_send(&g_d, eth, sizeof eth) == BCM_E_ARG && !bcm_drv_is_up(&g_d));
    CHECK(n, g_d.state == BCM_ST_LOCKED && g_d.lock == why && !has_secret(&g_d, sizeof g_d));
    CHECK(n, g_s.ops == ops && g_s.power_ups == ups && g_d.starts == starts);
}

static void unlock_works(const char *n)
{
    uint32_t ups = g_s.power_ups;

    bcm_drv_lock_reset(&g_d);
    CHECK(n, g_d.state == BCM_ST_OFF && g_d.lock == BCM_LOCK_NONE && g_d.err == BCM_ERR_NONE);
    CHECK(n, g_d.start_fails == 0u && g_d.fails == 0u);
    run(1000);
    CHECK(n, g_s.power_ups == ups);                     /* Aufheben allein startet nichts */
    CHECK(n, connect_now(8000) && g_s.power_ups == ups + 1u);
    violations(n);
}

/* Ausfall im Betrieb: Bus fuer laengere Zeit gestoert */
static void run_failure(void)
{
    g_s.bus_fail_at = g_s.ops + 1u;
    g_s.bus_fail_n = 1000u;
    while (!(g_d.state >= BCM_ST_FAILED)) {
        run(1);
    }
    g_s.bus_fail_n = 0u;
}

static void start_failure(void)
{
    g_s.no_card = 1;
    if (g_d.state == BCM_ST_FAILED) {
        (void)bcm_drv_join(&g_d, SSID, PSK);
    }
    while (!(g_d.state >= BCM_ST_FAILED)) {
        run(1);
    }
    g_s.no_card = 0;
}

static void s21_start_lock(void)
{
    struct { const char *n; int *flag; bcm_err_t err; uint32_t uploads; } t[3];
    uint32_t i, k;

    t[0].n = "S21 keine Karte";      t[0].flag = &g_s.no_card;           t[0].err = BCM_ERR_ENUM; t[0].uploads = 0u;
    t[1].n = "S21 Upload kaputt";    t[1].flag = &g_s.corrupt_ram_write; t[1].err = BCM_ERR_FN2;  t[1].uploads = 3u;
    t[2].n = "S21 Grundeinstellung"; t[2].flag = NULL;                   t[2].err = BCM_ERR_CTRL_STATUS; t[2].uploads = 3u;
    for (i = 0; i < 3u; i++) {
        fresh();
        if (t[i].flag != NULL) *t[i].flag = 1; else { g_s.bad_cmd = 86u; g_s.bad_status = 1u; }
        for (k = 1; k <= BCM_LOCK_STARTS; k++) {
            CHECK(t[i].n, g_d.state != BCM_ST_LOCKED && bcm_drv_join(&g_d, SSID, PSK) == 0);
            (void)run_until(k < BCM_LOCK_STARTS ? BCM_ST_FAILED : BCM_ST_LOCKED, 10000);
            CHECK(t[i].n, g_d.start_fails == k && g_d.starts == k && g_d.err == t[i].err);
        }
        CHECK(t[i].n, g_d.uploads == t[i].uploads);
        locked_stays(t[i].n, BCM_LOCK_START);
        unlock_works(t[i].n);
    }

    /* Ein gelungener Start beendet die Folge */
    fresh();
    for (i = 1; i < BCM_LOCK_STARTS; i++) {
        start_failure();
    }
    CHECK("S21", g_d.start_fails == BCM_LOCK_STARTS - 1u && connect_now(8000));
    CHECK("S21", g_d.start_fails == 0u && g_d.fails == BCM_LOCK_STARTS - 1u && g_d.lock == BCM_LOCK_NONE);
    violations("S21");

    /* Ausschalten ist kein Ausfall, loescht aber auch keinen Zaehler */
    fresh();
    start_failure();
    for (i = 0; i < 20u; i++) {
        bcm_drv_off(&g_d);
        CHECK("S21", bcm_drv_join(&g_d, SSID, PSK) == 0);
        run(i * 7u);
    }
    CHECK("S21", g_d.start_fails == 1u && g_d.fails == 1u && connect_now(8000));
    violations("S21");

    /* Aufheben ohne Sperre stoert den Betrieb nicht */
    bcm_drv_lock_reset(&g_d);
    CHECK("S21", bcm_drv_is_up(&g_d) && g_d.fails == 0u);
    bcm_drv_lock_reset(NULL);
}

static void s22_unstable_lock(void)
{
    static const uint32_t dwell[] = { 0u, 1000u, 60000u, BCM_STABLE_MS - 1000u };
    uint32_t i, k, ups;

    /* Chip startet jedes Mal und faellt danach wieder aus, auch langsam und trotz gueltiger Rahmen */
    for (i = 0; i < sizeof dwell / sizeof dwell[0]; i++) {
        fresh();
        for (k = 1; k <= BCM_LOCK_FAILS; k++) {
            CHECK("S22", connect_now(8000) && g_d.start_fails == 0u);
            run(dwell[i]);
            chip_sim_event(&g_s, 46u, 0u, 0u, 0u);
            run(20);
            run_failure();
            CHECK("S22", g_d.fails == k && g_d.starts == k && g_d.uploads == k);
        }
        locked_stays("S22", BCM_LOCK_UNSTABLE);
        unlock_works("S22");
    }

    /* Gemischt: Fehlstarts und Ausfaelle im Betrieb, nie drei Fehlstarts in Folge */
    fresh();
    start_failure();
    start_failure();
    CHECK("S22", connect_now(8000));
    run_failure();
    start_failure();
    CHECK("S22", g_d.state == BCM_ST_FAILED && g_d.start_fails == 1u && g_d.fails == 4u);
    start_failure();
    CHECK("S22", g_d.state == BCM_ST_LOCKED && g_d.lock == BCM_LOCK_UNSTABLE && g_d.starts == 5u);

    /* Nach stabilem Betrieb zaehlt ein Ausfall wieder als erster, auch ueber den Zeitueberlauf */
    fresh();
    g_now = 0xFFFFFFFFu - BCM_STABLE_MS / 2u;
    chip_sim_time(&g_s, g_now);
    for (k = 0; k < BCM_LOCK_FAILS + 2u; k++) {
        CHECK("S22", connect_now(8000));
        run(BCM_STABLE_MS);
        CHECK("S22", g_d.fails == (k != 0u));           /* ohne neuen Rahmen noch nicht als stabil belegt */
        chip_sim_event(&g_s, 46u, 0u, 0u, 0u);
        run(20);
        CHECK("S22", g_d.fails == 0u);
        run_failure();
        CHECK("S22", g_d.state == BCM_ST_FAILED && g_d.fails == 1u);
    }
    violations("S22");

    /* Haengender Chip: lange Laufzeit ohne Lebenszeichen gilt nicht als stabil */
    fresh();
    for (k = 1; k <= BCM_LOCK_FAILS; k++) {
        CHECK("S22", connect_now(8000));
        g_s.hang = 1;
        run(BCM_STABLE_MS + 1000u);
        bcm_drv_leave(&g_d);
        while (!(g_d.state >= BCM_ST_FAILED)) {
            run(1);
        }
        g_s.hang = 0;
    }
    CHECK("S22", g_d.state == BCM_ST_LOCKED && g_d.lock == BCM_LOCK_UNSTABLE && g_s.power_ups == BCM_LOCK_FAILS);

    /* Ganze Kette, zwei Stunden: der Automat versucht es weiter, der Chip bleibt aus */
    for (i = 0; i < 2u; i++) {
        uint32_t t;

        chain_begin();
        g_s.no_card = i == 0u;
        for (t = 0; t < 7200000u / 200u; t++) {
            if (wifi_step(&g_w, g_now, &g_wp) == WIFI_ST_CONNECTED && g_d.state == BCM_ST_UP) {
                g_s.bus_fail_at = g_s.ops + 1u;
                g_s.bus_fail_n = 1000u;
            }
            if (g_d.state >= BCM_ST_FAILED) {
                g_s.bus_fail_n = 0u;
            }
            run(200);
        }
        ups = g_s.power_ups;
        printf("  Kette, zwei Stunden, %s: %lu init-Aufrufe, %lu Chipstarts, %lu Uploads\n",
               i == 0u ? "toter Chip" : "instabiler Chip", (unsigned long)g_inits, (unsigned long)ups,
               (unsigned long)g_d.uploads);
        CHECK("S22", g_d.state == BCM_ST_LOCKED && ups == (i == 0u ? BCM_LOCK_STARTS : BCM_LOCK_FAILS) && g_inits > 100u);
        clear_faults();
        bcm_drv_lock_reset(&g_d);
        CHECK("S22", chain_until(WIFI_ST_CONNECTED, 70000) < 70000u && g_s.power_ups == ups + 1u);
        violations("S22");
    }
}

/* Start der Firmware nach den Messwerten aus Schritt C (tests/board/fw_upload/SCHRITT_C.md) */
static void s23_first_frame(void)
{
    static const uint32_t ms[] = { 1u, 150u, 240u, 1000u, 2900u };
    static const uint8_t  head[12] = { 12, 0, 0xF3, 0xFF, 0, 1, 0, 12, 0, 6, 0, 0 };
    uint8_t  f[12];
    uint32_t i, seq, bad;

    /* Vorgaben des Simulators = Messwerte */
    fresh();
    while (!g_s.announced && g_now < 20000u) {
        run(1);
    }
    CHECK("S23", g_s.announced && g_now - g_s.t_run == 240u && g_d.state == BCM_ST_BOOT);
    CHECK("S23", (g_s.intstatus & 0x008200C0u) == 0x008200C0u);
    CHECK("S23", g_s.q_n == 1u && g_s.q[0].len == 12u && memcmp(g_s.q[0].f, head, 12u) == 0);
    /* Der Treiber sendet erst, wenn er diesen Rahmen gelesen hat */
    CHECK("S23", g_d.link.tx_max == 0u && g_s.requests == 0u);
    while (g_s.q_n != 0u && g_s.requests == 0u && g_now < 20000u) {
        g_now++;
        chip_sim_time(&g_s, g_now);
        one_step();
    }
    CHECK("S23", g_d.link.tx_max == 6u && g_d.rx_bad == 0u && g_d.rx_errs == 0u && g_d.state == BCM_ST_CONFIG);
    CHECK("S23", run_until(BCM_ST_READY, 1000) < 1000u && g_d.resends == 0u && g_d.rx_bad == 0u);
    CHECK("S23", g_d.link.tx_max == (uint8_t)(g_d.link.tx_seq + 6u) && connect_now(8000));

    /* Reiner Kopf auf Kanal 1 im Betrieb: nur das Guthaben aendert sich */
    for (i = 0; i < 3u; i++) {
        seq = g_d.link.tx_seq;
        bad = g_d.rx_bad;
        memcpy(f, head, sizeof f);
        f[9] = (uint8_t)(seq + 9u + i);
        chip_sim_raw(&g_s, f, sizeof f);
        run(200);
        CHECK("S23", g_d.link.tx_max == (uint8_t)(seq + 9u + i) && g_d.link.tx_seq == seq);
        CHECK("S23", g_d.rx_bad == bad && bcm_drv_is_up(&g_d) && g_d.link_lost == 0u);
    }
    violations("S23");

    /* Andere Startzeiten innerhalb der Frist von 3 s */
    for (i = 0; i < sizeof ms / sizeof ms[0]; i++) {
        fresh();
        g_s.run_ms = ms[i];
        CHECK("S23", run_until(BCM_ST_READY, 6000) < 6000u && g_s.boots == 1u && g_d.starts == 1u);
        violations("S23");
    }
    /* Danach: eigener Fehlercode, Chip aus */
    fresh();
    g_s.run_ms = 3200u;
    (void)run_until(BCM_ST_FAILED, 6000);
    CHECK("S23", g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_FN2 && !g_s.powered && g_s.requests == 0u);
    violations("S23");
}

/* Abfragemodus (cfg.probe): nur Lesebefehle, kein Funk, kein Join */
static void probe_begin(void)
{
    bcm_bus_t    b = make_bus();
    bcm_config_t c = make_cfg();

    fresh();
    c.probe = 1u;
    (void)new_driver(&b, &c);
}
static void s24_probe(void)
{
    static const uint8_t k_short[] = { 1u, 3u, 5u };
    uint32_t i, k;

    probe_begin();
    CHECK("S24", run_until(BCM_ST_READY, 6000) < 6000u && g_s.requests == 3u && g_d.resends == 0u);
    CHECK("S24", strstr(g_d.version, "version 5.90.230.38") != NULL);
    CHECK("S24", memcmp(g_d.mac, g_s.mac, 6u) == 0 && g_d.radio_up == 0u);
    CHECK("S24", g_s.trace[0].cmd == 262u && strcmp(g_s.trace[0].name, "ver") == 0);
    CHECK("S24", g_s.trace[1].cmd == 262u && strcmp(g_s.trace[1].name, "cur_etheraddr") == 0);
    CHECK("S24", g_s.trace[2].cmd == 162u);
    /* Danach bleibt es still: kein Join, keine weitere Anfrage, Funk aus */
    for (i = 0; i < 5u; i++) {
        CHECK("S24", bcm_drv_join(&g_d, SSID, PSK) == -1 && !has_secret(&g_d, sizeof g_d));
        bcm_drv_leave(&g_d);
        run(2000);
    }
    CHECK("S24", g_d.state == BCM_ST_READY && g_s.requests == 3u && !g_s.radio && g_s.data_frames == 0u && g_s.power_ups == 1u);
    for (k = 0; k < g_s.trace_n; k++) {
        CHECK("S24", g_s.trace[k].set == 0u);
    }
    violations("S24");

    probe_begin();                                      /* Funk schon an: wird gemeldet */
    g_s.radio_at_boot = 1;
    CHECK("S24", run_until(BCM_ST_READY, 6000) < 6000u && g_d.radio_up == 1u);

    for (i = 1; i <= 3u; i++) {
        probe_begin();                                  /* eine Antwort verloren: eine Wiederholung */
        g_s.drop_at = i;
        g_s.drop_n = 1u;
        CHECK("S24", run_until(BCM_ST_READY, 8000) < 8000u && g_d.resends == 1u && g_s.requests == 4u);
        violations("S24");
        probe_begin();                                  /* keine Antwort: Fehler, Chip aus, kein neuer Start */
        g_s.drop_at = i;
        g_s.drop_n = 1000u;
        (void)run_until(BCM_ST_FAILED, 9000);
        CHECK("S24", g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_CTRL_TIMEOUT && !g_s.powered);
        CHECK("S24", bcm_drv_join(&g_d, SSID, PSK) == -1);
        run(20000);
        CHECK("S24", g_d.state == BCM_ST_FAILED && g_s.power_ups == 1u && !g_s.radio);
        probe_begin();                                  /* Fehlerstatus */
        if (i == 3u) {
            g_s.bad_cmd = 162u;
        } else {
            g_s.bad_name = i == 1u ? "ver" : "cur_etheraddr";
        }
        g_s.bad_status = 0xFFFFFFFEu;
        (void)run_until(BCM_ST_FAILED, 6000);
        CHECK("S24", g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_CTRL_STATUS && g_s.requests == i);
        probe_begin();                                  /* zu kurze Antwort auf die MAC-Abfrage */
        g_s.short_answers = k_short[i - 1u];
        (void)run_until(BCM_ST_FAILED, 6000);
        CHECK("S24", g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_CTRL_STATUS && g_s.requests == 2u);
    }

    fresh();                                            /* ohne den Schalter unveraendert */
    CHECK("S24", run_until(BCM_ST_READY, 6000) < 6000u && g_s.requests == 14u && g_s.radio);
}

/* Abfragen wie im Board-Lauf von Schritt D: ohne Interrupt, die Antwort liegt beim ersten Nachsehen bereit */
static void s25_probe_measured(void)
{
    static const uint32_t ms[] = { 0u, 1u, 20u, 99u };
    uint32_t i, t;

    probe_begin();
    g_s.irq_dead = 1;
    CHECK("S25", run_until(BCM_ST_CONFIG, 5000) < 5000u);
    t = run_until(BCM_ST_READY, 5000);
    CHECK("S25", t <= 6u && g_s.requests == 3u && g_d.resends == 0u && g_d.rx_bad == 0u && g_d.rx_errs == 0u);
    /* Der Interrupt-Status blieb bis dahin ungelesen, die Startmeldung unquittiert (Messwert 0x000200C0) */
    CHECK("S25", g_s.intstatus == 0x000200C0u && g_s.mail_acks == 0u);
    run(BCM_POLL_MS + 5u);
    CHECK("S25", g_s.mail_acks == 1u && (g_s.intstatus & 0xC0u) == 0u && g_d.state == BCM_ST_READY && g_s.requests == 3u);
    violations("S25");

    for (i = 0; i < sizeof ms / sizeof ms[0]; i++) {    /* spaetere Antworten: mit Interrupt sofort, ohne im 100-ms-Takt */
        probe_begin();
        g_s.answer_ms = ms[i];
        (void)run_until(BCM_ST_CONFIG, 5000);
        t = run_until(BCM_ST_READY, 5000);
        CHECK("S25", t >= 3u * ms[i] && t <= 3u * (ms[i] + 2u) + 3u && g_d.resends == 0u);
        violations("S25");
        probe_begin();
        g_s.answer_ms = ms[i];
        g_s.irq_dead = 1;
        (void)run_until(BCM_ST_CONFIG, 5000);
        t = run_until(BCM_ST_READY, 5000);
        CHECK("S25", t >= 3u * ms[i] && t <= 3u * (BCM_POLL_MS + 2u) + 3u && g_d.resends == 0u);
        violations("S25");
    }
}

static const char k_none[3] = { 0, 0, 0 };      /* kein Land eingestellt */

/* Frischer Chip, Treiber mit diesem Laendercode (3 Byte). Rueckgabe von bcm_drv_init() */
static int country_begin(const char *cc, uint8_t probe)
{
    bcm_bus_t    b = make_bus();
    bcm_config_t c = make_cfg();

    fresh();
    memcpy(c.country, cc, 3u);
    c.probe = probe;
    return new_driver(&b, &c);
}

/* Anfragen seit "from": genau ein Start, Land gesetzt und gelesen vor dem einzigen UP */
static int country_before_up(uint32_t from, const char *cc)
{
    uint32_t i, set = 0u, get = 0u, up = 0u;

    for (i = from; i < g_s.trace_n; i++) {
        if (strcmp(g_s.trace[i].name, "country") == 0) {
            if (up != 0u) {
                return 0;
            }
            if (g_s.trace[i].set) {
                set += (uint32_t)(g_s.trace[i].len == 4u && memcmp(g_s.trace[i].data, cc, 3u) == 0 && g_s.trace[i].data[3] == 0u);
            } else {
                get += (uint32_t)(set == 1u);
            }
        } else if (g_s.trace[i].cmd == 2u) {
            up += (uint32_t)(set == 1u && get >= 1u);
        }
    }
    return set == 1u && get >= 1u && up == 1u;
}

static int sent_up(void)
{
    uint32_t i;

    for (i = 0; i < g_s.trace_n; i++) {
        if (g_s.trace[i].cmd == 2u) {
            return 1;
        }
    }
    return 0;
}

/* Der Start ist gescheitert, ohne dass der Funk je an war */
static void radio_stayed_off(bcm_err_t e)
{
    (void)run_until(BCM_ST_FAILED, 10000);
    CHECK("S26", g_d.state == BCM_ST_FAILED && g_d.err == e && !g_s.powered && !g_s.radio && !sent_up());
    CHECK("S26", bcm_drv_join_status(&g_d) == -1 && !has_secret(&g_d, sizeof g_d));
    violations("S26");
}

/* Laendercode: Pflicht, ohne Vorgabe, vor dem Einschalten des Funks */
static void s26_country(void)
{
    static const char good[][3] = { "DE", "SI", "AT", "US", "AA", "ZZ", "XK", "AX" };
    static const char wrong[][3] = { "", "D", { 'D', 'E', 'U' }, "de", "De", "dE", "D1", "1D", "D ", " D", "XX",
                                     "@A", "A[", { '\0', 'D', '\0' }, { '\0', 'D', 'E' }, "\xC4" "A" };
    bcm_bus_t    b = make_bus();
    bcm_config_t c;
    uint32_t     i, n;

    for (i = 0; i < sizeof good / sizeof good[0]; i++) {
        CHECK("S26", country_begin(good[i], 0u) == 0 && connect_now(8000));
        CHECK("S26", country_before_up(0u, good[i]) && memcmp(g_s.country, good[i], 3u) == 0);
        n = g_s.trace_n;                                /* jeder neue Chipstart setzt das Land erneut */
        bcm_drv_off(&g_d);
        CHECK("S26", connect_now(8000) && country_before_up(n, good[i]));
        violations("S26");
    }
    for (i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        CHECK("S26", !bcm_country_valid(wrong[i]) && country_begin(wrong[i], 0u) == BCM_INIT_COUNTRY);
        CHECK("S26", bcm_drv_join(&g_d, SSID, PSK) == -1 && !has_secret(&g_d, sizeof g_d));
        bcm_drv_lock_reset(&g_d);
        bcm_drv_leave(&g_d);
        bcm_drv_off(&g_d);
        CHECK("S26", bcm_drv_join(&g_d, SSID, PSK) == -1);
        run(2000);
        CHECK("S26", g_d.state == BCM_ST_OFF && g_s.ops == 0u && g_s.power_ups == 0u && g_s.requests == 0u && !g_s.radio);
        c = make_cfg();                                 /* danach mit gueltigem Code, ohne den Speicher zu loeschen */
        CHECK("S26", bcm_drv_init(&g_d, &b, &c) == 0 && connect_now(8000) && country_before_up(0u, "DE"));
        memcpy(c.country, wrong[i], 3u);                /* laufender Treiber: ein weiterer Aufruf aendert nichts */
        CHECK("S26", bcm_drv_init(&g_d, &b, &c) == 1 && bcm_drv_is_up(&g_d) && strcmp(g_d.cfg.country, "DE") == 0);
        violations("S26");
    }
    CHECK("S26", !bcm_country_valid(NULL));

    (void)country_begin("DE", 0u);                      /* Chip lehnt das Land ab */
    (void)bcm_drv_join(&g_d, SSID, PSK);
    g_s.bad_name = "country";
    g_s.bad_status = 0xFFFFFFFEu;
    radio_stayed_off(BCM_ERR_CTRL_STATUS);
    CHECK("S26", g_s.requests == 9u);                   /* schon das Setzen gilt als gescheitert */
    clear_faults();
    CHECK("S26", connect_now(8000));

    (void)country_begin("DE", 0u);                      /* Chip uebernimmt ein anderes Land */
    (void)bcm_drv_join(&g_d, SSID, PSK);
    g_s.country_other = "US";
    radio_stayed_off(BCM_ERR_COUNTRY);
    (void)country_begin("DE", 0u);                      /* nur der zweite Buchstabe weicht ab */
    g_s.country_other = "DK";
    radio_stayed_off(BCM_ERR_COUNTRY);
    (void)country_begin("DE", 0u);                      /* nichts uebernommen */
    g_s.country_other = "\0";
    radio_stayed_off(BCM_ERR_COUNTRY);
    (void)country_begin("DE", 0u);                      /* Antwort zu kurz */
    g_s.short_answers = 1u;
    radio_stayed_off(BCM_ERR_COUNTRY);

    for (i = 9; i <= 10u; i++) {                        /* Setzen oder Ruecklesen bleibt unbeantwortet */
        (void)country_begin("DE", 0u);
        g_s.drop_at = i;
        g_s.drop_n = 1000u;
        radio_stayed_off(BCM_ERR_CTRL_TIMEOUT);
    }
    for (i = 1; i <= BCM_COUNTRY_TRIES; i++) {          /* kurz beschaeftigt: hoechstens drei Versuche */
        (void)country_begin("DE", 0u);
        g_s.country_busy = i;
        if (i < BCM_COUNTRY_TRIES) {
            CHECK("S26", connect_now(8000) && country_before_up(0u, "DE") && g_s.requests == 21u + i);
            bcm_drv_off(&g_d);                          /* der Zaehler beginnt je Start neu */
            g_s.country_busy = i;
            CHECK("S26", connect_now(8000));
        } else {
            radio_stayed_off(BCM_ERR_CTRL_STATUS);
            CHECK("S26", g_s.requests == 9u + BCM_COUNTRY_TRIES);
        }
        violations("S26");
    }

    for (i = 0; i < 2u; i++) {                          /* Abfragemodus: kein Land noetig, keines gesendet */
        CHECK("S26", country_begin(i == 0u ? k_none : "DE", 1u) == 0 && run_until(BCM_ST_READY, 6000) < 6000u);
        CHECK("S26", g_s.requests == 3u && g_s.country[0] == '\0' && !g_s.radio && !sent_up());
        CHECK("S26", bcm_drv_join(&g_d, SSID, PSK) == -1);
        violations("S26");
    }
}

/* Frischer Chip, Treiber mit diesem Land und dieser Sendeleistung. Rueckgabe von bcm_drv_init() */
static int tx_begin(const char *cc, int dbm, uint8_t probe)
{
    bcm_bus_t    b = make_bus();
    bcm_config_t c = make_cfg();

    fresh();
    memcpy(c.country, cc, 3u);
    c.tx_dbm = (int8_t)dbm;
    c.probe = probe;
    return new_driver(&b, &c);
}

/* Anfragen seit "from": Land, dann genau einmal dieser Wert, gelesen, UP, noch einmal gelesen */
static int tx_before_up(uint32_t from, uint32_t qdbm)
{
    static const struct { uint32_t cmd; uint8_t set; const char *name; } want[] = {
        { 263u, 1u, "country" }, { 262u, 0u, "country" }, { 263u, 1u, "qtxpower" }, { 262u, 0u, "qtxpower" },
        { 2u, 1u, "" }, { 262u, 0u, "qtxpower" }
    };
    uint32_t i, n = 0u, value = 0u;

    for (i = from; i < g_s.trace_n; i++) {
        if (g_s.trace[i].cmd != 2u && strcmp(g_s.trace[i].name, "country") != 0 && strcmp(g_s.trace[i].name, "qtxpower") != 0) {
            continue;
        }
        if (n >= 6u || g_s.trace[i].cmd != want[n].cmd || g_s.trace[i].set != want[n].set || strcmp(g_s.trace[i].name, want[n].name) != 0) {
            return 0;
        }
        if (n == 2u && g_s.trace[i].len == 4u) {        /* alle vier Byte: Bit 31 darf nie gesetzt sein */
            value = (uint32_t)g_s.trace[i].data[0] | (uint32_t)g_s.trace[i].data[1] << 8 |
                    (uint32_t)g_s.trace[i].data[2] << 16 | (uint32_t)g_s.trace[i].data[3] << 24;
        }
        n++;
    }
    return n == 6u && value == qdbm;
}

/* Sendeleistung: Pflicht, nach oben begrenzt, vor dem Einschalten des Funks */
static void s27_tx_power(void)
{
    static const struct { const char *cc; int dbm; uint32_t qdbm; } t[] = {
        { "DE", 1, 4u }, { "DE", 10, 40u }, { "SI", 13, 52u },                          /* unveraendert */
        { "DE", 14, 54u }, { "SI", 20, 54u }, { "AT", 127, 54u },                       /* Grenze des Moduls */
        { "US", 9, 36u }, { "US", 10, 40u }, { "US", 11, 40u }, { "CH", 127, 40u }      /* Land ohne geprueften Wert */
    };
    static const int wrong[] = { 0, -1, -10, -128 };
    bcm_bus_t    b = make_bus();
    bcm_config_t c;
    char         cc[3] = { 0, 0, 0 };
    uint32_t     i, n, want, eu = 0u, other = 0u, bad = 0u;
    int          dbm;

    for (cc[0] = 'A'; cc[0] <= 'Z'; cc[0]++) {          /* alle Laender, alle Werte: nie ueber der Grenze */
        for (cc[1] = 'A'; cc[1] <= 'Z'; cc[1]++) {
            n = bcm_tx_qdbm(cc, 127);
            eu += (uint32_t)(n == 54u);
            other += (uint32_t)(n == 40u);
            for (dbm = -128; dbm <= 127; dbm++) {
                want = dbm < 1 ? 0u : (uint32_t)dbm * 4u < n ? (uint32_t)dbm * 4u : n;
                bad += (uint32_t)(bcm_tx_qdbm(cc, (int8_t)dbm) != want);
            }
        }
    }
    CHECK("S27", eu == 27u && other == 26u * 26u - 27u - 1u && bad == 0u);      /* 1 = XX */
    CHECK("S27", bcm_tx_qdbm("XX", 10) == 0u && bcm_tx_qdbm(k_none, 10) == 0u && bcm_tx_qdbm(NULL, 10) == 0u);

    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        CHECK("S27", tx_begin(t[i].cc, t[i].dbm, 0u) == 0 && connect_now(8000));
        CHECK("S27", tx_before_up(0u, t[i].qdbm) && g_s.qtxpower == t[i].qdbm && g_d.tx_qdbm == t[i].qdbm);
        n = g_s.trace_n;                                /* jeder neue Chipstart setzt die Leistung erneut */
        bcm_drv_off(&g_d);
        CHECK("S27", connect_now(8000) && tx_before_up(n, t[i].qdbm));
        violations("S27");
    }
    for (i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        CHECK("S27", tx_begin("DE", wrong[i], 0u) == BCM_INIT_TXPOWER && bcm_drv_join(&g_d, SSID, PSK) == -1);
        run(2000);
        CHECK("S27", g_d.state == BCM_ST_OFF && g_s.ops == 0u && g_s.power_ups == 0u && !g_s.radio);
        c = make_cfg();                                 /* danach mit gueltigem Wert */
        CHECK("S27", bcm_drv_init(&g_d, &b, &c) == 0 && connect_now(8000) && tx_before_up(0u, 40u));
        violations("S27");
    }
    CHECK("S27", tx_begin(k_none, 0, 0u) == BCM_INIT_COUNTRY);

    (void)tx_begin("DE", 10, 0u);                       /* Chip lehnt den Befehl ab */
    (void)bcm_drv_join(&g_d, SSID, PSK);
    g_s.bad_name = "qtxpower";
    g_s.bad_status = 0xFFFFFFE9u;
    radio_stayed_off(BCM_ERR_CTRL_STATUS);
    CHECK("S27", g_s.requests == 11u);
    for (i = 0; i < 6u; i++) {                          /* Chip bestaetigt die Grenze nicht */
        (void)tx_begin("DE", 10, 0u);
        (void)bcm_drv_join(&g_d, SSID, PSK);
        if (i == 0u) g_s.tx_other = 41u;
        if (i == 1u) g_s.tx_other = 127u;
        if (i == 2u) g_s.tx_other = 0x80000000u | 40u;
        if (i == 3u) g_s.tx_zero = 1;
        if (i >= 4u) g_s.short_answers = 3u;
        g_s.pad_zero = i == 5u;                         /* der fehlende Rest saehe sonst gueltig aus */
        radio_stayed_off(BCM_ERR_TXPOWER);
    }
    (void)tx_begin("DE", 10, 0u);                       /* weniger als verlangt ist erlaubt */
    g_s.tx_other = 30u;
    CHECK("S27", connect_now(8000) && g_s.qtxpower == 30u);
    for (i = 11; i <= 12u; i++) {                       /* Setzen oder Ruecklesen bleibt unbeantwortet */
        (void)tx_begin("DE", 10, 0u);
        g_s.drop_at = i;
        g_s.drop_n = 1000u;
        radio_stayed_off(BCM_ERR_CTRL_TIMEOUT);
    }
    for (i = 0; i < 2u; i++) {                          /* UP hebt die Grenze auf, oder die Nachfrage bleibt ohne Antwort */
        (void)tx_begin("DE", 10, 0u);
        (void)bcm_drv_join(&g_d, SSID, PSK);
        if (i == 0u) {
            g_s.tx_reset_at_up = 1;
        } else {
            g_s.drop_at = 14u;
            g_s.drop_n = 1000u;
        }
        (void)run_until(BCM_ST_FAILED, 10000);
        CHECK("S27", g_d.state == BCM_ST_FAILED && g_d.err == (i == 0u ? BCM_ERR_TXPOWER : BCM_ERR_CTRL_TIMEOUT));
        CHECK("S27", !g_s.powered && sent_up() && g_s.trace_n == 14u + i && bcm_drv_join_status(&g_d) == -1);   /* kein Join */
        violations("S27");
    }
    for (i = 0; i < 2u; i++) {                          /* Abfragemodus: kein Wert noetig, keiner gesendet */
        CHECK("S27", tx_begin("DE", i == 0u ? 0 : 10, 1u) == 0 && run_until(BCM_ST_READY, 6000) < 6000u);
        CHECK("S27", g_s.requests == 3u && g_s.qtxpower == 127u && g_d.tx_qdbm == 0u && !sent_up());
        violations("S27");
    }
}

/* Setzt im Betrieb und liefert den Status, sobald er feststeht */
static int tx_change(uint8_t q)
{
    uint32_t t;

    CHECK("S31", bcm_drv_set_tx(&g_d, q) == 0);
    for (t = 0; t < 6000u && bcm_drv_tx_status(&g_d) == 1 && g_d.state == BCM_ST_UP; t++) run(1);
    return bcm_drv_tx_status(&g_d);
}
/* Sendeleistung im laufenden Netzbetrieb: setzen, zuruecklesen, nie ueber der Startgrenze */
/* Empfangspegel: 2 s nach dem Verbinden, dann alle 10 s; Unsinn und Ablehnung heissen "unbekannt" und sind kein Ausfall */
static void s36_rssi(void)
{
    static const struct { int32_t chip; int8_t want; } v[] = { { -1, -1 }, { -100, -100 }, { -101, 0 }, { 1, 0 }, { 52, 0 }, { INT32_MIN, 0 }, { -87, -87 } };
    uint32_t i;

    fresh();
    CHECK("S36", run_until(BCM_ST_READY, 6000) < 6000u);
    run(30000);
    CHECK("S36", g_s.rssi_asked == 0u && connect_now(8000) && g_d.rssi == 0);
    run(1500);
    CHECK("S36", g_s.rssi_asked == 0u && g_d.rssi == 0);
    run(1000);
    CHECK("S36", g_s.rssi_asked == 1u && g_d.rssi == -52);
    for (i = 0; i < sizeof v / sizeof v[0]; i++) {
        g_s.rssi = v[i].chip;
        run(10000);
        CHECK("S36", g_s.rssi_asked == i + 2u && g_d.rssi == v[i].want && bcm_drv_is_up(&g_d));
    }
    g_s.bad_cmd = 127u; g_s.bad_status = 1u;                        /* abgelehnt */
    run(25000);
    CHECK("S36", g_d.rssi == 0 && bcm_drv_is_up(&g_d) && g_d.fail_total == 0u);
    clear_faults();
    g_s.rssi = -60;
    run(10000);
    CHECK("S36", g_d.rssi == -60);
    bcm_drv_leave(&g_d);                                            /* getrennt: kein alter Wert */
    run(200);
    CHECK("S36", g_d.rssi == 0 && connect_now(8000) && g_d.rssi == 0);
    run(2500);
    CHECK("S36", g_d.rssi == -60);
    g_s.hang = 1;                                                   /* keine Antwort ist dagegen ein Ausfall */
    (void)run_until(BCM_ST_FAILED, 16000u);
    CHECK("S36", g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_CTRL_TIMEOUT && g_d.rssi == 0);
    g_s.hang = 0;
    fresh();                                                        /* Pegelantworten ersetzen die Nachfrage nicht: Funk heimlich aus wird bemerkt */
    CHECK("S36", connect_now(8000));
    g_s.radio = 0;
    (void)run_until(BCM_ST_FAILED, 40000u);
    CHECK("S36", g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_RADIO);
    violations("S36");
}

static void s31_tx_running(void)
{
    uint32_t i, n;

    CHECK("S31", tx_begin("DE", 20, 0u) == 0 && connect_now(8000) && g_d.tx_max == 54u && g_d.tx_read == 54u && bcm_drv_tx_status(&g_d) == 0);
    n = g_s.requests;
    CHECK("S31", bcm_drv_set_tx(&g_d, 3u) == -1 && bcm_drv_set_tx(&g_d, 0u) == -1 && bcm_drv_set_tx(&g_d, 55u) == -1 && bcm_drv_set_tx(&g_d, 255u) == -1 && bcm_drv_set_tx(&g_d, 54u) == 0);
    run(100);
    CHECK("S31", g_s.requests == n && g_s.qtxpower == 54u);         /* nichts zu tun: keine Anfrage */
    CHECK("S31", tx_change(40u) == 0 && g_s.qtxpower == 40u && g_d.tx_read == 40u && g_d.tx_qdbm == 40u && g_s.requests == n + 2u);
    CHECK("S31", strcmp(g_s.trace[g_s.trace_n - 2u].name, "qtxpower") == 0 && g_s.trace[g_s.trace_n - 2u].set && strcmp(g_s.trace[g_s.trace_n - 1u].name, "qtxpower") == 0 && !g_s.trace[g_s.trace_n - 1u].set);
    CHECK("S31", tx_change(4u) == 0 && tx_change(54u) == 0 && g_s.qtxpower == 54u && bcm_drv_is_up(&g_d) && g_d.fail_total == 0u);
    CHECK("S31", tx_change(30u) == 0);
    n = g_s.trace_n;                                                /* neuer Chipstart: gleich mit dem geltenden Wert */
    bcm_drv_off(&g_d);
    CHECK("S31", g_d.tx_read == 0u && bcm_drv_tx_status(&g_d) == 1 && connect_now(8000) && tx_before_up(n, 30u) && bcm_drv_tx_status(&g_d) == 0);
    bcm_drv_off(&g_d);
    n = g_s.trace_n = 0u;                                           /* der Mitschnitt fasst nur SIM_TRACE Anfragen */
    CHECK("S31", bcm_drv_set_tx(&g_d, 50u) == 0 && connect_now(8000) && tx_before_up(n, 50u));           /* bei ausgeschaltetem Chip vorgemerkt */
    violations("S31");

    g_s.bad_name = "qtxpower"; g_s.bad_status = 0xFFFFFFE9u;        /* lehnt auch das Ruecklesen ab: unbekannt heisst aus */
    CHECK("S31", bcm_drv_set_tx(&g_d, 40u) == 0); run(100);
    CHECK("S31", g_d.fail_err == BCM_ERR_TXPOWER && !bcm_drv_is_up(&g_d));
    g_s.bad_name = NULL;

    CHECK("S31", tx_begin("DE", 20, 0u) == 0 && connect_now(8000));
    g_s.bad_at = g_s.requests + 1u; g_s.bad_status = 0xFFFFFFE9u;   /* lehnt nur das Setzen ab: der alte Wert gilt weiter */
    CHECK("S31", tx_change(40u) == -1 && g_d.tx_read == 54u && bcm_drv_is_up(&g_d));
    g_s.bad_at = 0u;
    CHECK("S31", tx_change(54u) == 0 && tx_change(40u) == 0);
    g_s.bad_at = g_s.requests + 1u;                                 /* lehnt das Anheben ab: gelesen wird weniger, trotzdem abgelehnt */
    CHECK("S31", tx_change(54u) == -1 && g_d.tx_read == 40u && bcm_drv_is_up(&g_d));
    g_s.bad_at = 0u;
    g_s.tx_other = 44u;                                             /* uebernimmt mehr als verlangt, aber noch erlaubt */
    CHECK("S31", tx_change(20u) == -1 && g_d.tx_read == 44u && bcm_drv_is_up(&g_d));
    g_s.tx_other = 10u;                                             /* weniger ist erlaubt */
    CHECK("S31", tx_change(24u) == 0 && g_d.tx_read == 10u);
    violations("S31");
    for (i = 0; i < 4u; i++) {                                      /* ueber der Grenze oder unbekannt: Funk aus */
        CHECK("S31", tx_begin("DE", 10, 0u) == 0 && connect_now(8000));
        if (i == 0u) g_s.tx_other = 41u;
        if (i == 1u) g_s.tx_other = 0x80000000u | 20u;
        if (i == 2u) g_s.tx_zero = 1;
        if (i == 3u) { g_s.drop_at = g_s.requests + 1u; g_s.drop_n = 1000u; }
        CHECK("S31", bcm_drv_set_tx(&g_d, 20u) == 0); run(8000);
        CHECK("S31", !bcm_drv_is_up(&g_d) && !g_s.radio && g_d.fail_total == 1u && g_d.fail_err == (i == 3u ? BCM_ERR_CTRL_TIMEOUT : BCM_ERR_TXPOWER));
    }
    CHECK("S31", tx_begin("DE", 10, 0u) == 0 && connect_now(8000));   /* nach dem Trennen: vor dem naechsten Join */
    bcm_drv_leave(&g_d);
    CHECK("S31", bcm_drv_set_tx(&g_d, 8u) == 0 && bcm_drv_join(&g_d, SSID, PSK) == 0);
    CHECK("S31", run_until(BCM_ST_JOINING, 5000) < 5000u && g_s.qtxpower == 8u && run_until(BCM_ST_UP, 8000) < 8000u && g_d.tx_read == 8u);
    violations("S31");
    g_d.cfg.net = 0u;
    CHECK("S31", bcm_drv_set_tx(&g_d, 20u) == -1);
}

static int scan_begin(const char *cc, int dbm, uint8_t probe)
{
    bcm_bus_t    b = make_bus();
    bcm_config_t c = make_cfg();

    fresh();
    g_s.scan_nets = 5u;
    memcpy(c.country, cc, 3u);
    c.tx_dbm = (int8_t)dbm;
    c.probe = probe;
    c.scan_only = 1u;
    return new_driver(&b, &c);
}

/* Suchmodus gescheitert: Chip stromlos, Grund und Zahl der Einschaltbefehle wie erwartet */
static void scan_failed(bcm_err_t e, uint32_t ups, uint32_t scans)
{
    (void)run_until(BCM_ST_FAILED, 15000u);
    CHECK("S28", g_d.state == BCM_ST_FAILED && g_d.err == e && !g_s.powered && !g_s.radio);
    CHECK("S28", g_s.ups == ups && g_s.scans == scans && g_d.fail_step != 0u);
    violations("S28");
}

/* Suchmodus: Funk ein, einmal passiv suchen, Funk aus. Nie ein Join. */
static void s28_scan(void)
{
    static const uint32_t order[20] = { 263, 86, 110, 20, 263, 263, 262, 263, 263, 262, 263, 262, 162, 2, 162, 262, 49, 263, 3, 162 };
    uint32_t i, n;

    CHECK("S28", scan_begin("DE", 3, 1u) == -1 && scan_begin(k_none, 3, 0u) == BCM_INIT_COUNTRY);
    CHECK("S28", scan_begin("DE", 0, 0u) == BCM_INIT_TXPOWER && g_s.ops == 0u);

    for (i = 0; i < 4u; i++) {                          /* Regelfall, kein Netz, viele Netze, sofortige Ergebnisse */
        CHECK("S28", scan_begin("DE", 3, 0u) == 0);
        g_s.scan_nets = i == 1u ? 0u : i == 2u ? 40u : 5u;
        g_s.scan_fast = i == 3u;
        CHECK("S28", run_until(BCM_ST_READY, 9000) < 9000u && g_d.err == BCM_ERR_NONE && g_d.fail_step == 0u);
        CHECK("S28", g_s.requests == 20u && g_s.ups == 1u && g_s.scans == 1u && !g_s.radio && g_d.scan_run == 3u);
        for (n = 0; n < 20u; n++) CHECK("S28", g_s.trace[n].cmd == order[n]);
        CHECK("S28", strcmp(g_s.trace[17].name, "escan") == 0 && g_s.trace[17].data[51] == 1u && g_s.trace[17].data[60] == BCM_SCAN_DWELL_MS);
        for (n = 0; n < 17u; n++) CHECK("S28", g_s.evmask[n] == (n == 8u ? 0x20u : 0u));     /* nur Ereignis 69 */
        for (n = 0; n < 14u && i != 1u && i != 2u; n++) {
            CHECK("S28", g_d.scan_n[n] == (n == 1u || n == 3u || n == 6u || n == 8u || n == 11u));
        }
        CHECK("S28", i == 1u || i == 2u || (g_d.scan_rssi[1] == -40 && g_d.scan_rssi[11] == -44));
        if (i == 1u) for (n = 0; n < 15u; n++) CHECK("S28", g_d.scan_n[n] == 0u);
        if (i == 2u) CHECK("S28", g_d.scan_n[1] == 4u && g_d.scan_rssi[1] == -40);          /* das staerkste bleibt stehen */
        CHECK("S28", !has_secret(&g_d, sizeof g_d) && bcm_drv_join(&g_d, SSID, PSK) == -1);
        n = g_s.requests;
        run(6000);                                      /* danach Ruhe: keine zweite Suche, Funk bleibt aus */
        CHECK("S28", g_d.state == BCM_ST_READY && g_s.requests == n && g_s.ups == 1u && !g_s.radio);
        violations("S28");
    }

    for (i = 1; i <= 20u; i++) {                        /* jede Anfrage: Fehlerstatus oder keine Antwort */
        (void)scan_begin("DE", 3, 0u);
        g_s.bad_at = i;
        g_s.bad_status = 0xFFFFFFE9u;
        if (i == 10u) {                                 /* Land lesen darf wiederholt werden */
            CHECK("S28", run_until(BCM_ST_READY, 9000) < 9000u && g_s.requests == 21u);
        } else {
            scan_failed(BCM_ERR_CTRL_STATUS, i > 14u, i > 18u);
            CHECK("S28", g_d.ans_status == 0xFFFFFFE9u && g_d.fail_step == g_d.ans_step && g_s.requests == i);
        }
        (void)scan_begin("DE", 3, 0u);
        g_s.drop_at = i;
        g_s.drop_n = 1000u;
        scan_failed(BCM_ERR_CTRL_TIMEOUT, i > 14u, i > 18u);
        CHECK("S28", i == 1u || g_d.fail_step != g_d.ans_step);
    }

    for (i = 0; i < 9u; i++) {
        static const struct { bcm_err_t e; uint8_t ups, scans; } want[9] = {
            { BCM_ERR_RADIO, 0, 0 }, { BCM_ERR_RADIO, 1, 0 }, { BCM_ERR_TXPOWER, 1, 0 }, { BCM_ERR_SCAN, 1, 1 }, { BCM_ERR_SCAN, 1, 1 },
            { BCM_ERR_RADIO, 1, 1 }, { BCM_ERR_RADIO, 0, 0 }, { BCM_ERR_COUNTRY, 0, 0 }, { BCM_ERR_TXPOWER, 0, 0 }
        };

        (void)scan_begin("DE", 3, 0u);
        if (i == 0u) g_s.radio_at_boot = 1;
        if (i == 1u) g_s.up_ignored = 1;
        if (i == 2u) g_s.tx_reset_at_up = 1;
        if (i == 3u) g_s.scan_end = 4u;
        if (i == 4u) g_s.scan_silent = 1;
        if (i == 5u) g_s.down_ignored = 1;
        if (i == 6u) {                                  /* Funkzustand nur mit zwei Byte gemeldet */
            while (g_s.requests < 12u && g_d.state != BCM_ST_FAILED) {
                g_now++;
                chip_sim_time(&g_s, g_now);
                one_step();                             /* einzeln, damit Anfrage 13 noch nicht unterwegs ist */
            }
            g_s.short_answers = 2u;
            g_s.pad_zero = 1;
        }
        if (i == 7u) g_s.country_other = "US";
        if (i == 8u) g_s.tx_other = 13u;
        scan_failed(want[i].e, want[i].ups, want[i].scans);
        CHECK("S28", g_s.radio_ms <= (i == 4u ? 4100u : i == 3u || i == 5u ? 2100u : 100u));
        if (i == 3u) CHECK("S28", g_d.scan_status == 4u);
    }

    (void)scan_begin("DE", 3, 0u);                      /* Ende der Suche vor ihrem Beginn zaehlt nicht */
    while (g_s.ups == 0u && g_d.state != BCM_ST_FAILED) run(1);
    chip_sim_event(&g_s, 69u, 0u, 0u, 0u);
    CHECK("S28", run_until(BCM_ST_READY, 9000) < 9000u && g_s.scans == 1u && g_d.scan_n[11] == 1u);
    violations("S28");
    (void)scan_begin("DE", 3, 0u);                      /* Zaehler laeuft nicht ueber, unvollstaendige Meldung zaehlt nicht */
    g_s.scan_nets = 40u;
    while (g_d.scan_run != 2u && g_d.state != BCM_ST_FAILED) run(1);
    g_d.scan_n[13] = 254u;
    chip_sim_event(&g_s, 69u, 8u, 0u, 0u);
    CHECK("S28", run_until(BCM_ST_READY, 9000) < 9000u && g_d.scan_n[13] == 255u && g_d.scan_n[0] == 0u);
    for (i = 1, n = 0; i <= 12u; i++) n += g_d.scan_n[i];
    CHECK("S28", n == 37u);                             /* 3 der 40 Netze liegen auf Kanal 13 */
    violations("S28");

    (void)scan_begin("DE", 3, 0u);                      /* Meldung ohne Angaben zum Netz zaehlt auf keinem Kanal */
    g_s.scan_nets = 0u;
    g_s.scan_silent = 1;
    while (g_d.scan_run != 2u && g_d.state != BCM_ST_FAILED) run(1);
    chip_sim_event(&g_s, 69u, 8u, 0u, 0u);
    run(200);
    chip_sim_event(&g_s, 69u, 0u, 0u, 0u);
    CHECK("S28", run_until(BCM_ST_READY, 2000) < 2000u);
    for (i = 0; i < 15u; i++) CHECK("S28", g_d.scan_n[i] == 0u);
    violations("S28");

    fresh();                                            /* normaler Betrieb: Suchereignisse bleiben ohne Wirkung */
    CHECK("S28", connect_now(8000));
    g_s.evmask[8] |= 0x20u;
    chip_sim_event(&g_s, 69u, 4u, 0u, 0u);
    run(500);
    CHECK("S28", bcm_drv_is_up(&g_d) && g_d.scan_run == 0u && g_s.scans == 0u);
    violations("S28");
}

/* --- Netzbetrieb: MAC-Adresse, Nachfragen bei stiller Verbindung, Gruende --- */

static void s29_net(void)
{
    static const uint8_t lose[] = { 5, 6, 11, 12 };
    uint8_t  eth[60];
    uint32_t i, k, n;

    fresh();
    CHECK("S29", run_until(BCM_ST_READY, 6000) < 6000u && g_s.requests == 15u && strcmp(g_s.trace[14].name, "cur_etheraddr") == 0);
    CHECK("S29", g_d.mac_ok && memcmp(g_d.mac, g_s.mac, 6u) == 0 && connect_now(8000) && g_s.requests == 22u);
    run(29000);                                         /* still, aber noch unter der Frist; die Pegelabfragen zaehlen nicht als Lebenszeichen */
    CHECK("S29", g_d.checks == 0u && g_s.rssi_asked == 3u && g_s.requests == 25u);
    run(2000);
    CHECK("S29", g_d.checks == 1u && g_s.requests == 26u && g_s.trace[25].cmd == 162u && bcm_drv_is_up(&g_d));
    run(100000);
    CHECK("S29", g_d.checks == 4u && bcm_drv_is_up(&g_d));
    for (i = 0; i < 60u; i++) eth[i] = (uint8_t)(7u + i);
    for (i = 0, n = g_d.checks, g_eth_n = g_eth_bad = 0u; i < 60u; i++) {       /* Verkehr ersetzt die Nachfrage */
        CHECK("S29", chip_sim_eth(&g_s, eth, sizeof eth, 0u) == 0);
        run(1000);
    }
    CHECK("S29", g_d.checks == n && g_eth_n == 60u && g_eth_bad == 0u);
    bcm_drv_leave(&g_d);
    k = g_s.rssi_asked;
    run(100000);                                        /* ohne Verbindung wird nicht gefragt */
    CHECK("S29", g_d.checks == n && g_d.state == BCM_ST_READY && g_s.rssi_asked == k && g_s.requests == 22u + k + n + 1u);
    violations("S29");

    for (i = 0; i < 3u; i++) {                          /* Chip tot oder Funk heimlich aus: erkannt, danach neuer Start */
        fresh();
        CHECK("S29", connect_now(8000));
        if (i == 0u) g_s.hang = 1;
        if (i == 1u) g_s.radio = 0;
        if (i == 2u) { g_s.bad_cmd = 162u; g_s.bad_status = 1u; }
        run(29000);
        CHECK("S29", bcm_drv_is_up(&g_d) == (i != 0u));  /* den toten Chip bemerkt schon die Pegelabfrage */
        run(5500);
        CHECK("S29", g_d.state == BCM_ST_FAILED && !g_s.powered && bcm_drv_join_status(&g_d) == -1);
        CHECK("S29", g_d.err == (i == 0u ? BCM_ERR_CTRL_TIMEOUT : i == 1u ? BCM_ERR_RADIO : BCM_ERR_CTRL_STATUS));
        clear_faults();
        CHECK("S29", connect_now(8000) && g_s.boots == 2u && g_d.mac_ok);
        run(31000);
        CHECK("S29", bcm_drv_is_up(&g_d));
        violations("S29");
    }
    for (i = 0; i < 4u; i++) {                          /* ohne brauchbare MAC-Adresse kein Betrieb */
        fresh();
        if (i == 0u) memset(g_s.mac, 0, 6u);
        if (i == 1u) g_s.mac[0] |= 1u;
        if (i == 2u) g_s.short_answers = 4u;
        if (i == 3u) { g_s.bad_name = "cur_etheraddr"; g_s.bad_status = 1u; }
        (void)bcm_drv_join(&g_d, SSID, PSK);
        run(5000);
        CHECK("S29", g_d.state == BCM_ST_FAILED && g_d.err == (i == 3u ? BCM_ERR_CTRL_STATUS : BCM_ERR_MAC) && !g_d.mac_ok);
        CHECK("S29", !g_s.powered && g_s.requests == 15u && bcm_drv_join_status(&g_d) == -1 && !has_secret(&g_d, sizeof g_d));
        violations("S29");
    }
    for (i = 0; i < 5u; i++) {                          /* warum ein Join scheitert; der Chip bleibt an */
        static const bcm_join_err_t e[5] = { BCM_JOIN_NO_NET, BCM_JOIN_REFUSED, BCM_JOIN_KEY, BCM_JOIN_CHIP, BCM_JOIN_NONE };
        fresh();
        if (i == 0u) g_s.ap_ssid = "ANDERES";
        if (i == 1u) g_s.ap_status = 1u;
        if (i == 2u) g_s.ap_psk = "anderes-kennwort";
        if (i == 3u) { g_s.bad_cmd = 134u; g_s.bad_status = 1u; }
        if (i == 4u) g_s.ap_silent = 1;
        for (k = 0; k < 8u; k++) {                      /* auch oft: falsche Zugangsdaten sind kein Ausfall des Chips */
            CHECK("S29", bcm_drv_join(&g_d, SSID, PSK) == 0 && g_d.join_err == BCM_JOIN_NONE);
            run(3000);
            CHECK("S29", g_d.join_err == e[i] && bcm_drv_join_status(&g_d) == (i == 4u ? 1 : -1));
        }
        CHECK("S29", g_s.boots == 1u && g_d.fails == 0u && g_d.start_fails == 0u && g_d.state != BCM_ST_LOCKED);
        clear_faults();
        CHECK("S29", connect_now(8000) && g_d.join_err == BCM_JOIN_NONE && !has_secret(&g_d, sizeof g_d));
        violations("S29");
    }
    for (i = 0; i < sizeof lose; i++) {                 /* Access Point trennt: Ereignis und Link */
        fresh();
        CHECK("S29", connect_now(8000));
        chip_sim_lose(&g_s, lose[i], 7u);
        run(300);
        CHECK("S29", g_d.state == BCM_ST_READY && g_d.link_lost == 1u && g_d.join_err == BCM_JOIN_LOST && bcm_drv_join_status(&g_d) == -1);
        CHECK("S29", connect_now(8000) && g_d.join_err == BCM_JOIN_NONE && g_s.boots == 1u);
        g_s.lose_after = 2000u;                         /* und noch einmal, waehrend Daten laufen */
        g_s.lose_type = lose[i];
        for (k = 0; k < 4000u; k++) { (void)chip_sim_eth(&g_s, eth, sizeof eth, 0u); run(1); }
        CHECK("S29", g_d.link_lost == 2u && g_d.state == BCM_ST_READY);
        violations("S29");
    }
    fresh();                                            /* nach der Antwort auf das Kennwort steht es nirgends mehr */
    CHECK("S29", run_until(BCM_ST_READY, 6000) < 6000u && bcm_drv_join(&g_d, SSID, PSK) == 0);
    for (i = 0; i < 2000u && g_s.requests < 21u; i++) run(1);
    run(g_answer_ms + 1u);
    for (i = 0; i < 500u && g_d.ans_step < 21u && g_s.requests < 22u; i++) run(1);
    CHECK("S29", !has_secret(&g_d, sizeof g_d));
    g_net = 0u;                                         /* ohne Netzbetrieb bleibt alles wie frueher */
    fresh();
    CHECK("S29", connect_now(8000));
    run(120000);
    CHECK("S29", g_d.checks == 0u && g_s.requests == 21u && !g_d.mac_ok);
    g_net = 1u;
}

/* Ein langes Kennwort ueberragt den naechsten Befehl: Auch sein Ende darf nicht im Puffer bleiben */
static void s32_long_psk(void)
{
    static const char key[] = "0123456789-lang-lang-lang-lang-lang-lang-lang-lang-ENDSTUECK-01";
    const uint8_t    *b = (const uint8_t *)&g_d;
    uint32_t          i, found = 0;

    fresh();
    g_s.ap_psk = key;
    CHECK("S32", sizeof key == 64u && bcm_drv_join(&g_d, SSID, key) == 0);
    for (i = 0; i < 8000u && (g_s.requests == 0u || g_s.trace[g_s.requests - 1u].cmd != 26u); i++) run(1);      /* Netzname geht hinaus */
    CHECK("S32", i < 8000u && g_d.state == BCM_ST_JOINING);
    for (i = 0; i + 12u <= sizeof g_d; i++) {
        found += (uint32_t)(memcmp(b + i, key + 51, 12u) == 0);
    }
    CHECK("S32", found == 0u);
    CHECK("S32", run_until(BCM_ST_UP, 8000) < 8000u);
    violations("S32");
}

/* Ein Netz, das nie antwortet: Die eigenen Rahmen duerfen das Guthaben fuer Steuerbefehle nicht aufbrauchen */
static void s31_silent_net(void)
{
    uint8_t  eth[60] = { 0 };
    uint32_t i, sent = 0, blocked = 0;
    int      rc;

    fresh();
    CHECK("S31", connect_now(8000));
    g_s.on_eth = swallow;
    for (i = 0; i < 100000u; i++) {
        rc = bcm_drv_send(&g_d, eth, sizeof eth);
        CHECK("S31", rc == 0 || rc == BCM_E_CREDIT);
        if (rc == 0) sent++; else blocked++;
        run(1);
    }
    CHECK("S31", sent == g_s.data_frames && sent > 300u && blocked > 0u && bcm_drv_is_up(&g_d) && g_s.boots == 1u);
    CHECK("S31", g_d.checks >= 90u && g_d.checks <= 101u && g_d.resends == 0u);          /* rund einmal je Sekunde */
    run(5000);                                          /* nichts wartet mehr: hoechstens noch eine Nachfrage, dann wieder Ruhe */
    i = g_d.checks;
    run(20000);
    CHECK("S31", g_d.checks == i && bcm_drv_is_up(&g_d));
    violations("S31");
}

/* Sperre im Netzbetrieb, mit dem Automaten davor */
static void s30_net_lock(void)
{
    uint32_t i, t;

    fresh();                                            /* Chip nennt nie eine MAC-Adresse: gescheiterte Starts */
    memset(g_s.mac, 0, 6u);
    for (i = 0; i < BCM_LOCK_STARTS; i++) {
        (void)bcm_drv_join(&g_d, SSID, PSK);
        run(5000);
    }
    CHECK("S30", g_d.err == BCM_ERR_MAC);
    locked_stays("S30", BCM_LOCK_START);
    g_s.mac[0] = 2u;
    unlock_works("S30");

    chain_begin();                                      /* Chip haengt immer wieder: der Automat startet neu, bis die Sperre greift */
    for (i = 0; i < BCM_LOCK_FAILS; i++) {
        t = chain_until(WIFI_ST_CONNECTED, 70000);
        CHECK("S30", t < 70000u && g_d.fails == i);
        g_s.hang = 1;
        t = chain_until(WIFI_ST_BACKOFF, 40000);
        CHECK("S30", t < 16000u && g_d.err == BCM_ERR_CTRL_TIMEOUT);     /* Pegelabfrage spaetestens nach 10 s */
        g_s.hang = 0;
    }
    CHECK("S30", g_d.state == BCM_ST_LOCKED && g_d.lock == BCM_LOCK_UNSTABLE && g_s.power_ups == BCM_LOCK_FAILS);
    CHECK("S30", chain_unlock() && chain_until(WIFI_ST_CONNECTED, 70000) < 70000u);
    violations("S30");

    chain_begin();                                      /* stille, aber gesunde Verbindung: die Nachfragen belegen den stabilen Betrieb */
    CHECK("S30", chain_until(WIFI_ST_CONNECTED, 15000) < 15000u);
    run_failure();
    CHECK("S30", g_d.fails == 1u && chain_until(WIFI_ST_BACKOFF, 2000) < 2000u && chain_until(WIFI_ST_CONNECTED, 15000) < 15000u);
    (void)chain_until(WIFI_ST_BACKOFF, 640000);
    CHECK("S30", g_w.state == WIFI_ST_CONNECTED && g_d.fails == 0u && g_d.checks >= 19u);
    violations("S30");
}

/* Ein Schritt, danach laeuft die Uhr um die Zeit vor, die gescheiterte Lesezugriffe verbraucht haben */
static void rec_run(uint32_t ms, const uint8_t *eth, uint32_t *held)
{
    uint32_t i;

    while (ms-- != 0u) {
        g_now++;
        chip_sim_time(&g_s, g_now);
        for (i = 0; i < 4u; i++) {
            one_step();
            g_now += g_s.lag;
            g_s.lag = 0u;
            chip_sim_time(&g_s, g_now);
            if (eth != NULL) {                          /* Sendelast: nach jedem Schritt ein Rahmen, wie von lwIP */
                uint32_t ops = g_s.ops;
                int      waiting = g_d.rec_wait != 0u || g_d.flush != 0u;
                int      rc = bcm_drv_send(&g_d, eth, 100);

                if (waiting) {
                    CHECK("S33", rc == BCM_E_CREDIT && g_s.ops == ops);
                    (*held)++;
                }
            }
        }
    }
}

static void rec_begin(int stall)
{
    fresh();
    CHECK("S33", connect_now(5000));
    run(20);
    g_s.stall = stall;
    g_s.stall_ms = 50u;                                 /* Frist der Daten auf dem Board */
}

/* Aussetzer beim Lesen eines Statusregisters, wie am Board gemessen: abbrechen, warten, wiederholen */
static void s33_recovery(void)
{
    uint8_t  eth[100];
    uint32_t i, held = 0u, acks, ups;

    for (i = 0; i < sizeof eth; i++) {
        eth[i] = (uint8_t)i;
    }
    for (i = 0; i < 2u; i++) {                          /* ohne und mit Sendelast */
        rec_begin(1);
        rec_run(400, i != 0u ? eth : NULL, &held);
        CHECK("S33", bcm_drv_is_up(&g_d) && g_s.power_ups == 1u && g_d.fail_total == 0u && g_d.fails == 0u);
        CHECK("S33", g_s.stall_reads == 1u && g_s.aborts1 == 1u && g_d.rec_ok[0] == 1u && g_d.rec_ok[1] == 0u);
        CHECK("S33", g_d.rec_fail == 0u && g_d.rec_abort_fail == 0u && g_d.rec_reg == 1u);
        CHECK("S33", g_d.rec_ready == 6u && (g_d.rec_clock & 0x80u) != 0u && g_d.rec_clock < 256u);
        CHECK("S33", g_s.quiet_min >= BCM_REC_WAIT_MS && g_s.quiet_min < 10u);
        violations("S33 Aussetzer");
    }
    CHECK("S33", held >= 8u && g_s.data_frames > 50u);

    rec_begin(2);                                       /* erst das neue Fenster hilft */
    rec_run(400, NULL, &held);
    CHECK("S33", bcm_drv_is_up(&g_d) && g_s.power_ups == 1u && g_s.stall_reads == 2u && g_s.aborts1 == 2u);
    CHECK("S33", g_d.rec_ok[0] == 0u && g_d.rec_ok[1] == 1u && g_d.fail_total == 0u && g_s.quiet_min >= BCM_REC_WAIT_MS);
    violations("S33 Fenster");

    rec_begin(3);                                       /* nichts hilft: begrenzt wiederholen, dann neu starten */
    rec_run(400, eth, &held);
    CHECK("S33", g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_BUS && g_d.fail_total == 1u && g_d.fails == 1u);
    CHECK("S33", g_s.stall_reads == 1u + BCM_REC_TRIES && g_s.aborts1 == BCM_REC_TRIES && g_d.rec_fail == 1u && g_d.rec_ok[0] + g_d.rec_ok[1] == 0u);
    g_s.stall = 0;
    CHECK("S33", connect_now(8000) && g_d.rec_fail == 1u && g_s.power_ups == 2u);
    violations("S33 toter Chip");

    rec_begin(1);                                       /* Nachricht der Chip-Firmware: geht beim Aussetzer nicht verloren */
    acks = g_s.mail_acks;
    ups = g_d.mail_n;
    g_s.stall_reg = 0x1800204Cu;
    g_s.intstatus |= 0x80u;
    rec_run(400, NULL, &held);
    CHECK("S33", bcm_drv_is_up(&g_d) && g_s.stall_reads == 1u && g_d.rec_reg == 2u && g_d.rec_ok[0] == 1u);
    CHECK("S33", g_d.mail_n == ups + 1u && g_d.mail == 0x00040008u && g_s.mail_acks == acks + 1u && g_d.mail_due == 0u);
    violations("S33 Nachricht");

    rec_begin(1);                                       /* Abbruchbefehl scheitert: gezaehlt, trotzdem wiederholt */
    g_s.abort_refused = 1;
    rec_run(400, NULL, &held);
    CHECK("S33", bcm_drv_is_up(&g_d) && g_d.rec_abort_fail == 1u && g_d.rec_ok[0] == 1u && g_s.quiet_min >= BCM_REC_WAIT_MS);
    violations("S33 Abbruch");

    rec_begin(1);                                       /* Steuerbefehl in der Ruhezeit: wartet und geht danach hinaus */
    for (i = 0; i < 1000u && g_d.rec_wait == 0u; i++) {
        rec_run(1, NULL, &held);
    }
    CHECK("S33", g_d.rec_wait != 0u && bcm_drv_join(&g_d, SSID, PSK) == 0);
    rec_run(3000, NULL, &held);
    CHECK("S33", bcm_drv_is_up(&g_d) && g_s.power_ups == 1u && g_d.rec_ok[0] == 1u && g_s.quiet_min >= BCM_REC_WAIT_MS);
    violations("S33 Befehl");

    rec_begin(0);                                       /* einzelne Aussetzer mit guten Abfragen dazwischen: nie eine Sperre */
    for (i = 0; i < 40u; i++) {
        g_s.stall = 1;
        rec_run(350, NULL, &held);
    }
    CHECK("S33", bcm_drv_is_up(&g_d) && g_d.rec_ok[0] == 40u && g_d.fail_total == 0u && g_s.power_ups == 1u);

    rec_begin(0);                                       /* jede Abfrage setzt aus: nach BCM_REC_ROW_MAX Neustart */
    for (i = 0; i < 60000u && g_d.state == BCM_ST_UP; i++) {
        if (g_d.rec_wait == 0u) {
            g_s.stall = 1;
        }
        rec_run(1, NULL, &held);
    }
    CHECK("S33", g_d.state == BCM_ST_FAILED && g_d.rec_ok[0] == BCM_REC_ROW_MAX && g_d.rec_fail == 1u);

    rec_begin(1);                                       /* Ausschalten beendet die Erholung sofort */
    for (i = 0; i < 1000u && g_d.rec_wait == 0u; i++) {
        rec_run(1, NULL, &held);
    }
    CHECK("S33", g_d.rec_wait != 0u);
    bcm_drv_off(&g_d);
    i = g_s.ops;
    rec_run(200, NULL, &held);
    CHECK("S33", g_d.state == BCM_ST_OFF && g_s.ops == i && g_d.rec_wait == 0u && g_d.rec_tries == 0u);
    CHECK("S33", connect_now(8000) && g_d.fail_total == 0u);
    violations("S33 Aus");

    for (i = 0; i < 120u; i++) {                        /* Ueberlauf der Uhr waehrend der Erholung */
        fresh();
        g_now = 0xFFFFFFFFu - 1500u - i;
        chip_sim_time(&g_s, g_now);
        CHECK("S33", connect_now(5000));
        while (g_now >= 0x80000000u && g_now < 0xFFFFFFFFu - i) {
            run(1);
        }
        g_s.stall = 1;
        g_s.stall_ms = 50u;
        rec_run(300, NULL, &held);
        CHECK("S33", bcm_drv_is_up(&g_d) && g_d.rec_ok[0] == 1u && g_s.quiet_min >= BCM_REC_WAIT_MS && g_s.quiet_min < 10u);
    }
}

/* Gescheiterter Empfang: abbrechen, warten bis der Chip den Rahmen verworfen hat, dann Status, dann weiter */
static void s34_rx_fail(void)
{
    uint8_t  eth[100];
    uint32_t i, held = 0u, n;

    for (i = 0; i < sizeof eth; i++) {
        eth[i] = (uint8_t)i;
    }
    rec_begin(0);                                       /* ohne Verkehr: nachsehen nur einmal je BCM_LOOK_MS */
    n = g_s.empty_reads;
    i = g_d.rx_n[2];
    rec_run(20000, NULL, &held);
    CHECK("S34", g_s.empty_reads - n >= 18u && g_s.empty_reads - n <= 22u && g_d.rx_n[2] - i >= 18u && bcm_drv_is_up(&g_d));

    for (i = 0; i < 3u; i++) {                          /* ein Lesen scheitert: ohne Verkehr, mit Sendelast, langsames Verwerfen */
        rec_begin(0);
        g_s.rx_stall = 1u;
        g_s.flush_polls = i == 2u ? 30u : 2u;
        n = g_eth_n;
        rec_run(3000, i == 1u ? eth : NULL, &held);
        CHECK("S34", bcm_drv_is_up(&g_d) && g_s.power_ups == 1u && g_d.fail_total == 0u && g_s.rx_stall == 0u);
        CHECK("S34", g_d.rx_f[0] + g_d.rx_f[1] + g_d.rx_f[2] == 1u && g_d.flush_ok == 1u && g_d.flush_open == 0u && g_s.stall == 0);
        CHECK("S34", i != 1u || g_eth_n > n + 100u);    /* der Verkehr geht weiter */
        violations("S34 Empfang");
    }

    rec_begin(0);                                       /* gemeldeter Rahmen: der Anlass wird richtig gezaehlt */
    n = g_d.rx_n[0];
    g_s.rx_stall = 1u;
    CHECK("S34", chip_sim_eth(&g_s, eth, sizeof eth, 0u) == 0);
    rec_run(300, NULL, &held);
    CHECK("S34", g_d.rx_f[0] == 1u && g_d.rx_f[2] == 0u && g_d.rx_n[0] == n + 1u && (g_d.rx_f_st & 0x40u) != 0u && bcm_drv_is_up(&g_d));

    rec_begin(0);                                       /* Rahmen ohne Meldung: wird trotzdem bald gefunden */
    n = g_eth_n;
    CHECK("S34", chip_sim_eth(&g_s, eth, sizeof eth, 0u) == 0);
    chip_sim_time(&g_s, g_now);
    g_s.intstatus = 0u;
    rec_run(BCM_LOOK_MS + BCM_POLL_MS + 20u, NULL, &held);
    CHECK("S34", g_eth_n == n + 1u && g_d.rx_found == 1u);

    rec_begin(0);                                       /* der Chip verwirft nie: begrenzt warten, dann Neustart statt Stillstand */
    g_s.rx_stall = 1u;
    g_s.flush_polls = 0xFFFFFFFFu;
    rec_run(3000, NULL, &held);
    CHECK("S34", g_d.flush_open == 1u && g_d.flush_ok == 0u && g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_BUS);
    g_s.flush_polls = g_s.flush_left = 0u;
    g_s.stall = 0;
    CHECK("S34", connect_now(8000) && g_d.flush == 0u);

    rec_begin(0);                                       /* Ausschalten beim Aufraeumen */
    g_s.rx_stall = 1u;
    g_s.flush_polls = 0xFFFFFFFFu;
    for (i = 0; i < 3000u && g_d.flush == 0u; i++) {
        rec_run(1, NULL, &held);
    }
    CHECK("S34", g_d.flush != 0u);
    bcm_drv_off(&g_d);
    n = g_s.ops;
    rec_run(100, NULL, &held);
    CHECK("S34", g_d.state == BCM_ST_OFF && g_s.ops == n && g_d.flush == 0u);
}

/* --- Was der Chip vor seinem Reset hinterlassen hat --- */

#define DS 0x30000u             /* Datenblock */
#define DC 0x31000u             /* Konsole */
#define DB 0x32010u             /* Protokoll, liegt quer zu den Bloecken */
#define DT 0x33030u             /* Absturzwerte */
#define DE 0x34020u             /* verletzte Annahme */

static void ram32(uint32_t a, uint32_t v)
{
    uint32_t i;

    for (i = 0; i < 4u; i++) g_s.ram[a + i] = (uint8_t)(v >> (8u * i));
}

static void left_behind(uint32_t flags, uint32_t base, uint32_t size, uint32_t idx)
{
    uint32_t i;

    fresh();
    CHECK("S35", connect_now(8000));
    ram32(SIM_RAM - 4u, DS);
    ram32(DS, flags); ram32(DS + 4u, DT); ram32(DS + 8u, DE); ram32(DS + 12u, 0u); ram32(DS + 16u, 4711u); ram32(DS + 20u, DC);
    ram32(DC + 8u, base); ram32(DC + 12u, size); ram32(DC + 16u, idx);
    for (i = 0; i < 20u; i++) ram32(DT + 4u * i, 0x100u + i);
    memset(g_s.ram + DE, 0, 64u);
    memcpy(g_s.ram + DE, "a->b\x01 != 0", 11u);
}

static void break_down(void)                            /* Register nicht mehr lesbar, bis zum Ausfall */
{
    g_s.stall = 3;
    CHECK("S35", run_until(BCM_ST_FAILED, 3000) < 3000u && g_d.post != 0u && g_s.powered);
}

static int dumped(uint8_t st)
{
    uint32_t t;

    break_down();
    for (t = 0; t < 400u && g_d.post != 0u; t++) run(1);
    return t < 400u && g_d.dump.fresh == 1u && g_d.dump.st == st && !g_s.powered && g_s.violations == 0u && g_s.resets == 1u &&
           g_d.state == BCM_ST_FAILED && g_d.err == BCM_ERR_BUS && g_d.fail_total == 1u && g_d.fails == 1u && g_d.starts == 1u;
}

static void s35_dump(void)
{
    static const uint32_t bad[] = { 0u, 3u, DS + 2u, SIM_RAM - 4u, SIM_RAM, 0xFFFFFFFCu, 0xFF3F00C0u };
    static const uint32_t bad_log[][3] = { { DB, 0u, 0u }, { DB, 63u, 0u }, { 0u, 1024u, 0u }, { SIM_RAM - 64u, 1024u, 0u }, { 0xFFFFFF00u, 1024u, 0u },
                                           { DB, 0xFFFFFFFFu, 0u }, { DB, 1024u, 1025u } };
    const bcm_dump_t *u = &g_d.dump;
    uint32_t i, k, begin, end, good, ready;

    left_behind(3u, DB, 2048u, 100u);                   /* Umlauf: das Ende zaehlt, aeltestes Zeichen zuerst */
    CHECK("S35", u->st == 0u && u->fresh == 0u);
    for (i = 0; i < 2048u; i++) g_s.ram[DB + i] = (uint8_t)('0' + i % 71u);
    CHECK("S35", dumped(2u) && u->n == BCM_DUMP_LOG && u->text[BCM_DUMP_LOG] == '\0' && u->sh[4] == 4711u && u->trap[0] == 0u && u->expr[0] == '\0');
    for (i = good = 0; i < BCM_DUMP_LOG; i++) good += (uint32_t)(u->text[i] == (char)('0' + (100u + 2048u - BCM_DUMP_LOG + i) % 2048u % 71u));
    CHECK("S35", good == BCM_DUMP_LOG);
    CHECK("S35", connect_now(8000) && u->st == 2u && g_s.power_ups == 2u && g_s.violations == 0u);   /* danach geht es wie gewohnt weiter */

    left_behind(3u, DB, 100u, 100u);                    /* kleiner Puffer, Schreibstelle am Ende, halb leer */
    memset(g_s.ram + DB, 0, 100u);
    memcpy(g_s.ram + DB, "eins\r\nzw\x07i\xFF\n", 13u);
    CHECK("S35", dumped(2u) && strcmp(u->text, "eins\nzw.i.\n") == 0 && u->n == 11u);

    left_behind(0x403u, DB, 0u, 0u);                    /* Absturz */
    CHECK("S35", dumped(2u) && u->trap[0] == 0x100u && u->trap[17] == 0x111u && u->trap[19] == 0x113u && u->expr[0] == '\0' && u->n == 0u);
    left_behind(0x203u, DB, 0u, 0u);                    /* verletzte Annahme */
    CHECK("S35", dumped(2u) && strcmp(u->expr, "a->b. != 0") == 0 && u->trap[0] == 0u);
    left_behind(0x603u, DB, 0u, 0u);
    ram32(DS + 4u, SIM_RAM - 76u); ram32(DS + 8u, 0xFFFFFFF0u);       /* Zeiger ins Leere */
    CHECK("S35", dumped(2u) && u->trap[0] == 0u && u->expr[0] == '\0');

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        left_behind(3u, DB, 100u, 0u);
        ram32(SIM_RAM - 4u, bad[i]);
        CHECK("S35", dumped(1u) && u->ptr == bad[i] && u->n == 0u);
    }
    left_behind(4u, DB, 100u, 0u); CHECK("S35", dumped(1u) && u->n == 0u);           /* unbekannte Fassung */
    left_behind(0x10003u, DB, 100u, 0u); CHECK("S35", dumped(1u) && u->n == 0u);
    for (i = 0; i < sizeof bad_log / sizeof bad_log[0]; i++) {
        left_behind(3u, bad_log[i][0], bad_log[i][1], bad_log[i][2]);
        CHECK("S35", dumped(2u) && u->n == 0u && u->log[1] == 0u);
    }
    left_behind(3u, DB, 100u, 0u); ram32(DS + 20u, 0xFFFFFFF8u); CHECK("S35", dumped(2u) && u->n == 0u);

    left_behind(3u, DB, 100u, 0u); g_s.res_dead = 1;    /* innerer Bus bleibt tot */
    CHECK("S35", dumped(4u) && u->step != 0u && u->n == 0u);
    g_s.res_dead = 0; g_s.stall = 0;
    CHECK("S35", connect_now(8000));
    left_behind(3u, DB, 100u, 0u); break_down();        /* Karte meldet sich nicht: Frist */
    g_s.card_silent = 1; k = g_now;
    while (g_d.post != 0u && g_now - k < 1000u) run(1);
    CHECK("S35", g_now - k >= BCM_POST_MS && g_now - k <= BCM_POST_MS + 5u && u->st == 4u && !g_s.powered && g_s.violations == 0u);
    left_behind(3u, DB, 100u, 0u); break_down(); run(20);                    /* Ausschalten und neuer Join brechen es ab */
    bcm_drv_off(&g_d); end = g_s.ops; run(500);
    CHECK("S35", !g_s.powered && g_s.ops == end && g_d.state == BCM_ST_OFF && u->fresh == 0u);
    left_behind(3u, DB, 100u, 0u); break_down(); run(20);
    CHECK("S35", connect_now(8000) && u->fresh == 0u && g_s.violations == 0u);

    left_behind(0x603u, DB, 1024u, 7u); break_down();   /* Busfehler an jeder Stelle: Chip aus, danach neuer Start */
    begin = g_s.ops;
    while (g_d.post != 0u) run(1);
    end = g_s.ops;
    for (k = begin + 1u, ready = good = 0; k <= end; k++) {
        left_behind(0x603u, DB, 1024u, 7u); break_down();
        g_s.bus_fail_at = g_s.ops + k - begin;
        g_s.bus_fail_n = 1u;
        for (i = 0; i < 400u && g_d.post != 0u; i++) run(1);
        good += (uint32_t)(g_d.dump.fresh == 1u && g_d.dump.st >= 3u && !g_s.powered && g_d.fail_total == 1u);
        ready += (uint32_t)(connect_now(8000) && g_s.violations == 0u);
    }
    printf("  Auslesen nach dem Ausfall: %lu Zugriffe, %lu Fehlerstellen sauber beendet\n", (unsigned long)(end - begin), (unsigned long)good);
    CHECK("S35", end - begin >= 50u && good == end - begin && ready == good);

    left_behind(0x403u, DB, 1024u, 7u);                 /* ohne Netzbetrieb bleibt der Ablauf, wie er war */
    g_d.cfg.net = 0u;
    g_s.bus_fail_at = g_s.ops + 1u; g_s.bus_fail_n = 1000u;
    CHECK("S35", run_until(BCM_ST_FAILED, 20000) < 20000u && g_d.post == 0u && !g_s.powered && g_d.dump.st == 0u && g_s.resets == 0u);
}

int main(void)
{
    uint32_t i;

    for (i = 0; i < FW_LEN; i++) {
        g_fw[i] = (uint8_t)rnd();
    }
    for (i = 0; i < NV_LEN; i++) {
        g_nv[i] = (uint8_t)rnd();
    }
#ifdef EDGE_ONLY_REC                                     /* Gegenprobe: nur Erholung und Sendeleistung */
    g_net = 1u;
    s31_tx_running();
    s36_rssi();
    s33_recovery();
    s34_rx_fail();
    s35_dump();
    printf("bcm_drv: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail != 0;
#endif
    for (g_cores_running = 1; g_cores_running >= 0; g_cores_running--) {
        s01_boot();
        s02_options();
        s05_boot_bus_sweep();
    }
    g_cores_running = 0;
    s03_boot_faults();
    s04_images();
    s06_join();
    s07_rejected();
    s08_silent_ap();
    s09_interrupted_join();
    s10_lost_answers();
    s11_bad_status();
    s12_link_loss();
    s13_no_irq();
    s14_bad_frames();
    s15_credit();
    s16_run_bus_sweep();
    s17_time_wrap_and_off();
    s18_chain();
    s19_random();
    s20_measured();
    s21_start_lock();
    s22_unstable_lock();
    s23_first_frame();
    s24_probe();
    s25_probe_measured();
    s26_country();
    s27_tx_power();
    s28_scan();
    g_net = 1u;
    s05_boot_bus_sweep();
    s06_join();
    s12_link_loss();
    s16_run_bus_sweep();
    s18_chain();
    s21_start_lock();
    s22_unstable_lock();
    s29_net();
    s30_net_lock();
    s31_silent_net();
    s32_long_psk();
    s33_recovery();
    s34_rx_fail();
    s35_dump();
    s15_credit();
    g_net = 0u;
    g_answer_ms = 3u;                                   /* Gegenfall: der Treiber muss auf jede Antwort warten */
    s01_boot();
    s02_options();
    s05_boot_bus_sweep();
    s06_join();
    s09_interrupted_join();
    s10_lost_answers();
    s11_bad_status();
    s12_link_loss();
    s13_no_irq();
    s15_credit();
    s16_run_bus_sweep();
    s18_chain();
    s24_probe();
    s26_country();
    s27_tx_power();
    s28_scan();
    g_net = 1u;
    s18_chain();
    s29_net();
    s30_net_lock();
    s31_tx_running();
    s36_rssi();
    printf("  Buszugriffe je Schritt: hoechstens %lu (Grenze %u)\n", (unsigned long)g_max_ops, BCM_STEP_BUS_MAX);
    CHECK("Schrittgrenze", g_max_ops <= BCM_STEP_BUS_MAX);
    printf("bcm_drv: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail != 0;
}
