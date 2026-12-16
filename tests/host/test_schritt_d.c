/*
 * test_schritt_d.c - Ablauf des Board-Testprogramms tests/board/fw_upload/schritt_d.c (mit dem echten Treiber
 * bcm_drv.c) gegen den simulierten Chip. Statt Firmware und NVRAM dienen Zufallsbytes gleicher Laenge.
 * Antworten der Firmware sind im Simulator eine Annahme. SDIO-Host, FIFO und Takt sind nicht nachgebildet.
 */
#define SCHRITT_D_HOST
#include "../board/fw_upload/schritt_d.c"

/* Mit Sanitizern nur jede 23. Fehlerstelle, mit -O2 jede dritte (der Start hat ueber 1000 Buszugriffe) */
#ifndef STEP
#ifdef __SANITIZE_ADDRESS__
#define STEP 23u
#else
#define STEP 3u
#endif
#endif

static int t_fail, t_pass;
#define CHECK(n, c) do { if (c) t_pass++; else { t_fail++; printf("FAIL %s: %s (Zeile %d)\n", n, #c, __LINE__); } } while (0)

static void want(const void *p, uint32_t len, uint8_t *out)
{
    static const uint8_t none[32] = { 0 };
    sha_t    s;
    uint32_t i;

    sha_begin(&s);
    sha_add(&s, p, len);
    (void)sha_is(&s, none);
    for (i = 0; i < 32u; i++) out[i] = (uint8_t)(s.h[i / 4u] >> (24u - 8u * (i & 3u)));
}
static void begin(void)
{
    chip_sim_init(&g_sim);
    g_sim.fw = (const uint8_t *)g_blob;
    g_sim.fw_len = FW_LEN;
    g_sim.nvram = (const uint8_t *)g_nv;
    g_sim.nvram_len = NV_LEN;
    g_cyc = g_out_n = g_big = g_pass = g_fail = g_reads = g_flip_read = 0u;
    g_stuck_window = g_short_big = 0;
    chip_sim_time(&g_sim, 1000u);
}
static int says(const char *s) { return strstr(g_out, s) != NULL; }
/* Fuehrt den Ablauf aus. Grenzen, die in jedem Fall gelten: nur die drei Lesebefehle, kein Funk, ein Start, Chip aus. */
static void go(void)
{
    uint32_t i;

    run();
    g_out[g_out_n] = '\0';
    for (i = 0; i < g_sim.trace_n; i++) {
        CHECK("Grenzen", !g_sim.trace[i].set && (g_sim.trace[i].cmd == 162u || strcmp(g_sim.trace[i].name, "ver") == 0 ||
                                                  strcmp(g_sim.trace[i].name, "cur_etheraddr") == 0));
    }
    CHECK("Grenzen", g_sim.requests <= QUERY_MAX && g_sim.data_frames == 0u && (g_sim.radio_at_boot || !g_sim.radio));
    CHECK("Grenzen", g_sim.power_ups <= 1u && g_d.uploads <= 1u && !g_sim.powered && g_blocked == 0u);
}

/* Sperre vor dem Bus: Rahmen mit dem Codec des Treibers bauen und einzeln anbieten */
static int offer(uint32_t cmd_no, const char *name, int set)
{
    static uint8_t b[256];
    bcm_link_t     l = { 0, 8, 0, 0 };
    bcm_request_t  r;
    uint8_t        data[64] = { 0 };
    int            n;

    memset(&r, 0, sizeof r);
    r.cmd = cmd_no;
    r.name = name;
    r.set = (uint8_t)set;
    r.data = data;
    r.data_len = 4u;
    memset(b, 0, sizeof b);
    n = bcm_build_control(&l, &r, b, sizeof b);
    return n > 0 ? query_ok(b, 64u) : -1;
}

