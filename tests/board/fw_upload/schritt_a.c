/*
 * schritt_a.c - Schritt A aus PLAN.md: Takt ohne Anforderung, 2048-Byte-Bloecke, ganzes Chip-RAM.
 *
 * Laeuft nur im RAM des STM32F412. Enthaelt keine Herstellerdatei: geschrieben werden nur Testmuster.
 * Der ARM-Kern des Chips bleibt im Reset. Nach dem ersten unerwarteten Busfehler eines Abschnitts endet er.
 * Auf dem Host laeuft derselbe Ablauf gegen den simulierten Chip (tests/host/test_schritt_a.c).
 */
#define BUFW     512u            /* 2048 Byte */
#ifdef SCHRITT_A_HOST
#include "schritt_a_host.h"
#else
#include "../common/sdio_hw.h"
#endif
#include "../common/sdio_card.h"

#define CHIP_RAM  0x3C000u       /* 240 KB: 7 Fenster zu 32 KB und ein halbes */
#define BLOCK     2048u
#define ARM_CORE  0x18103000u
#define RAM_CORE  0x18104000u
#define CSR       0x1000Eu
#define E_CMP     0x40000000u    /* Daten ungleich */

/* Anders als wait_bit() gilt hier schon ein einzelner Busfehler als Fehler. */
static int alp_on(void)
{
    uint32_t t, v = 0, rc = cmd52(1, 1u, CSR, 0x29u, 0);

    for (t = CYCCNT; rc == 0u && us_since(t) < 100000u; ) {
        rc = cmd52(0, 1u, CSR, 0, &v);
        if (rc == 0u && (v & 0x40u)) return 1;
    }
    kx("  ALP-Takt: rc=", rc, 8); kx(" CSR=", v, 2); nl();
    return 0;
}
static uint32_t alp_off(void) { return cmd52(1, 1u, CSR, 0u, 0); }

/* --- Kerne --- */

static int cores_are(const char *n, uint32_t ai, uint32_t ar, uint32_t ri, uint32_t rr)
{
    uint32_t v[4] = { 0, 0, 0, 0 }, rc;

    rc = sb_rd(ARM_CORE + 0x408u, &v[0]);
    if (!rc) rc = sb_rd(ARM_CORE + 0x800u, &v[1]);
    if (!rc) rc = sb_rd(RAM_CORE + 0x408u, &v[2]);
    if (!rc) rc = sb_rd(RAM_CORE + 0x800u, &v[3]);
    ps("  Kerne "); ps(n); kx(": rc=", rc, 8); kv(" ARM ", v[0]); kv("/", v[1]); kv(" RAM ", v[2]); kv("/", v[3]); nl();
    return rc == 0u && v[0] == ai && v[1] == ar && v[2] == ri && v[3] == rr;
}

/* --- A1: Zugriffe ohne Taktanforderung --- */

static void fill(uint32_t words) { uint32_t i; for (i = 0; i < words; i++) g_a[i] = rnd(); }
static uint32_t differ(uint32_t words)
{
    uint32_t i, n = 0;

    for (i = 0; i < words; i++) n += g_a[i] != g_b[i];
    return n;
}

/* Fenster vorher setzen, Anforderung zuruecknehmen, ms warten. csr_first=0: der erste Zugriff danach ist
 * das Schreiben ins RAM, nichts anderes kann den Takt vorher geweckt haben. 0 = alles richtig */
static uint32_t idle_case(uint32_t id, uint32_t ms, int csr_first)
{
    uint32_t rc, rr = 0, ri = 0, v = 0, before = 0xFFFFu, after, bad = 0;

    fill(256u);
    if (!alp_on() || window(0x10000u)) { ps("  Vorbereitung gescheitert\r\n"); return E_SOFT; }
    rc = alp_off();
    if (rc) { kx("  Ruecknahme rc=", rc, 8); nl(); return rc; }
    wait_us(ms * 1000u);
    if (csr_first) { before = rd1(1u, CSR); if (before > 0xFFu) ri = E_SOFT; }
    rc = cmd53(1, 1u, 0u, g_a, 1024u, 1, 0);
    if (!rc) rr = cmd53(0, 1u, 0u, g_b, 1024u, 1, 0);
    if (!rc && !rr) bad = differ(256u);
    after = rd1(1u, CSR);
    if (after > 0xFFu) ri = E_SOFT;
    if (!rc && !rr && !ri) ri = sb_rd(0x18000000u, &v);
    kv("  nach ", ms); ps(csr_first ? " ms, CSR zuerst" : " ms, RAM zuerst");
    if (csr_first) kx(": CSR=", before, 2); else ps(":         ");
    kx(" schreiben=", rc, 8); kx(" lesen=", rr, 8); kv(" ungleich ", bad); kx(" Kennung=", v, 8); kx(" CSR danach=", after, 2); nl();
    if (rc | rr | ri) {
        (void)cmd52(1, 0u, 6u, 1u, 0);          /* Uebertragung abbrechen, damit der naechste Fall sauber beginnt */
        return rc | rr | ri;
    }
    return bad || v != id ? E_CMP : 0u;
}

