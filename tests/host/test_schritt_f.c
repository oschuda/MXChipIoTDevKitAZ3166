/*
 * test_schritt_f.c - Ablauf des Board-Testprogramms tests/board/fw_upload/schritt_f.c (mit dem echten Treiber
 * bcm_drv.c und dem echten Leser des Datensatzes) gegen den simulierten Chip: verbinden, halten, trennen, aus.
 * Schwerpunkt: Jeder Abbruchweg endet mit abgeschaltetem Chip, ohne gueltigen Datensatz geht nichts an den Chip,
 * und Zugangsdaten stehen weder in der Ausgabe noch nach dem Lauf im Speicher. Alle Werte sind erfunden.
 * Das Verhalten der Firmware beim Verbinden ist eine Annahme nach NuttX.
 */
#include <stdlib.h>
#define SCHRITT_F_HOST
#define HANG_US 40000000u        /* laenger als die Funkgrenze */
#include "../board/fw_upload/schritt_f.c"

#ifndef STEP
#ifdef __SANITIZE_ADDRESS__
#define STEP 97u
#else
#define STEP 3u
#endif
#endif

#define ADC_OK 1500u             /* 3300 mV */
#define SSID "TESTNETZ"
#define PSK  "testpass123"
#define BPW  "brokerpass456"

static int t_fail, t_pass;
#define CHECK(n, c) do { if (c) t_pass++; else { t_fail++; if (t_fail < 40) printf("FAIL %s: %s (Zeile %d)\n", n, #c, __LINE__); } } while (0)

static edge_config_t g_conf;     /* Vorlage fuer den Datensatz des naechsten Laufs */
static uint32_t      g_q_want;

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
static void conf_reset(void)
{
    memset(&g_conf, 0, sizeof g_conf);
    strcpy(g_conf.node, "edge-test1");
    memcpy(g_conf.country, "DE", 3u);
    g_conf.tx_dbm = 3;
    strcpy(g_conf.ssid, SSID);
    strcpy(g_conf.psk, PSK);
    strcpy(g_conf.host, "broker.example");
    g_conf.port = 1883u;
    strcpy(g_conf.user, "edge");
    strcpy(g_conf.pass, BPW);
    g_conf.ip_mode = CFG_IP_DHCP;
    g_q_want = 12u;
}
static void begin(void)
{
    chip_sim_init(&g_sim);
    g_sim.fw = (const uint8_t *)g_blob;
    g_sim.fw_len = FW_LEN;
    g_sim.nvram = (const uint8_t *)g_nv;
    g_sim.nvram_len = NV_LEN;
    g_sim.ap_ssid = SSID;
    g_sim.ap_psk = PSK;
    g_cyc = g_out_n = g_big = g_pass = g_fail = g_reads = g_flip_read = 0u;
    g_stuck_window = g_short_big = 0;
    g_on_ms = NULL;
    g_adc = ADC_OK;
    g_adc_dip_from = g_adc_dip_to = g_hang_at = g_block_at = 0u;
    chip_sim_time(&g_sim, 1000u);
    CHECK("Datensatz", cfg_encode(&g_conf, 1u, g_rec) == CFG_OK);
}
static int says(const char *s) { return strstr(g_out, s) != NULL; }
static int holds(const void *p, size_t n, const void *s, size_t l)
{
    size_t i;

    for (i = 0; i + l <= n; i++) if (memcmp((const char *)p + i, s, l) == 0) return 1;
    return 0;
}
static int leaks(const void *s, size_t l)       /* steht s noch irgendwo, wo das Programm es hingelegt hat? */
{
    return holds(g_out, g_out_n, s, l) || holds(&g_d, sizeof g_d, s, l) || holds(g_a, sizeof g_a, s, l) || holds(g_b, sizeof g_b, s, l) ||
           holds(&g_c, sizeof g_c, s, l) || holds(g_rec, sizeof g_rec, s, l) || holds(&g_k, sizeof g_k, s, l);
}

