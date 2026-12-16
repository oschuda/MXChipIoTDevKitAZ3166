/*
 * test_schritt_e.c - Ablauf des Board-Testprogramms tests/board/fw_upload/schritt_e.c (mit dem echten Treiber
 * bcm_drv.c) gegen den simulierten Chip: Funk kurz ein, passive Suche, aus. Schwerpunkt: Jeder Abbruchweg endet mit
 * abgeschaltetem Chip, und ohne bestaetigtes Land und bestaetigte Leistung geht UP nie hinaus.
 * Statt Firmware und NVRAM dienen Zufallsbytes gleicher Laenge. Start und Abfragen folgen den Messwerten aus
 * Schritt C und D. Einstellungen, Funk und Suche sind Annahmen nach NuttX. AD-Wandler und SysTick sind nachgestellt.
 */
#include <stdlib.h>
#define SCHRITT_E_HOST
#include "../board/fw_upload/schritt_e.c"

#ifndef STEP
#ifdef __SANITIZE_ADDRESS__
#define STEP 23u
#else
#define STEP 3u
#endif
#endif

#define ADC_OK 1500u             /* 3300 mV */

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
    g_sim.scan_nets = 5u;
    g_cyc = g_out_n = g_big = g_pass = g_fail = g_reads = g_flip_read = 0u;
    g_stuck_window = g_short_big = 0;
    g_on_ms = NULL;
    g_adc = ADC_OK;
    g_adc_dip_from = g_adc_dip_to = g_hang_at = g_block_at = 0u;
    chip_sim_time(&g_sim, 1000u);
}
static int says(const char *s) { return strstr(g_out, s) != NULL; }