/* Eine Sekunde Bloecke ohne Anforderung, alle 8 Bloecke 20 ms Pause */
static uint32_t idle_run(void)
{
    uint32_t t, n = 0, rc, v;

    if (!alp_on() || window(0x10000u) || alp_off()) return E_SOFT;
    wait_us(500000);
    t = CYCCNT;
    do {
        fill(BUFW);
        rc = cmd53(1, 1u, (n % 16u) * BLOCK, g_a, BLOCK, 1, 0);
        if (!rc) rc = cmd53(0, 1u, (n % 16u) * BLOCK, g_b, BLOCK, 1, 0);
        if (!rc && differ(BUFW)) rc = E_CMP;
        n++;
        if (n % 8u == 0u) wait_us(20000);
    } while (!rc && us_since(t) < 1000000u);
    v = rd1(1u, CSR);
    if (!rc && v > 0xFFu) rc = E_SOFT;
    kv("  Dauerlauf ohne Anforderung: Bloecke ", n); kx(" rc=", rc, 8); kx(" CSR=", v, 2); nl();
    if (rc) (void)cmd52(1, 0u, 6u, 1u, 0);
    return rc;
}

/* 1 = der innere Bus arbeitet auch ohne Anforderung */
static int clock_test(uint32_t id)
{
    static const uint16_t ms[] = { 2, 10, 50, 100, 500 };
    uint32_t i, bad = 0;

    for (i = 0; i < 10u; i++) bad += idle_case(id, ms[i / 2u], (int)(i & 1u)) != 0u;
    if (bad == 0u) bad += idle_run() != 0u;
    return bad == 0u;
}

/* --- A2: 2048-Byte-Bloecke --- */

static int block_test(void)
{
    uint32_t i, a, rc = 0, tw = 0, tr = 0, t, bad = 0;

    for (i = 0; i < 50u && rc == 0u; i++) {
        a = (i * 7u * BLOCK) % CHIP_RAM;        /* 50 verschiedene Plaetze, auch am Fensterende */
        fill(BUFW);
        rc = window(a);
        t = CYCCNT;
        if (!rc) rc = cmd53(1, 1u, a & 0x7FFFu, g_a, BLOCK, 1, 0);
        tw += CYCCNT - t;
        t = CYCCNT;
        if (!rc) rc = cmd53(0, 1u, a & 0x7FFFu, g_b, BLOCK, 1, 0);
        tr += CYCCNT - t;
        if (!rc) bad += differ(BUFW) != 0u;
        if (!rc) {                              /* Gegenprobe: in der schon geprueften Laenge lesen */
            rc = cmd53(0, 1u, a & 0x7FFFu, g_b, 1024u, 1, 0);
            if (!rc) rc = cmd53(0, 1u, (a & 0x7FFFu) + 1024u, g_b + 256, 1024u, 1, 0);
            if (!rc) bad += differ(BUFW) != 0u;
        }
        if (rc) { kv("  Runde ", i); kx(" Chip-Adresse ", a, 5); kx(" rc=", rc, 8); nl(); }
    }
    kv("  2048 B, Runden ", i); kv(": ungleich ", bad); kv(" us/W ", tw / 16u / i); kv(" us/R ", tr / 16u / i); nl();
    return rc == 0u && bad == 0u && i == 50u;
}

/* --- A3: ganzes Chip-RAM --- */

static const char *const k_pat[] = { "Adresse", "Adresse invertiert", "55/AA", "AA/55", "gestreut" };
static uint32_t pattern(uint32_t k, uint32_t a)
{
    switch (k) {
    case 0u: return a;
    case 1u: return ~a;
    case 2u: return (a & 4u) ? 0xAAAAAAAAu : 0x55555555u;
    case 3u: return (a & 4u) ? 0x55555555u : 0xAAAAAAAAu;
    default: a = (a ^ 0x43362000u) * 0x9E3779B1u; return a ^ a >> 15;
    }
}