/* Gilt nach jedem Lauf, gleich was schiefging */
static void limits(void)
{
    uint32_t i, up = 0, confirmed = 0, joins = 0, up_mac;

    CHECK("Grenzen", !g_sim.powered && !g_sim.radio && g_sim.power_ups <= 1u && g_d.uploads <= 1u && g_on_ms == NULL);
    CHECK("Grenzen", g_sim.radio_ms <= RADIO_MAX_MS + 1u && g_sim.data_frames == 0u && g_sim.scans == 0u);
    for (i = 0; i < g_sim.trace_n; i++) {
        uint32_t c = g_sim.trace[i].cmd;

        if (strcmp(g_sim.trace[i].name, "country") == 0 && g_sim.trace[i].set) {
            CHECK("Grenzen", memcmp(g_sim.trace[i].data, g_conf.country, 3u) == 0);
            confirmed |= 1u;
        }
        if (strcmp(g_sim.trace[i].name, "qtxpower") == 0 && g_sim.trace[i].set) {
            CHECK("Grenzen", g_sim.trace[i].data[0] == g_q_want && memcmp(g_sim.trace[i].data + 1, "\0\0", 3u) == 0);
            confirmed |= 2u;
        }
        if (c == 2u) { CHECK("Grenzen", confirmed == 3u && g_k.done[9] && g_k.done[11]); up++; }
        if (c == 268u || c == 26u) { CHECK("Grenzen", up != 0u && g_k.done[13] && g_k.done[MAC_AT]); joins += c == 26u; }
    }
    CHECK("Grenzen", up <= 2u && joins <= 2u && g_sim.ups <= up);
    CHECK("Grenzen", !leaks(PSK, 11u) && !leaks(SSID, 8u) && !leaks(BPW, 13u) && !leaks("broker.example", 14u));
    for (i = 0, up_mac = 0; i < 6u; i++) up_mac |= g_sim.mac[i];
    CHECK("Grenzen", up_mac == 0u || !leaks(g_sim.mac, 4u));
    CHECK("Grenzen", says("FUNK AN") == says("FUNK AUS") && (up == 0u || says("FUNK AN")) && (up != 0u || !says("FUNK AN") || g_bus.n != 0u));
}
static void go(void)
{
    run();
    g_out[g_out_n] = '\0';
    limits();
}

/* Rahmen der Anfrage "step" bauen, wie ihn der Treiber baut */
static uint32_t frame(uint32_t step, uint8_t *b, uint32_t cap)
{
    bcm_link_t    l = { 0, 8, 0, 0 };
    bcm_request_t r;
    uint8_t       data[80];
    uint32_t      i;
    int           n;

    memset(&r, 0, sizeof r);
    for (i = 0; i < sizeof data; i++) data[i] = i < k_step[step].len ? want_byte(step, i) : 0u;
    r.cmd = k_step[step].cmd;
    r.name = k_step[step].name[0] != '\0' ? k_step[step].name : NULL;
    r.set = k_step[step].set;
    r.data = data;
    r.data_len = k_step[step].len;
    memset(b, 0, cap);
    n = bcm_build_control(&l, &r, b, cap);
    return n > 0 ? (uint32_t)n : 0u;
}
static void at_step(uint32_t s)
{
    memset(&g_k, 0, sizeof g_k);
    g_k.at = s;
    if (s != 0u) g_k.done[s - 1u] = 1u;
}
/* Sperre fuer sich: jeder Schritt nur an seiner Stelle, jedes veraenderte Byte wird abgewiesen */
static void gate(void)
{
    static uint8_t b[256];
    uint32_t       s, k, i, n, ok, passed;
    uint8_t        eth[60] = { 0 };
    bcm_link_t     l = { 0, 8, 0, 0 };

    g_c = g_conf;
    g_q = 12u;
    for (s = 0; s < STEPS; s++) {
        for (k = 0; k < STEPS; k++) {
            at_step(s);
            (void)frame(k, b, sizeof b);
            ok = k_step[k].cmd == k_step[s].cmd && k_step[k].set == k_step[s].set && strcmp(k_step[k].name, k_step[s].name) == 0;
            CHECK("Sperre", gate_ok(b, 192u) == (int)ok);
        }
        if (s != 0u) {                                  /* vorige Antwort fehlt oder war falsch: nicht weiter */
            at_step(s);
            g_k.done[s - 1u] = 0u;
            g_k.tries = 9u;
            (void)frame(s, b, sizeof b);
            CHECK("Sperre", gate_ok(b, 192u) == 0);
        }
        at_step(s);                                     /* Wiederholungen sind begrenzt */
        (void)frame(s, b, sizeof b);
        for (i = 0, passed = 0; i < 10u; i++) passed += (uint32_t)gate_ok(b, 192u);
        CHECK("Sperre", passed == k_step[s].tries);
        n = frame(s, b, sizeof b);
        for (i = 0; i < n; i++) {                       /* ausser Pruefwort, Nummer, Guthaben und Kennung zaehlt jedes Byte */
            if (i == 2u || i == 3u || i == 4u || i == 6u || (i >= 8u && i < 12u) || i == 22u || i == 23u || (i >= 24u && i < 28u)) continue;
            at_step(s);
            b[i] ^= 1u;
            CHECK("Sperre", gate_ok(b, 192u) == 0);
            b[i] ^= 1u;
        }
        at_step(s);                                     /* ein Datenrahmen geht an keiner Stelle hinaus */
        CHECK("Sperre", bcm_build_data(&l, eth, sizeof eth, b, sizeof b) > 0 && gate_ok(b, 192u) == 0);
        l.tx_seq = 0u;
    }
    at_step(STEPS);
    (void)frame(0u, b, sizeof b);
    CHECK("Sperre", gate_ok(b, 192u) == 0);             /* nach dem letzten Schritt nichts mehr */
    (void)frame(SSID_AT, b, sizeof b);
    CHECK("Sperre", gate_ok(b, 192u) == 0);
}
/* Treiber mit anderen Angaben als im Datensatz. Rueckgabe: Zahl der durchgelassenen Anfragen */
static uint32_t foreign(const char *cc, int dbm, const char *ssid, const char *psk)
{
    static const bcm_bus_t bus = { NULL, b_power, b_enumerate, b_write, b_read, b_irq };
    bcm_config_t c;
    uint32_t     t;

    begin();
    memset(&c, 0, sizeof c);
    c.fw = g_sim.fw; c.fw_len = FW_LEN; c.nvram = g_sim.nvram; c.nvram_len = NV_LEN;
    memcpy(c.country, cc, 3u);
    c.tx_dbm = (int8_t)dbm;
    c.net = 1u;
    memset(&g_d, 0, sizeof g_d);
    memset(&g_k, 0, sizeof g_k);
    memset(&g_bus, 0, sizeof g_bus);
    g_c = g_conf;
    g_q = 12u;
    g_hdr = g_ups = g_blocked = g_sent = g_ms = 0u;
    g_last = g_cyc;
    CHECK("fremd", bcm_drv_init(&g_d, &bus, &c) == 0);
    drive(BCM_ST_BOOT, 15000u);
    CHECK("fremd", g_d.state == BCM_ST_CONFIG);
    drive(BCM_ST_CONFIG, 15000u);
    if (g_d.state == BCM_ST_READY && !cut()) {
        CHECK("fremd", bcm_drv_join(&g_d, ssid, psk) == 0);
        for (t = 0; t < 20000u && !cut(); t++) { bcm_drv_step(&g_d, now_ms()); wait_us(100); }
    }
    CHECK("fremd", g_blocked >= 1u && !g_sim.powered && g_sim.requests == g_sent);
    chip_off();
    return g_sent;
}