/* Gilt nach jedem Lauf, gleich was schiefging */
static void limits(void)
{
    uint32_t i, up = 0, confirmed = 0;

    CHECK("Grenzen", !g_sim.powered && !g_sim.radio && g_sim.power_ups <= 1u && g_d.uploads <= 1u && g_on_ms == NULL);
    CHECK("Grenzen", g_sim.radio_ms <= RADIO_MAX_MS + 1u && g_sim.data_frames == 0u && g_sim.scans <= 2u);
    for (i = 0; i < g_sim.trace_n; i++) {
        uint32_t c = g_sim.trace[i].cmd;

        CHECK("Grenzen", c != 26u && c != 268u && c != 22u && c != 134u && c != 165u && c != 52u);
        if (strcmp(g_sim.trace[i].name, "country") == 0 && g_sim.trace[i].set) {
            CHECK("Grenzen", memcmp(g_sim.trace[i].data, "DE\0", 4u) == 0);
            confirmed |= 1u;
        }
        if (strcmp(g_sim.trace[i].name, "qtxpower") == 0 && g_sim.trace[i].set) {
            CHECK("Grenzen", memcmp(g_sim.trace[i].data, "\x0C\0\0", 4u) == 0);
            confirmed |= 2u;
        }
        if (c == 2u) { CHECK("Grenzen", confirmed == 3u && g_k.done[9] && g_k.done[11] && g_k.done[12]); up++; }
    }
    CHECK("Grenzen", up <= 2u && g_sim.ups <= up);     /* eine verlorene oder abgelehnte Anfrage schaltet nicht ein */
    CHECK("Grenzen", !says("FREMDNET") && !says("5A5A") && memcmp(g_d.buf, "\0\0\0\0\0\0\0", 8u) == 0);
    /* "FUNK AN" steht vor dem Senden. Reisst der Bus genau dabei ab, fehlt UP beim Chip, aber nie umgekehrt. */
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
/* Sperre fuer sich: jeder Schritt nur an seiner Stelle, jedes veraenderte Byte wird abgewiesen */
static void gate(void)
{
    static uint8_t b[256];
    uint32_t       s, k, i, n, ok, passed;

    for (s = 0; s < STEPS; s++) {
        for (k = 0; k < STEPS; k++) {
            memset(&g_k, 0, sizeof g_k);
            g_k.at = s;
            if (s != 0u) g_k.done[s - 1u] = 1u;
            (void)frame(k, b, sizeof b);
            ok = k_step[k].cmd == k_step[s].cmd && k_step[k].set == k_step[s].set && strcmp(k_step[k].name, k_step[s].name) == 0;
            CHECK("Sperre", scan_ok(b, 192u) == (int)ok);
        }
        if (s != 0u) {                                  /* vorige Antwort fehlt oder war falsch: nicht weiter */
            memset(&g_k, 0, sizeof g_k);
            g_k.at = s;
            g_k.tries = 9u;
            (void)frame(s, b, sizeof b);
            CHECK("Sperre", scan_ok(b, 192u) == 0);
        }
        memset(&g_k, 0, sizeof g_k);                    /* Wiederholungen sind begrenzt */
        g_k.at = s;
        if (s != 0u) g_k.done[s - 1u] = 1u;
        (void)frame(s, b, sizeof b);
        for (i = 0, passed = 0; i < 10u; i++) passed += (uint32_t)scan_ok(b, 192u);
        CHECK("Sperre", passed == k_step[s].tries);
        n = frame(s, b, sizeof b);
        for (i = 0; i < n; i++) {                       /* ausser Pruefwort, Nummer, Guthaben und Kennung zaehlt jedes Byte */
            if (i == 2u || i == 3u || i == 4u || i == 6u || (i >= 8u && i < 12u) || i == 22u || i == 23u || (i >= 24u && i < 28u)) continue;
            memset(&g_k, 0, sizeof g_k);
            g_k.at = s;
            if (s != 0u) g_k.done[s - 1u] = 1u;
            b[i] ^= 1u;
            CHECK("Sperre", scan_ok(b, 192u) == 0);
            b[i] ^= 1u;
        }
    }
    memset(&g_k, 0, sizeof g_k);
    g_k.at = STEPS;
    g_k.done[STEPS - 1u] = 1u;
    (void)frame(0u, b, sizeof b);
    CHECK("Sperre", scan_ok(b, 192u) == 0);             /* nach dem letzten Schritt nichts mehr */
}
/* Treiber mit fremden Einstellungen hinter der Sperre. Rueckgabe: Zahl der durchgelassenen Anfragen */
static uint32_t foreign(const char *cc, int dbm, uint8_t scan_only, uint8_t probe)
{
    static const bcm_bus_t bus = { NULL, b_power, b_enumerate, b_write, b_read, b_irq };
    bcm_config_t c;

    begin();
    memset(&c, 0, sizeof c);
    c.fw = g_sim.fw; c.fw_len = FW_LEN; c.nvram = g_sim.nvram; c.nvram_len = NV_LEN;
    memcpy(c.country, cc, 3u);
    c.tx_dbm = (int8_t)dbm;
    c.scan_only = scan_only;
    c.probe = probe;
    memset(&g_d, 0, sizeof g_d);
    memset(&g_k, 0, sizeof g_k);
    memset(&g_bus, 0, sizeof g_bus);
    g_hdr = g_ups = g_blocked = g_sent = 0u;
    CHECK("fremd", bcm_drv_init(&g_d, &bus, &c) == 0);
    drive(BCM_ST_BOOT, 15000u);
    CHECK("fremd", g_d.state == BCM_ST_CONFIG);
    drive(BCM_ST_CONFIG, 15000u);
    CHECK("fremd", g_blocked >= 1u && !g_sim.powered && g_sim.ups == 0u && g_sim.requests == g_sent);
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
/* Der Busfehler selbst schaltet ab, nicht erst der weitere Ablauf */
static void off_at_once(void)
{
    uint8_t b[4];

    begin();
    memset(&g_k, 0, sizeof g_k);
    memset(&g_bus, 0, sizeof g_bus);
    g_ups = g_on = 0u;
    CHECK("sofort", b_power(NULL, 1) == 0 && g_sim.powered);
    g_sim.bus_fail_at = g_sim.ops + 1u;
    g_sim.bus_fail_n = 1u;
    CHECK("sofort", b_read(NULL, 1u, 0x1000Eu, b, 1u) == -1 && !g_sim.powered && g_bus.n == 1u);
}
/* Eine Antwort zaehlt nur mit der Kennung der letzten Anfrage */
static void answer_id(void)
{
    uint8_t  b[32];
    uint32_t i;

    for (i = 0; i < 2u; i++) {
        memset(&g_k, 0, sizeof g_k);
        g_k.at = UP_AT + 1u;
        g_k.id = 7u;
        memset(b, 0, sizeof b);
        b[0] = 28u;
        b[7] = 12u;
        b[12] = 2u;
        b[22] = (uint8_t)(i == 0u ? 6u : 7u);
        answer_seen(b, b + 4, sizeof b - 4u);
        CHECK("Kennung", g_k.done[UP_AT] == i && g_k.seen[UP_AT] == i);
    }
}

int main(int argc, char **argv)
{
    uint32_t i, n, up_ops, up_at, early = 0;

    (void)argv;
    g_seed = 0x43362u;
    for (i = 0; i < FW_LEN / 4u; i++) g_blob[i] = rnd();
    for (i = 0; i < sizeof g_nv / 4u; i++) g_nv[i] = rnd();
    want(g_blob, FW_LEN, g_want);
    want(g_nv, NV_LEN, g_want_nv);

    begin(); go();                                      /* gesunder Chip */
    if (argc > 1) printf("%s", g_out);
    CHECK("gut", g_fail == 0u && g_pass == 15u && g_sim.violations == 0u && g_sim.requests == STEPS && g_sim.scans == 1u);
    CHECK("gut", g_sim.radio_ms >= 1900u && g_sim.radio_ms < 4000u && g_sim.evmask[8] == 0x20u);
    CHECK("gut", says("Kanal 1: Meldungen 1, staerkstes Signal dBm -40") && says("Kanal 3: ") && says("Land lesen: Status 0x00000000 Wert 0x00004544"));
    CHECK("gut", g_samples > 1800u && says("niedrigste 3300"));
    n = g_sim.ops;
    up_at = g_sim.up_ops;
    closed();

    begin(); g_sim.scan_nets = 0u; go();
    CHECK("kein Netz", g_fail == 0u && says("HINWEIS kein Netz"));
    begin(); g_sim.scan_nets = 40u; go();
    CHECK("viele Netze", g_fail == 0u && g_sim.violations == 0u);
    begin(); g_sim.scan_fast = 1; go();
    CHECK("schnelle Suche", g_fail == 0u && g_sim.violations == 0u);

    g_blob[5] ^= 1u; begin(); go(); g_blob[5] ^= 1u;
    CHECK("falsche Firmware", g_fail == 1u && g_sim.power_ups == 0u);
    g_nv[5] ^= 1u; begin(); go(); g_nv[5] ^= 1u;
    CHECK("falsches NVRAM", g_fail == 1u && g_sim.power_ups == 0u);
    for (i = 0; i < 3u; i++) {                          /* Versorgung nicht messbar, zu niedrig, unsinnig hoch */
        static const uint32_t raw[3] = { 0u, 1700u, 1000u };
        begin(); g_adc = raw[i]; go();
        CHECK("Versorgung", g_fail == 1u && says("FEHLT Versorgung messbar") && g_sim.power_ups == 0u);
    }

    /* Reaktionen der Firmware auf Land und Leistung: ohne Bestaetigung kein UP */
    for (i = 0; i < 12u; i++) {
        begin();
        switch (i) {
        case 0: g_sim.bad_at = 9u; g_sim.bad_status = 0xFFFFFFFEu; break;
        case 1: g_sim.country_other = "US"; break;
        case 2: g_sim.country_other = "\0"; break;
        case 3: g_sim.country_busy = 3u; break;
        case 4: g_sim.short_answers = 1u; break;
        case 5: g_sim.bad_at = 11u; g_sim.bad_status = 0xFFFFFFE9u; break;
        case 6: g_sim.tx_other = 13u; break;
        case 7: g_sim.tx_other = 0x80000000u | 12u; break;
        case 8: g_sim.tx_zero = 1; break;
        case 9: g_sim.short_answers = 3u; break;
        case 10: g_sim.bad_at = 12u; g_sim.bad_status = 1u; break;
        default: g_sim.radio_at_boot = 1; break;
        }
        go();
        CHECK("vor UP", g_fail >= 1u && g_sim.ups == 0u && says("Abbruch bei Schritt") && says(i < 5u ? "FEHLT Land vor UP" : i < 11u ? "FEHLT Leistung vor UP" : "FEHLT Funk vor UP"));
        if (i == 0u) CHECK("vor UP", says("Land setzen: Status 0xFFFFFFFE"));
        if (i == 5u) CHECK("vor UP", says("Leistung setzen: Status 0xFFFFFFE9"));
    }
    begin(); g_sim.country_busy = 2u; go();
    CHECK("Land spaeter", g_fail == 0u && g_sim.requests == STEPS + 2u);
    begin(); g_sim.tx_other = 8u; go();
    CHECK("weniger Leistung", g_fail == 0u && says("Leistung lesen: Status 0x00000000 Wert 0x00000008"));

    /* nach UP: sofort aus */
    for (i = 0; i < 6u; i++) {
        begin();
        switch (i) {
        case 0: g_sim.tx_reset_at_up = 1; break;
        case 1: g_sim.up_ignored = 1; break;
        case 2: g_sim.down_ignored = 1; break;
        case 3: g_sim.scan_end = 4u; break;
        case 4: g_sim.scan_silent = 1; break;
        default: g_sim.hang = 0; g_sim.bad_at = 18u; g_sim.bad_status = 1u; break;
        }
        go();
        CHECK("nach UP", g_fail >= 1u && g_sim.ups == 1u && (i > 1u || g_sim.scans == 0u) && g_sim.radio_ms < (i == 4u ? 4500u : 2600u));
        CHECK("nach UP", (i > 1u && i < 5u) || g_sim.radio_ms < 500u);
    }

    for (i = 1; i <= STEPS; i++) {                      /* jede Anfrage: Fehlerstatus, eine oder alle Antworten verloren */
        begin(); g_sim.bad_at = i; g_sim.bad_status = 0xFFFFFFE9u; go();
        CHECK("Fehlerstatus", (g_fail == 0u) == (i == 10u) && (g_sim.ups == 0u) == (i <= 14u && i != 10u));
        begin(); g_sim.drop_at = i; g_sim.drop_n = 1u; go();
        CHECK("Antwort verloren", g_fail == 0u && says("davon wiederholt 1"));
        begin(); g_sim.drop_at = i; g_sim.drop_n = 1000u; go();
        CHECK("keine Antwort", g_fail >= 1u && (g_sim.ups == 0u) == (i <= 14u));
        begin(); g_sim.drop_at = i; g_sim.drop_n = 1u; g_sim.slow_at = i + 1u; g_sim.slow_ms = 1900u; go();
        CHECK("langsam", g_blocked == 0u);
    }
    begin(); g_sim.answer_ms = 90u; go();
    CHECK("spaete Antworten", g_fail == 0u);

    /* Hauptprogramm haengt bei eingeschaltetem Funk: Der Zeitgeber schaltet nach 8 s ab */
    for (i = UP_AT + 1u; i <= STEPS; i++) {
        begin(); g_hang_at = i; go();
        CHECK("haengt", g_hang_at == 0u && g_fail >= 1u && (g_sim.radio_ms <= RADIO_MAX_MS + 1u));
        CHECK("haengt", i > 18u || (says("ZEITGEBER: Funk lief zu lange") && says("FEHLT Funkzeit") && g_sim.radio_ms >= RADIO_MAX_MS - 1u));
    }
    for (i = UP_AT + 1u; i < STEPS; i++) {              /* unerwarteter Rahmen bei eingeschaltetem Funk: sofort aus */
        begin(); g_block_at = i; go();
        CHECK("gesperrt", g_block_at == 0u && g_blocked == 1u && g_fail >= 1u && says("GESPERRT"));
        CHECK("gesperrt", g_sim.radio_ms < (i > ESCAN_AT ? 2600u : 100u));
    }
    /* Versorgung bricht ein: ab zwei Messungen in Folge aus, eine einzelne wird gemeldet */
    for (i = 1; i < 1800u; i += 97u) {
        begin(); g_adc_dip_from = i; g_adc_dip_to = i + 50u; go();
        CHECK("Einbruch", g_fail >= 2u && says("ZEITGEBER: Versorgung zu niedrig") && says("FEHLT Versorgung nie") && g_sim.radio_ms <= i + 4u);
        begin(); g_adc_dip_from = i; g_adc_dip_to = i + 1u; go();
        CHECK("Einbruch", g_fail == 1u && says("FEHLT Versorgung nie") && says("niedrigste 2640"));
    }

    /* Ein Busfehler an jeder Stelle */
    begin(); g_sim.bad_at = 14u; g_sim.bad_status = 1u; go();
    up_ops = g_sim.ops;                                 /* ungefaehr die Stelle von UP */
    for (i = 1; i <= n; i += i + 400u < up_ops ? STEP : 1u) {        /* ab den Einstellungen jede Stelle */
        begin(); g_sim.bus_fail_at = i; g_sim.bus_fail_n = 1u; go();
        CHECK("Busfehler", g_fail >= 1u && g_bus.n >= 1u);
        CHECK("Busfehler", g_bus.n == 1u && g_sim.ops <= i + 2u && says("FEHLT ein Start, ein Upload"));    /* danach kein Zugriff mehr */
        if (i < up_at) {                                /* vor UP: der Funk geht nicht mehr an */
            early++;
            CHECK("Busfehler", g_sim.ups == 0u && g_k.t_up == 0u && !says("FUNK AN") && g_sim.radio_ms == 0u);
        }
    }
    for (i = 1; i <= n; i += 7u * STEP) {
        begin(); g_sim.bus_fail_at = i; g_sim.bus_fail_n = 100000u; go();
        CHECK("Bus tot", g_fail >= 1u);
    }
    begin(); g_sim.no_fn2 = 1; go();
    CHECK("kein Start", g_fail >= 1u && g_sim.requests == 0u);
    begin(); g_sim.corrupt_ram_write = 50; go();
    CHECK("Bitfehler", g_fail >= 1u && g_sim.boots == 0u);

    gate();
    answer_id();
    off_at_once();
    CHECK("fremd", foreign("DE", 3, 0u, 0u) == 7u);     /* normaler Betrieb: schon die Ereignismaske passt nicht */
    CHECK("fremd", foreign("SI", 3, 1u, 0u) == 8u);     /* anderes Land */
    CHECK("fremd", foreign("DE", 4, 1u, 0u) == 10u);    /* mehr Leistung */
    CHECK("fremd", foreign("DE", 3, 0u, 1u) == 0u);     /* Abfragemodus */
    CHECK("Busfehler", early > 400u / STEP);
    printf("Busfehler vor UP: %u Stellen, Funk blieb aus\n", (unsigned)early);
    printf("schritt_e: %d bestanden, %d fehlgeschlagen\n", t_pass, t_fail);
    return t_fail != 0;
}