/* Alles schreiben oder alles lesen und vergleichen. Gibt die Zahl falscher Worte zurueck, rc getrennt. */
static uint32_t ram_pass(uint32_t k, int wr, uint32_t *rc)
{
    uint32_t a, i, v, bad = 0, t = CYCCNT;

    *rc = 0u;
    for (a = 0; a < CHIP_RAM; a += BLOCK) {
        if ((a & 0x7FFFu) == 0u) *rc = window(a);
        if (wr) for (i = 0; i < BUFW; i++) g_a[i] = pattern(k, a + 4u * i);
        if (*rc == 0u) *rc = cmd53(wr, 1u, a & 0x7FFFu, wr ? g_a : g_b, BLOCK, 1, 0);
        if (*rc) { ps(wr ? "    Schreiben" : "    Lesen"); kx(": Chip-Adresse ", a, 5); kv(" Block ", a / BLOCK); kx(" rc=", *rc, 8); nl(); return bad; }
        for (i = 0; !wr && i < BUFW; i++) {
            v = pattern(k, a + 4u * i);
            if (g_b[i] != v && bad++ < 4u) { kx("    Chip-Adresse ", a + 4u * i, 5); kx(" soll ", v, 8); kx(" ist ", g_b[i], 8); nl(); }
        }
        kick();
    }
    ps(wr ? "    schreiben ms " : "    lesen ms "); pd(us_since(t) / 1000u); if (!wr) kv(" falsche Worte ", bad); nl();
    return bad;
}
static int ram_test(void)
{
    uint32_t k, rc, bad = 0;

    for (k = 0; k < sizeof k_pat / sizeof k_pat[0]; k++) {
        ps("  Muster "); ps(k_pat[k]); nl();
        (void)ram_pass(k, 1, &rc);
        if (rc) return 0;
        bad += ram_pass(k, 0, &rc);
        if (rc) return 0;
    }
    ps("  nach 1 s Pause erneut gelesen\r\n");
    wait_us(1000000);
    bad += ram_pass(k - 1u, 0, &rc);
    return rc == 0u && bad == 0u;
}

static void run(void)
{
    uint32_t rc, id = 0, stage = 0, us = 0, v = 0;
    int      free_clock, i;

#ifndef SCHRITT_A_HOST
    uint32_t *p, sum = 0;

    for (p = __image_start; p < __image_end; p++) sum += *p;
    ps("\r\n=== Schritt A AZ3166, RAM-Programm, keine Herstellerdatei\r\n");
    kx("  Abbildsumme=", sum, 8); kv(" Byte=", (uint32_t)((char *)__image_end - (char *)__image_start)); nl();
#endif
    sdio_pins(1);
    host_on();

    ps("[1] Anlauf\r\n");
    rc = bring_up(1, &id, &stage, &us);
    kx("  rc=", rc, 8); kv(" Schritt ", stage); kx(" Kennung=", id, 8); nl();
    check("Chip antwortet, Kennung 43362", rc == 0u && (id & 0xFFFFu) == 43362u);
    if (rc || (id & 0xFFFFu) != 43362u) return;
    rc = cmd52(0, 0u, 7u, 0, &v);
    if (!rc) rc = cmd52(1, 0u, 7u, (v & ~3u) | 2u, 0);
    clk(0u, 1);
    if (!rc) rc = sb_rd(0x18000000u, &v);
    check("8 MHz, 4 Bit", rc == 0u && v == id);
    if (rc || v != id) return;

    ps("[2] Kerne (IOCTL/RESET)\r\n");
    i = cores_are("nach Reset", 0u, 1u, 0u, 1u);
    check("beide Kerne im Reset", i);
    if (!i) return;
    rc = core_stop(ARM_CORE);
    if (!rc) rc = core_start(RAM_CORE);
    i = cores_are("vor RAM-Zugriff", 3u, 1u, 1u, 0u) && rc == 0u;
    check("ARM angehalten, RAM-Kern laeuft", i);
    if (!i) return;                             /* sonst kein Schreiben ins Chip-RAM */

    ps("[A1] RAM-Zugriff ohne Taktanforderung\r\n");
    free_clock = clock_test(id);
    ps(free_clock ? "ERGEBNIS A1: VARIANTE 1, Zugriff ohne Anforderung geht\r\n"
                  : "ERGEBNIS A1: VARIANTE 2, Zugriff braucht die Anforderung\r\n");
    i = alp_on() && sb_rd(0x18000000u, &v) == 0u && v == id;
    check("Takt angefordert, Chip ansprechbar", i);
    if (!i) return;

    for (i = 0; i < (free_clock ? 2 : 1); i++) {
        if (i == 1) {
            if (!alp_on() || alp_off()) { check("Anforderung zuruecknehmen", 0); return; }
            wait_us(10000);
        }
        ps(i ? "[A2] 2048-Byte-Bloecke, ohne Anforderung\r\n" : "[A2] 2048-Byte-Bloecke, mit Anforderung\r\n");
        check("50 Runden ohne Fehler", block_test());
        ps(i ? "[A3] ganzes Chip-RAM, ohne Anforderung\r\n" : "[A3] ganzes Chip-RAM, mit Anforderung\r\n");
        check("245760 Byte, alle Muster richtig", ram_test());
    }
    ps("[3] Abschluss\r\n");
    i = alp_on();
    check("ARM nie gestartet, RAM-Kern laeuft", cores_are("am Ende", 3u, 1u, 1u, 0u) && i);
}

#ifndef SCHRITT_A_HOST
#include "../common/sdio_start.h"
#endif