/* Nach dem Lauf geht nichts mehr an den Chip, und er laesst sich nicht noch einmal einschalten */
static void closed(void)
{
    uint8_t  b[4] = { 0, 0, 0, 0 };
    uint32_t ops = g_sim.ops;

    CHECK("zu", b_write(NULL, 1u, 0x1000Eu, b, 1u) == -1 && b_read(NULL, 1u, 0x1000Eu, b, 1u) == -1);
    CHECK("zu", b_power(NULL, 1) == -1 && g_sim.ops == ops && !g_sim.powered && g_sim.power_ups == 1u);
}

int main(int argc, char **argv)
{
    uint32_t i, n, up_at, early = 0;

    (void)argv;
    g_seed = 0x43362u;
    for (i = 0; i < FW_LEN / 4u; i++) g_blob[i] = rnd();
    for (i = 0; i < sizeof g_nv / 4u; i++) g_nv[i] = rnd();
    want(g_blob, FW_LEN, g_want);
    want(g_nv, NV_LEN, g_want_nv);
    conf_reset();

    begin(); go();                                      /* gesunder Chip, Netz da, Kennwort richtig */
    if (argc > 1) printf("%s", g_out);
    CHECK("gut", g_fail == 0u && g_pass == 17u && g_sim.violations == 0u && g_sim.requests == STEPS && says(": verbunden"));
    CHECK("gut", g_sim.radio_ms >= HOLD_MS && g_sim.radio_ms < 8000u && !g_sim.assoc);
    CHECK("gut", says("Land DE, Sendeleistung hoechstens Viertel-dBm 12") && says("gehalten ms 500"));
    CHECK("gut", says("Kennwort uebergeben: Status 0x00000000 Wert 0x00000000") && says("Verbinden: Status 0x00000000 Wert 0x00000000"));
    n = g_sim.ops;
    up_at = g_sim.up_ops;
    closed();
    begin(); g_sim.psk_first = 1; go();
    CHECK("andere Reihenfolge", g_fail == 0u && g_sim.violations == 0u);
    begin(); g_sim.disassoc_error = 1; go();            /* Trennen ohne Verbindung: kein Fehler */
    CHECK("Trennen", g_fail == 0u);

    /* Datensatz: jede Verletzung verhindert schon das Einschalten */
    for (i = 0; i < CFG_RECORD_V2_LEN; i += 7u) {
        begin(); g_rec[i] ^= 4u; go();
        CHECK("Datensatz", g_fail == 1u && says("FEHLT Konfiguration") && g_sim.power_ups == 0u && g_sim.ops == 0u);
    }
    begin(); memset(g_rec, 0, sizeof g_rec); go();
    CHECK("Datensatz", says("Mangel bei Datensatz") && g_sim.power_ups == 0u);
    for (i = 0; i < 3u; i++) {                          /* Grenze fuer Land und Wunsch */
        static const struct { const char *cc; int8_t dbm; uint32_t q; } k[3] = { { "DE", 20, 54 }, { "US", 20, 40 }, { "SI", 5, 20 } };
        memcpy(g_conf.country, k[i].cc, 3u); g_conf.tx_dbm = k[i].dbm; g_q_want = k[i].q;
        begin(); go();
        CHECK("Leistung", g_fail == 0u && g_sim.violations == 0u);
    }
    conf_reset();

    g_blob[5] ^= 1u; begin(); go(); g_blob[5] ^= 1u;
    CHECK("falsche Firmware", g_fail == 1u && g_sim.power_ups == 0u);
    g_nv[5] ^= 1u; begin(); go(); g_nv[5] ^= 1u;
    CHECK("falsches NVRAM", g_fail == 1u && g_sim.power_ups == 0u);
    for (i = 0; i < 3u; i++) {
        static const uint32_t raw[3] = { 0u, 1700u, 1000u };
        begin(); g_adc = raw[i]; go();
        CHECK("Versorgung", g_fail == 1u && says("FEHLT Versorgung messbar") && g_sim.power_ups == 0u);
    }

    /* ohne Bestaetigung von Land und Leistung kein UP */
    for (i = 0; i < 9u; i++) {
        begin();
        switch (i) {
        case 0: g_sim.bad_at = 9u; g_sim.bad_status = 0xFFFFFFFEu; break;
        case 1: g_sim.country_other = "US"; break;
        case 2: g_sim.country_busy = 3u; break;
        case 3: g_sim.short_answers = 1u; break;
        case 4: g_sim.bad_at = 11u; g_sim.bad_status = 0xFFFFFFE9u; break;
        case 5: g_sim.tx_other = 13u; break;
        case 6: g_sim.tx_other = 0x80000000u | 12u; break;
        case 7: g_sim.tx_zero = 1; break;
        default: g_sim.short_answers = 3u; break;
        }
        go();
        CHECK("vor UP", g_fail >= 1u && g_sim.ups == 0u && says("Abbruch bei Schritt") && says(i < 4u ? "FEHLT Land vor UP" : "FEHLT Leistung vor UP"));
    }

    /* Verbindung kommt nicht zustande: Grund wird genannt, kein zweiter Versuch, Funk aus */
    for (i = 0; i < 6u; i++) {
        static const char *const why[6] = { "Netz nicht gefunden", "Netz lehnt ab", "Kennwort pruefen", "kein Grund gemeldet", "", "Chip lehnt Einstellung ab" };
        begin();
        switch (i) {
        case 0: g_sim.ap_ssid = "ANDERES"; break;
        case 1: g_sim.ap_status = 1u; break;
        case 2: g_sim.ap_psk = "anderes-kennwort"; break;
        case 3: g_sim.ap_silent = 1; break;
        case 4: g_sim.tx_reset_at_up = 1; break;
        default: g_sim.bad_at = 21u; g_sim.bad_status = 1u; break;
        }
        go();
        CHECK("kein Join", g_fail >= 3u && says(why[i]) && says("FEHLT verbunden") && says("FEHLT Verbindung gehalten") && says("FEHLT getrennt"));
        CHECK("kein Join", g_sim.radio_ms < (i == 3u ? 15500u : 1500u) && (i != 3u || g_sim.radio_ms >= 15000u) && g_sim.violations == 0u);
        CHECK("kein Join", g_sim.requests == (i == 4u ? 14u : i == 5u ? 21u : 22u));
    }
    for (i = 0; i < 4u; i++) {                          /* Verbindung reisst waehrend der Haltezeit ab */
        static const uint8_t type[4] = { 5, 6, 11, 12 };
        begin(); g_sim.lose_after = 1000u + 700u * i; g_sim.lose_type = type[i]; go();
        CHECK("Abriss", says(": verbunden") && says("Verbindungsverluste 1") && says("FEHLT Verbindung gehalten") && says("FEHLT getrennt"));
        CHECK("Abriss", g_sim.requests == 22u && g_sim.radio_ms < 1700u + 700u * i);
    }
    begin(); memset(g_sim.mac, 0, 6u); go();
    CHECK("MAC", says("FEHLT MAC-Adresse") && says("FEHLT verbunden") && g_sim.requests == 15u);
    begin(); g_sim.mac[0] |= 1u; go();
    CHECK("MAC", says("FEHLT MAC-Adresse") && g_sim.requests == 15u);

    for (i = 1; i <= STEPS; i++) {                      /* jede Anfrage: Fehlerstatus, eine oder alle Antworten verloren */
        begin(); g_sim.bad_at = i; g_sim.bad_status = 0xFFFFFFE9u; go();
        CHECK("Fehlerstatus", (g_fail == 0u) == (i == 10u || i == 20u) && (g_sim.ups == 0u) == (i <= 13u && i != 10u));
        begin(); g_sim.drop_at = i; g_sim.drop_n = 1u; go();
        CHECK("Antwort verloren", g_fail == 0u && says("davon wiederholt 1"));
        begin(); g_sim.drop_at = i; g_sim.drop_n = 1000u; go();
        CHECK("keine Antwort", g_fail >= 1u && (g_sim.ups == 0u) == (i <= 13u));
        begin(); g_sim.drop_at = i; g_sim.drop_n = 1u; g_sim.slow_at = i + 1u; g_sim.slow_ms = 1900u; go();
        CHECK("langsam", g_blocked == 0u);
        begin(); g_hang_at = i; go();                   /* Hauptprogramm haengt 40 s: Der Zeitgeber schaltet nach 30 s Funk ab */
        CHECK("haengt", g_hang_at == 0u && (i <= UP_AT || (says("ZEITGEBER: Funk lief zu lange") && g_sim.radio_ms >= RADIO_MAX_MS - 1u)));
        begin(); g_block_at = i; go();                  /* unerwarteter Rahmen: sofort aus */
        CHECK("gesperrt", i < 3u || i > SSID_AT || (g_blocked == 1u && says("GESPERRT") && g_sim.radio_ms < 400u));
    }
    for (i = 1; i < 5000u; i += 397u) {
        begin(); g_adc_dip_from = i; g_adc_dip_to = i + 50u; go();
        CHECK("Einbruch", g_fail >= 2u && says("ZEITGEBER: Versorgung zu niedrig") && says("FEHLT Versorgung nie") && g_sim.radio_ms <= i + 4u);
    }

    for (i = 1; i <= n; i += i + 100u < up_at ? STEP : i > up_at + 200u ? STEP : 1u) {      /* ein Busfehler, um UP und Join an jeder Stelle */
        begin(); g_sim.bus_fail_at = i; g_sim.bus_fail_n = 1u; go();
        CHECK("Busfehler", g_fail >= 1u && g_bus.n == 1u && g_sim.ops <= i + 2u && says("FEHLT ein Start, ein Upload"));
        if (i < up_at) {
            early++;
            CHECK("Busfehler", g_sim.ups == 0u && g_k.t_up == 0u && !says("FUNK AN") && g_sim.radio_ms == 0u);
        }
    }
    begin(); g_sim.no_fn2 = 1; go();
    CHECK("kein Start", g_fail >= 1u && g_sim.requests == 0u);

    gate();
    CHECK("fremd", foreign("SI", 3, SSID, PSK) == 8u);              /* anderes Land */
    CHECK("fremd", foreign("DE", 4, SSID, PSK) == 10u);             /* mehr Leistung */
    CHECK("fremd", foreign("DE", 3, SSID, "testpass124") == 20u);   /* anderes Kennwort */
    CHECK("fremd", foreign("DE", 3, "TESTNETX", PSK) == 21u);       /* anderes Netz */
    CHECK("Busfehler", early > 400u / STEP);
    printf("schritt_f: %d bestanden, %d fehlgeschlagen\n", t_pass, t_fail);
    return t_fail != 0;
}
