/*
 * test_schritt_b.c - Ablauf des Board-Testprogramms tests/board/fw_upload/schritt_b.c gegen den simulierten Chip.
 * Statt der Chip-Firmware dienen Zufallsbytes gleicher Laenge. SDIO-Host, FIFO und Takt sind nicht nachgebildet.
 */
#define SCHRITT_B_HOST
#include "../board/fw_upload/schritt_b.c"

/* Mit Sanitizern ist ein Lauf rund zehnmal langsamer: dort nur jede 11. Fehlerstelle, mit -O2 jede. */
#ifndef STEP
#ifdef __SANITIZE_ADDRESS__
#define STEP 11u
#else
#define STEP 1u
#endif
#endif

static int t_fail, t_pass;
#define CHECK(n, c) do { if (c) t_pass++; else { t_fail++; printf("FAIL %s: %s (Zeile %d)\n", n, #c, __LINE__); } } while (0)

static void want(const void *p, uint32_t len)
{
    static const uint8_t none[32] = { 0 };
    sha_t    s;
    uint32_t i;

    sha_begin(&s);
    sha_add(&s, p, len);
    (void)sha_is(&s, none);
    for (i = 0; i < 32u; i++) g_want[i] = (uint8_t)(s.h[i / 4u] >> (24u - 8u * (i & 3u)));
}
static void begin(void)
{
    chip_sim_init(&g_sim);
    g_cyc = g_out_n = g_big = g_pass = g_fail = g_reads = g_flip_read = 0u;
    g_stuck_window = g_short_big = 0;
    chip_sim_time(&g_sim, 1000u);
}
static void go(void) { run(); g_out[g_out_n] = '\0'; }
static int says(const char *s) { return strstr(g_out, s) != NULL; }
static int failed_once(const char *s) { return g_fail == 1u && says(s) && g_sim.boots == 0u && g_sim.violations == 0u; }

int main(int argc, char **argv)
{
    static const uint8_t abc[32] = {
        0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
        0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad };
    static const uint8_t two[32] = {
        0x24, 0x8d, 0x6a, 0x61, 0xd2, 0x06, 0x38, 0xb8, 0xe5, 0xc0, 0x26, 0x93, 0x0c, 0x3e, 0x60, 0x39,
        0xa3, 0x3c, 0xe4, 0x59, 0x64, 0xff, 0x21, 0x67, 0xf6, 0xec, 0xed, 0xd4, 0x19, 0xdb, 0x06, 0xc1 };
    uint32_t i, n, first;

    (void)argv;
    want("abc", 3u);                                    /* Pruefwerte aus FIPS 180 */
    CHECK("SHA", memcmp(g_want, abc, 32u) == 0);
    want("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56u);
    CHECK("SHA", memcmp(g_want, two, 32u) == 0);

    g_seed = 0x43362u;
    for (i = 0; i < FW_LEN / 4u; i++) g_blob[i] = rnd();
    want(g_blob, FW_LEN);

    begin(); go();                                      /* gesunder Chip */
    if (argc > 1) printf("%s", g_out);
    CHECK("gut", g_fail == 0u && g_pass == 11u && g_uploads == 1u && says("Uploads 1, Uebertragungen 106"));
    CHECK("gut", g_sim.violations == 0u && g_sim.boots == 0u && g_sim.reset[0] == 1u);
    CHECK("gut", g_sim.ram_writes == 120u + 106u);      /* einmal vorbelegen, einmal laden */
    CHECK("gut", memcmp(g_sim.ram, g_blob, FW_LEN) == 0);
    for (i = FW_LEN, n = 0; i < FW_BUS; i++) n += g_sim.ram[i] != 0u;
    for (i = FW_BUS; i < CHIP_RAM; i += 4u) { uint32_t v; memcpy(&v, g_sim.ram + i, 4u); n += v != pattern(i); }
    CHECK("gut", n == 0u);

    g_blob[FW_LEN / 8u] ^= 1u;                          /* falsche Datei im STM32: der Chip wird nicht angefasst */
    begin(); go();
    CHECK("falsche Datei", g_fail == 1u && g_pass == 0u && g_sim.power_ups == 0u && g_sim.ops == 0u);
    g_blob[FW_LEN / 8u] ^= 1u;

    for (i = 121u; i <= 226u; i += STEP) {                    /* gekipptes Bit in jeder der 106 Upload-Uebertragungen */
        begin(); g_sim.corrupt_ram_write = (int)i; go();
        CHECK("Bitfehler Upload", failed_once(", falsch 1, zuerst bei") && !says("[7]"));
    }
    begin(); g_sim.corrupt_ram_write = 120; go();       /* Bitfehler hinter der Firmware */
    CHECK("Bitfehler dahinter", failed_once("falsche Worte 1"));
    begin(); g_sim.corrupt_ram_write = 1; go();         /* Vorbelegung unter der Firmware wird ueberschrieben */
    CHECK("Vorbelegung", g_fail == 0u);

    begin(); go(); n = g_reads;                         /* Lesefehler in jedem Zugriff beider Durchgaenge und dahinter */
    CHECK("Lesezugriffe", n > 2u * 210u);
    for (i = 1; i <= n; i += STEP) {
        begin(); g_flip_read = i; go();
        CHECK("Lesefehler", g_fail == 1u && (i > 210u || !says("[7]")));
    }

    begin(); g_stuck_window = 1; go();
    CHECK("Fenster", g_fail == 1u && g_sim.ram_writes == 0u);
    begin(); g_sim.cores_running = 1; go();
    CHECK("Kerne laufen", failed_once("FEHLT beide Kerne") && g_sim.ram_writes == 0u);
    begin(); g_sim.wrong_chip = 1; go();
    CHECK("falscher Chip", failed_once("FEHLT Chip antwortet") && g_sim.ram_writes == 0u);
    begin(); g_sim.no_card = 1; go();
    CHECK("keine Karte", g_fail == 1u && g_sim.ops == 0u);
    begin(); g_sim.bus_needs_alp = 1; go();
    CHECK("Takt endet", failed_once("FEHLT Testmuster") && g_uploads == 0u);

    begin(); (void)upload(); g_out_n = 0u;              /* hoechstens ein Upload je Lauf */
    n = g_sim.ops;
    CHECK("zweiter Upload", upload() == 0 && g_sim.ops == n);

    /* Ein Busfehler an jeder Stelle nach dem Anlauf beendet den Test, ohne Wiederholung */
    begin(); sdio_pins(1);
    { uint32_t id, st, us; CHECK("Anlauf", bring_up(0, &id, &st, &us) == 0u); }
    first = g_sim.ops + 1u;
    begin(); go(); n = g_sim.ops;
    for (i = first; i <= n; i += STEP) {
        begin(); g_sim.bus_fail_at = i; g_sim.bus_fail_n = 1u; go();
        CHECK("Busfehler", g_fail >= 1u && g_uploads <= 1u && g_sim.ops <= n && g_sim.boots == 0u);
        CHECK("sofortiges Ende", g_sim.ops <= i + 64u);      /* hoechstens noch die Kernzustaende lesen */
    }
    printf("schritt_b: %d bestanden, %d fehlgeschlagen\n", t_pass, t_fail);
    return t_fail != 0;
}