int main(int argc, char **argv)
{
    static const char mac_nv[] = "macaddr=02:00:00:43:36:2a";
    uint32_t i, n;

    (void)argv;
    g_seed = 0x43362u;
    for (i = 0; i < FW_LEN / 4u; i++) g_blob[i] = rnd();
    for (i = 0; i < sizeof g_nv / 4u; i++) g_nv[i] = rnd();
    ((uint8_t *)g_nv)[99] = 0u;
    memcpy((uint8_t *)g_nv + 100, mac_nv, sizeof mac_nv);
    want(g_blob, FW_LEN, g_want);
    want(g_nv, NV_LEN, g_want_nv);

    begin(); go();                                      /* gesunder Chip */
    if (argc > 1) printf("%s", g_out);
    CHECK("gut", g_fail == 0u && g_pass == 10u && g_sim.boots == 1u && g_sim.violations == 0u);
    CHECK("gut", g_sim.requests == 3u && g_queries == 3u && says("Version: simulierte Firmware 1.0\r\n"));
    CHECK("gut", says("MAC-Adresse: 02:00:00:**:**:**, gleich dem NVRAM-Eintrag") && !says("43:36") && says("Funk an: 0"));
    n = g_sim.ops;

    begin(); g_sim.shared = 0x214ECu; g_sim.shared_flags = 1u; go();
    CHECK("Zustand", g_fail == 0u && says("kein Absturz gemeldet"));
    begin(); g_sim.mac[5] ^= 1u; go();
    CHECK("andere MAC", g_fail == 0u && says("anders als im NVRAM"));
    begin(); memset(g_sim.mac, 0, 6u); go();
    CHECK("MAC null", g_fail == 1u && says("FEHLT MAC-Adresse"));
    begin(); g_sim.mac[0] = 0x01u; go();
    CHECK("MAC Gruppe", g_fail == 1u && says("FEHLT MAC-Adresse"));
    begin(); g_sim.radio_at_boot = 1; go();
    CHECK("Funk an", g_fail == 1u && says("FEHLT Funk ist aus"));

    /* Falsche Dateien im STM32: der Chip wird nicht angefasst */
    g_blob[5] ^= 1u; begin(); go(); g_blob[5] ^= 1u;
    CHECK("falsche Firmware", g_fail == 1u && says("FEHLT Firmware, Pruefsumme") && g_sim.power_ups == 0u);
    g_nv[5] ^= 1u; begin(); go(); g_nv[5] ^= 1u;
    CHECK("falsches NVRAM", g_fail == 1u && says("FEHLT NVRAM, Pruefsumme") && g_sim.power_ups == 0u);

    for (i = 0; i < 8u; i++) {                          /* Start scheitert: keine Abfrage gesendet, Chip aus */
        static const uint32_t err[8] = { BCM_ERR_ENUM, BCM_ERR_FN1, BCM_ERR_ALP, BCM_ERR_CHIP, BCM_ERR_CORE, BCM_ERR_FN2, BCM_ERR_HT, BCM_ERR_VERIFY };
        begin();
        switch (i) {
        case 0: g_sim.no_card = 1; break;
        case 1: g_sim.no_fn1 = 1; break;
        case 2: g_sim.no_alp = 1; break;
        case 3: g_sim.wrong_chip = 1; break;
        case 4: g_sim.arm_dead = 1; break;
        case 5: g_sim.no_fn2 = 1; break;
        case 6: g_sim.no_ht = 1; break;
        default: g_sim.corrupt_ram_write = 50; break;
        }
        go();
        CHECK("Startfehler", g_fail >= 1u && g_d.err == (bcm_err_t)err[i] && g_sim.requests == 0u && says("FEHLT Firmware geladen") && !says("[3]"));
    }
    for (i = 1; i <= 109u; i += STEP) {                 /* gekipptes Bit in Firmware, NVRAM oder Laengenwort */
        begin(); g_sim.corrupt_ram_write = (int)i; go();
        CHECK("Bitfehler", g_fail >= 1u && g_sim.boots == 0u && g_sim.requests == 0u);
    }
    for (i = 1; i <= 3u; i++) {
        begin(); g_sim.drop_at = i; g_sim.drop_n = 1u; go();
        CHECK("Antwort verloren", g_fail == 0u && says("davon wiederholt 1") && g_sim.requests == 4u);
        begin(); g_sim.drop_at = i; g_sim.drop_n = 1000u; go();
        CHECK("keine Antwort", g_fail == 1u && says("FEHLT drei Abfragen") && g_sim.requests == i + 1u);
    }
    begin(); g_sim.hang = 1; go();
    CHECK("stummer Chip", g_fail >= 1u && g_sim.requests == 0u && says("FEHLT drei Abfragen"));

    /* Ein Busfehler an jeder Stelle: nie ein zweiter Start, immer als Fehler gemeldet. Ausnahme ist die reine
     * Anzeige in show_state() vor dem Abschalten. */
    for (i = 1; i <= n; i += STEP) {
        begin(); g_sim.bus_fail_at = i; g_sim.bus_fail_n = 1u; go();
        CHECK("Busfehler", g_fail >= 1u || says("Zustand: rc=0x00000002"));
    }
    begin(); g_sim.bus_fail_at = n / 2u; g_sim.bus_fail_n = 100000u; go();
    CHECK("Bus tot", g_fail >= 1u && g_sim.requests == 0u);

    /* Sperre vor dem Bus */
    CHECK("Sperre", offer(262u, "ver", 0) == 1 && offer(262u, "cur_etheraddr", 0) == 1 && offer(162u, NULL, 0) == 1);
    CHECK("Sperre", offer(263u, "cur_etheraddr", 1) == 0 && offer(263u, "ver", 1) == 0 && offer(162u, NULL, 1) == 0);
    CHECK("Sperre", offer(262u, "cur_etheraddrx", 0) == 0 && offer(262u, "ve", 0) == 0 && offer(262u, "country", 0) == 0);
    for (i = 0; i < 300u; i++) {
        CHECK("Sperre", offer(i, NULL, 1) == 0 && (i == 162u || offer(i, NULL, 0) == 0));
    }
    {
        uint8_t f[64] = { 64, 0, 0xBF, 0xFF, 0, 2, 0, 12 };     /* Datenkanal */
        f[12] = 162u;
        CHECK("Sperre", query_ok(f, 64u) == 0);
        f[5] = 0u;
        CHECK("Sperre", query_ok(f, 64u) == 1 && query_ok(f, 32u) == 0 && query_ok(f, 16u) == 0);
        f[7] = 13u;
        CHECK("Sperre", query_ok(f, 64u) == 0);
    }
    /* Treiber ohne Abfragemodus hinter derselben Sperre: Es geht nichts an die Firmware, der Funk bleibt aus */
    {
        static const bcm_bus_t bus = { NULL, b_power, b_enumerate, b_write, b_read, b_irq };
        bcm_config_t c;

        begin();
        memset(&c, 0, sizeof c);
        c.fw = g_sim.fw; c.fw_len = FW_LEN; c.nvram = g_sim.nvram; c.nvram_len = NV_LEN;
        memset(&g_d, 0, sizeof g_d);
        g_ups = g_bus_errs = g_queries = g_blocked = 0u;
        CHECK("ohne probe", bcm_drv_init(&g_d, &bus, &c) == 0);
        drive(BCM_ST_BOOT, 15000u);
        CHECK("ohne probe", g_d.state == BCM_ST_CONFIG);
        drive(BCM_ST_CONFIG, 15000u);
        CHECK("ohne probe", g_d.state == BCM_ST_FAILED && g_blocked >= 1u && g_queries == 0u && g_sim.requests == 0u && !g_sim.radio);
    }
    begin(); g_ups = 0u; g_d.uploads = 0u;              /* zweites Einschalten in einem Lauf: abgelehnt */
    CHECK("zweiter Start", b_power(NULL, 1) == 0 && b_power(NULL, 0) == 0 && b_power(NULL, 1) == -1 && g_sim.power_ups == 1u && !g_sim.powered);
    printf("schritt_d: %d bestanden, %d fehlgeschlagen\n", t_pass, t_fail);
    return t_fail != 0;
}
