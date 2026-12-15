/*
 * test_schritt_a.c - Ablauf des Board-Testprogramms tests/board/fw_upload/schritt_a.c gegen den simulierten Chip.
 * Prueft, dass es am gesunden Chip besteht und Fehler meldet. SDIO-Host, FIFO und Takt sind hier nicht nachgebildet.
 */
#define SCHRITT_A_HOST
#include "../board/fw_upload/schritt_a.c"

static int t_fail, t_pass;
#define CHECK(n, c) do { if (c) t_pass++; else { t_fail++; printf("FAIL %s: %s (Zeile %d)\n", n, #c, __LINE__); } } while (0)

static void begin(void)
{
    chip_sim_init(&g_sim);
    g_cyc = g_out_n = g_big = g_pass = g_fail = 0u;
    g_stuck_window = g_short_big = 0;
    g_seed = 0x43362u;
    chip_sim_time(&g_sim, 1000u);
}
static void go(void) { run(); g_out[g_out_n] = '\0'; }
static int says(const char *s) { return strstr(g_out, s) != NULL; }

int main(int argc, char **argv)
{
    uint32_t i, n, w;
    char    *p;

    (void)argv;
    begin(); go();                                      /* wie auf dem Board: 10 Pruefungen, Variante 1 */
    if (argc > 1) printf("%s", g_out);
    CHECK("gut", g_fail == 0u && g_pass == 10u && says("VARIANTE 1") && says("ohne Anforderung\r\n"));
    for (i = 0, n = 0; (p = strstr(g_out + i, "CSR danach=0x40")) != NULL; i = (uint32_t)(p - g_out) + 1u) n++;
    CHECK("gut", n == 10u && !says("CSR danach=0x00") && says("rc=0x00000000 CSR=0x40\r\nERGEBNIS A1"));
    CHECK("gut", g_sim.violations == 0u && g_sim.boots == 0u && g_sim.reset[0] == 1u);
    CHECK("gut", g_big > 2u * (100u + 11u * 120u));     /* A2 und A3 je zweimal mit 2048 Byte */
    for (i = 0, n = 0; i < CHIP_RAM / 4u; i++) {        /* letztes Muster steht im ganzen RAM */
        uint32_t v;
        memcpy(&v, g_sim.ram + 4u * i, 4u);
        n += v == pattern(4u, 4u * i);
    }
    CHECK("gut", n == CHIP_RAM / 4u);
    w = g_sim.ram_writes;

    begin(); g_sim.bus_needs_alp = 1; go();             /* Gegenfall: Chip braucht die Anforderung */
    CHECK("Variante 2", g_fail == 0u && g_pass == 8u && says("VARIANTE 2") && !says("[A3] ganzes Chip-RAM, ohne"));
    CHECK("Variante 2", g_sim.violations == 0u);

    begin(); g_stuck_window = 1; go();                  /* Fenster falsch: schon die Kerne stimmen nicht, kein RAM-Zugriff */
    CHECK("Fenster", g_fail == 1u && !says("[A1]") && g_sim.ram_writes == 0u);

    begin(); g_short_big = 1; go();
    CHECK("2048", g_fail != 0u && says("VARIANTE 2") && says("FEHLT 50 Runden"));

    for (i = 0; i < 7u; i++) {                          /* ein gekipptes Bit an jeder Stelle des Ablaufs */
        uint32_t at[7];
        at[0] = 1u; at[1] = 10u; at[2] = 40u;           /* A1: Einzelfaelle und Dauerlauf */
        at[3] = w - 1250u; at[4] = w - 900u;            /* mit Anforderung: A2, A3 */
        at[5] = w - 620u;  at[6] = w;                   /* ohne Anforderung: A2, A3 letzter Block */
        begin(); g_sim.corrupt_ram_write = (int)at[i]; go();
        CHECK("Bitfehler", i < 3u ? says("VARIANTE 2") && g_fail == 0u : says("VARIANTE 1") && g_fail == 1u);
    }
    begin(); g_sim.no_card = 1; go();
    CHECK("keine Karte", g_fail == 1u && g_pass == 0u && g_sim.ops == 0u);
    begin(); g_sim.wrong_chip = 1; go();
    CHECK("falscher Chip", g_fail == 1u && !says("[2]"));
    begin(); g_sim.cores_running = 1; go();
    CHECK("Kerne laufen", g_fail == 1u && !says("[A1]") && g_sim.ram_writes == 0u);

    /* Ein einzelner Busfehler an beliebiger Stelle nach dem Anlauf hat immer eine Folge. Der Anlauf selbst
     * fragt Bereitschaft wiederholt ab und darf einen einzelnen Fehler ueberstehen. */
    begin(); sdio_pins(1);
    { uint32_t id, st, us; CHECK("Anlauf", bring_up(0, &id, &st, &us) == 0u); }
    i = g_sim.ops + 1u;
    begin(); go(); n = g_sim.ops;
    for (; i <= n; i += 7u) {
        begin(); g_sim.bus_fail_at = i; g_sim.bus_fail_n = 1u; go();
        w = g_fail != 0u || says("VARIANTE 2");
        if (!w) { printf("  Busfehler bei Zugriff %lu von %lu ohne Folge\n", (unsigned long)i, (unsigned long)n); }
        CHECK("Busfehler", w);
    }
    printf("schritt_a: %d bestanden, %d fehlgeschlagen\n", t_pass, t_fail);
    return t_fail != 0;
}
