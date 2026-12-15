/*
 * test_schritt_c.c - Ablauf des Board-Testprogramms tests/board/fw_upload/schritt_c.c gegen den simulierten Chip.
 * Statt Firmware und NVRAM dienen Zufallsbytes gleicher Laenge. Wie sich die echte Firmware nach dem Start
 * verhaelt, ist im Simulator eine Annahme. SDIO-Host, FIFO und Takt sind nicht nachgebildet.
 */
#define SCHRITT_C_HOST
#include "../board/fw_upload/schritt_c.c"

/* Mit Sanitizern nur jede 11. Fehlerstelle, mit -O2 jede (wie test_schritt_b.c) */
#ifndef STEP
#ifdef __SANITIZE_ADDRESS__
#define STEP 11u
#else
#define STEP 1u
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
/* Fuehrt den Ablauf aus. Grenzen, die in jedem Fall gelten: keine Anfrage, nichts auf Funktion 2 geschrieben. */
static void go(void)
{
    run();
    g_out[g_out_n] = '\0';
    CHECK("Grenzen", g_sim.requests == 0u && g_sim.data_frames == 0u && g_sim.rx_seq == 0u && !g_sim.radio);
    CHECK("Grenzen", g_sim.power_ups <= 1u && g_uploads <= 1u && g_fail <= 1u);
}
static int only(const char *s) { return g_fail == 1u && says(s) && g_sim.violations == 0u; }

int main(int argc, char **argv)
{
    uint32_t i, n, first;

    (void)argv;
    g_seed = 0x43362u;
    for (i = 0; i < FW_LEN / 4u; i++) g_blob[i] = rnd();
    for (i = 0; i < sizeof g_nv / 4u; i++) g_nv[i] = rnd();     /* auch hinter NV_LEN: darf nicht mitgeladen werden */
    want(g_blob, FW_LEN, g_want);
    want(g_nv, NV_LEN, g_want_nv);

    begin(); go();                                      /* gesunder Chip */
    if (argc > 1) printf("%s", g_out);
    CHECK("gut", g_fail == 0u && g_pass == 13u && g_sim.boots == 1u && g_sim.violations == 0u);
    CHECK("gut", g_sim.ram_writes == 106u + 2u + 1u && says("MELDUNG der Firmware") && says("Laenge=12 Nummer=0 Kanal=1 Guthaben bis 6"));
    CHECK("gut", says("HINWEIS keine Statusadresse") && g_sim.mail_acks == 1u);
    n = g_sim.ops;

    begin(); g_sim.shared = 0x214ECu; g_sim.shared_flags = 1u; go();    /* Messwerte des Laufs auf dem Board */
    CHECK("Messwerte", g_fail == 0u && g_pass == 13u && says("INTSTATUS=0x008200C0 Daten=0x00040008"));
    CHECK("Messwerte", says("RAM-Ende=0x000214EC") && says("Wert=0x00000001 kein Absturz gemeldet"));
    {
        const char   *p = strstr(g_out, "Funktion 2: rc=0x00000000 Wert=0x06 us=");
        unsigned long us = 0;
        CHECK("Messwerte", p != NULL && sscanf(p, "Funktion 2: rc=0x00000000 Wert=0x06 us=%lu", &us) == 1 && us > 230000u && us < 245000u);
    }
    begin(); g_sim.shared = 0x1000u; g_sim.shared_flags = 0x101u; go();
    CHECK("Status", g_fail == 0u && says("kein Absturz gemeldet"));
    begin(); g_sim.shared = 0x1000u; g_sim.shared_flags = 0x401u; go();
    CHECK("Status", g_fail == 0u && says("ABSTURZ GEMELDET"));
    begin(); g_sim.hang = 1; go();                      /* bereit, aber kein Rahmen: kein Fehler, nur Beobachtung */
    CHECK("kein Rahmen", g_fail == 0u && says("KEIN RAHMEN"));

    /* Falsche Dateien im STM32: der Chip wird nicht angefasst */
    g_blob[5] ^= 1u; begin(); go(); g_blob[5] ^= 1u;
    CHECK("falsche Firmware", only("FEHLT Firmware, Pruefsumme") && g_sim.power_ups == 0u);
    g_nv[5] ^= 1u; begin(); go(); g_nv[5] ^= 1u;
    CHECK("falsches NVRAM", only("FEHLT NVRAM, Pruefsumme") && g_sim.power_ups == 0u);

    begin(); g_sim.arm_dead = 1; go();
    CHECK("ARM startet nicht", only("FEHLT ARM-Kern laeuft") && !says("[6]"));
    begin(); g_sim.no_fn2 = 1; go();
    CHECK("Funktion 2 fehlt", only("FEHLT Funktion 2 bereit") && says("Zustand:") && g_cyc / 16u < 5000000u);
    begin(); g_sim.no_ht = 1; go();
    CHECK("schneller Takt fehlt", only("FEHLT schneller Takt bereit") && says("Zustand:") && g_cyc / 16u < 5000000u);
    begin(); g_sim.cores_running = 1; go();
    CHECK("Kerne laufen", only("FEHLT beide Kerne") && g_sim.ram_writes == 0u);
    begin(); g_sim.wrong_chip = 1; go();
    CHECK("falscher Chip", only("FEHLT Chip antwortet") && g_sim.ram_writes == 0u);
    begin(); g_sim.no_card = 1; go();
    CHECK("keine Karte", g_fail == 1u && g_sim.ops == 0u);
    begin(); g_stuck_window = 1; go();
    CHECK("Fenster", g_fail == 1u && g_sim.ram_writes == 0u);

    for (i = 1u; i <= 109u; i += STEP) {                /* gekipptes Bit in Firmware, NVRAM oder Laengenwort: kein Start */
        begin(); g_sim.corrupt_ram_write = (int)i; go();
        CHECK("Bitfehler", only("geladen und zurueckgelesen") && g_sim.boots == 0u && !says("[5]"));
    }
    begin(); g_sim.corrupt_ram_write = 109; go();
    CHECK("Laengenwort", only("FEHLT NVRAM und Laengenwort") && g_sim.boots == 0u);

    /* Ein Busfehler an jeder Stelle nach dem Anlauf beendet den Test sofort. Ausnahme: die reine Anzeige in
     * show_state() vor dem Abschluss, dort darf der Lauf bestehen. */
    begin(); sdio_pins(1);
    { uint32_t id, st, us; CHECK("Anlauf", bring_up(0, &id, &st, &us) == 0u); }
    first = g_sim.ops + 1u;
    for (i = first; i <= n; i += STEP) {
        begin(); g_sim.bus_fail_at = i; g_sim.bus_fail_n = 1u; go();
        CHECK("Busfehler", (g_fail == 1u && g_sim.ops <= i + 16u) || (g_fail == 0u && says("Zustand: rc=0x00000002")));
    }

    /* Ungueltiger Rahmenkopf der Firmware */
    begin(); sdio_pins(1); run();
    {
        static const uint8_t bad1[16] = { 16, 0, 0, 0 }, bad2[16] = { 8, 0, 0xF7, 0xFF };
        chip_sim_raw(&g_sim, bad1, sizeof bad1); tick(5000);
        CHECK("Kopf", first_frame() == 0);
        begin(); run();
        chip_sim_raw(&g_sim, bad2, sizeof bad2); tick(5000);
        CHECK("Kopf", first_frame() == 0);
    }
    printf("schritt_c: %d bestanden, %d fehlgeschlagen\n", t_pass, t_fail);
    return t_fail != 0;
}
