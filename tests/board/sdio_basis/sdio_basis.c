/*
 * sdio_basis.c - SDIO-Basistest STM32F412 <-> BCM43362 auf dem AZ3166. Laeuft nur im RAM.
 *
 * Polling ohne DMA, ohne Interrupts, HSI 16 MHz. Kein Firmware-Upload, kein Funk, kein Flash-Zugriff.
 * Pins: CLK PC12, CMD PD2, D0..D2 PC8..PC10, D3 PB5 (alle AF12), Reset PA9 aktiv low, PA8 fest low.
 * Pinquelle: MXCHIP/mico-os, Commit 9b09de78, board/AZ3166 (nur gelesen, nichts uebernommen).
 * Registerlage: RM0402. Ausgabe: USART6 (PA11), 115200 Bd.
 */
#define RAMBASE  0x10000u        /* Testbereich im Chip-RAM */
#define BUFW     256u            /* 1024 Byte */
#include "../common/sdio_hw.h"
#include "../common/sdio_card.h"

/* --- Tests --- */

static void dump(const char *n, uint32_t base, uint32_t len)
{
    uint32_t i, v, rc;

    for (i = 0; i < len; i++) {
        if ((i & 15u) == 0u) { if (i) nl(); ps("  "); ps(n); px(base + i, 5); ps(":"); }
        rc = cmd52(0, 0u, base + i, 0, &v);
        if (rc) { ps(" !"); px(rc, 8); } else { ps(" "); px(v, 2); }
    }
    nl();
}
static void cis(const char *n, uint32_t reg)
{
    uint32_t p = rd1(0, reg) | rd1(0, reg + 1u) << 8 | rd1(0, reg + 2u) << 16, i, j, code, len;

    ps("  "); ps(n); kx(" CIS bei ", p, 5); nl();
    if (p < 0x1000u || p > 0x17FFFu) return;
    for (i = 0; i < 24u; i++) {
        code = rd1(0, p);
        if (code == 0xFFu || code > 0xFFu) break;
        if (code == 0u) { p++; continue; }
        len = rd1(0, p + 1u);
        kx("    Tupel ", code, 2); kv(" Laenge ", len); ps(":");
        for (j = 0; j < len && j < 40u; j++) { ps(" "); px(rd1(0, p + 2u + j), 2); }
        nl();
        p += 2u + len;
    }
}

static void regs_test(void)
{
    static const uint8_t pat[] = { 0x40, 0x00, 0x55, 0x2A, 0xFF, 0x01 };
    uint32_t i, v = 0, rc, bad = 0, n = 0, t;

    for (i = 0; i < 600u; i++) {
        uint32_t w = pat[i % sizeof pat];
        rc = cmd52(1, 0u, 0x110u, w, 0);
        if (!rc) rc = cmd52(0, 0u, 0x110u, 0, &v);
        n++;
        if (rc || v != w) { if (bad++ < 3u) { kx("  Abweichung soll=", w, 2); kx(" ist=", v, 2); kx(" rc=", rc, 8); nl(); } }
    }
    (void)cmd52(1, 0u, 0x110u, 64u, 0);
    kv("  CMD52 schreiben+lesen: ", n); kv(" Paare, Abweichungen ", bad); nl();
    check("Register F0 0x110 reproduzierbar", bad == 0u);
    t = CYCCNT;
    for (i = 0, bad = 0; i < 1000u; i++) { rc = cmd52(0, 0u, 0x00u, 0, &v); if (rc) bad++; }
    kv("  1000 x CMD52 lesen: us=", us_since(t)); kv(" Fehler=", bad); nl();
    check("1000 CMD52 ohne Fehler", bad == 0u);
}

static void id_test(uint32_t id)
{
    uint32_t i, v, rc, bad = 0, b = 0;

    kx("  Kennung 0x18000000 = ", id, 8); kv("  untere 16 Bit = ", id & 0xFFFFu); nl();
    check("Chip-Kennung 43362", (id & 0xFFFFu) == 43362u);
    for (i = 0; i < 1000u; i++) { rc = cmd53(0, 1u, 0x8000u, &v, 4u, 0, 0); if (rc || v != id) bad++; }
    kv("  1000 x CMD53 4 Byte: Abweichungen ", bad); nl();
    check("Kennung reproduzierbar", bad == 0u);
    for (i = 0, rc = 0; i < 4u; i++) b |= rd1(1u, i) << (8u * i);
    kx("  Kennung ueber CMD52 einzeln = ", b, 8); nl();
    v = 0;
    rc = cmd53(0, 1u, 0x0000u, &v, 4u, 0, 0);
    kx("  ohne 32-Bit-Kennung (Adresse 0x0000): rc=", rc, 8); kx(" Wert=", v, 8); nl();
    rc = cmd52(1, 1u, 0x1000Eu, 0u, 0);         /* Reihenfolge wie im Treiber: ALP-Anforderung weg, dann Zugriff */
    if (!rc) rc = cmd52(1, 1u, 0x1000Fu, 0u, 0);
    wait_us(1000);
    i = rd1(1u, 0x1000Eu);
    if (!rc) rc = cmd53(0, 1u, 0x8000u, &v, 4u, 0, 0);
    kx("  nach CSR=0 (wie Treiber): CSR=", i, 2); kx(" rc=", rc, 8); kx(" Kennung=", v, 8); nl();
    check("Kennung lesbar nach CSR=0", rc == 0u && v == id);
}

static void cores(const char *n)
{
    static const uint32_t a[] = { 0x18103408u, 0x18103800u, 0x18104408u, 0x18104800u, 0x18000508u, 0x18002020u };
    uint32_t i, v, rc;

    ps("  Kerne "); ps(n); ps(":");
    for (i = 0; i < 6u; i++) { rc = sb_rd(a[i], &v); ps(" "); px(a[i], 8); ps("="); if (rc) { ps("!"); px(rc, 8); } else px(v, 8); }
    nl();
}

static void ram_case(uint32_t div, int wide, uint32_t len, int blk, uint32_t rounds)
{
    uint32_t i, k, rc, wr_err = 0, rd_err = 0, cmp = 0, first = 0, tw = 0, tr = 0, t, addr;

    for (i = 0; i < rounds; i++) {
        addr = RAMBASE + (i % 8u) * 1024u;
        for (k = 0; k < len / 4u; k++) { g_a[k] = rnd(); g_b[k] = 0u; }
        t = CYCCNT;
        rc = cmd53(1, 1u, addr & 0x7FFFu, g_a, len, blk, 0);
        tw += CYCCNT - t;
        if (rc) { wr_err++; if (!first) first = rc; (void)cmd52(1, 0u, 6u, 1u, 0); continue; }
        t = CYCCNT;
        rc = cmd53(0, 1u, addr & 0x7FFFu, g_b, len, blk, 0);
        tr += CYCCNT - t;
        if (rc) { rd_err++; if (!first) first = rc; (void)cmd52(1, 0u, 6u, 1u, 0); continue; }
        for (k = 0; k < len / 4u; k++) if (g_a[k] != g_b[k]) { cmp++; break; }
        kick();
    }
    kv("  ", 16000u / (div + 2u)); kv(" kHz ", wide ? 4u : 1u); ps(blk ? " Bit Block " : " Bit Byte "); pd(len);
    kv(" B x", rounds); kv(": Schreibfehler ", wr_err); kv(" Lesefehler ", rd_err); kv(" ungleich ", cmp);
    kx(" erster rc=", first, 8); kv(" us/W ", tw / 16u / rounds); kv(" us/R ", tr / 16u / rounds); nl();
    if (wr_err | rd_err | cmp) g_fail++; else g_pass++;
}

static void show(const char *n, uint32_t rc, uint32_t t)
{
    uint32_t us = us_since(t);

    ps("  "); ps(n); kx(": rc=", rc, 8); kx(" Antwort=", g_resp, 8); kv(" us=", us); nl();
}
static int alive(void)
{
    uint32_t v, rc = cmd52(0, 0u, 0u, 0, &v);

    return rc == 0u;
}

static void errors(uint32_t id)
{
    uint32_t t, rc, v, us;

    g_resp = 0; t = CYCCNT; rc = cmd52(0, 7u, 0u, 0, &v); show("CMD52 Funktion 7 (gibt es nicht)", rc, t);
    check("danach ansprechbar", alive());
    g_resp = 0; t = CYCCNT; rc = cmd52(0, 0u, 0x1FFFFu, 0, &v); show("CMD52 F0 Adresse 0x1FFFF", rc, t);
    check("danach ansprechbar", alive());
    g_resp = 0; t = CYCCNT; rc = cmd(17u, 0u, 1, 1); show("CMD17 (kein SDIO-Befehl)", rc, t);
    g_resp = 0; t = CYCCNT; rc = cmd52(0, 0u, 0u, 0, &v); show("erster CMD52 danach", rc, t);
    check("danach ansprechbar", alive());

    g_resp = 0; t = CYCCNT; rc = cmd(7u, 0u, 1, 1); show("CMD7 mit RCA 0 (abwaehlen)", rc, t);
    g_resp = 0; t = CYCCNT; rc = cmd52(0, 0u, 0u, 0, &v); show("CMD52 an abgewaehlte Karte", rc, t);
    check("abgewaehlt: kein Erfolg gemeldet", rc != 0u);
    rc = cmd(7u, g_rca, 1, 1);
    check("wieder ausgewaehlt und ansprechbar", rc == 0u && alive());

    kx("  IOEN=", rd1(0, 2u), 2); kx(" IORDY=", rd1(0, 3u), 2); nl();
    g_resp = 0; g_dto = 8000u; t = CYCCNT; rc = cmd53(0, 2u, 0u, g_b, 64u, 0, 0); show("CMD53 Funktion 2, nicht bereit", rc, t);
    (void)cmd52(1, 0u, 6u, 2u, 0);
    check("Funktion 2: kein Erfolg gemeldet", rc != 0u);
    check("danach ansprechbar", alive());

    (void)window(RAMBASE);
    g_resp = 0; g_dto = 1u; t = CYCCNT; rc = cmd53(0, 1u, 0u, g_b, 64u, 1, 0); show("CMD53 mit Datenfrist 1 Takt", rc, t);
    (void)cmd52(1, 0u, 6u, 1u, 0);
    g_dto = 400000u;
    check("Datenfrist gemeldet", (rc & DTIMEOUT) != 0u);
    wait_us(2000);
    rc = cmd53(0, 1u, 0u, g_b, 64u, 1, 0);
    check("nach Abbruch: naechster Blockzugriff ok", rc == 0u);

    g_resp = 0; t = CYCCNT; rc = cmd53(0, 1u, 0u, g_b, 1024u, 1, 1); show("CMD53 1024 B, FIFO nicht geleert", rc, t);
    (void)cmd52(1, 0u, 6u, 1u, 0);
    check("FIFO-Ueberlauf gemeldet", (rc & RXOVERR) != 0u);
    wait_us(2000);
    rc = cmd53(0, 1u, 0u, g_b, 64u, 1, 0);
    check("nach Abbruch: naechster Blockzugriff ok", rc == 0u);

    clk(DIV_400K, 0);                           /* Host 1 Bit, Chip 4 Bit */
    g_resp = 0; g_dto = 8000u; t = CYCCNT; rc = cmd53(0, 1u, 0u, g_b, 64u, 1, 0); show("Busbreite ungleich (Host 1, Chip 4 Bit)", rc, t);
    (void)cmd52(1, 0u, 6u, 1u, 0);
    check("falsche Busbreite gemeldet", rc != 0u);
    clk(DIV_400K, 1);
    g_dto = 400000u;
    wait_us(2000);
    rc = sb_rd(0x18000000u, &v);
    check("Breite wieder gleich: Kennung ok", rc == 0u && v == id);

    chip_reset(1);
    wait_us(1000);
    g_resp = 0; t = CYCCNT; rc = cmd52(0, 0u, 0u, 0, &v); show("CMD52, Chip im Reset", rc, t);
    check("Chip im Reset: Befehlsfrist", rc == CTIMEOUT);
    g_resp = 0; t = CYCCNT; rc = cmd53(0, 1u, 0u, g_b, 64u, 1, 0); show("CMD53, Chip im Reset", rc, t);
    check("CMD53 im Reset: Befehlsfrist", rc == CTIMEOUT);
    clk(DIV_400K, 0);
    rc = enumerate(50u, &us, &v);
    kx("  Kartensuche im Reset, Frist 50 ms: rc=", rc, 8); kv(" ms=", us); kv(" Versuche=", v); nl();
    check("keine Karte gemeldet", rc != 0u);
}

static void reinit(uint32_t id)
{
    uint32_t i, rc, v, stage, us, lo = 0xFFFFFFFFu, hi = 0, bad = 0, ms, tries, t;

    for (i = 0; i < 50u; i++) {
        rc = bring_up(0, &v, &stage, &us);
        if (rc || v != id) {
            if (bad++ < 5u) { kv("  Lauf ", i); kv(" Schritt ", stage); kx(" rc=", rc, 8); kx(" Kennung=", v, 8); nl(); }
            continue;
        }
        if (us < lo) lo = us;
        if (us > hi) hi = us;
    }
    kv("  50 x Reset ueber PA9: Fehler ", bad); kv(" Zeit Reset bis Kennung us min ", lo); kv(" max ", hi); nl();
    check("50 Re-Initialisierungen ueber PA9", bad == 0u);

    for (i = 0, bad = 0, lo = 0xFFFFFFFFu, hi = 0; i < 20u; i++) {
        clk(DIV_400K, 0);
        t = CYCCNT;
        rc = cmd52(1, 0u, 6u, 8u, 0);           /* CCCR 0x06 Bit 3: Karte zuruecksetzen, ohne PA9 */
        if (i == 0u) { kx("  erster Soft-Reset: rc=", rc, 8); nl(); }
        wait_us(1000);
        rc = enumerate(500u, &ms, &tries);
        stage = 1u;
        if (!rc) { stage = 2u; rc = cmd52(1, 0u, 2u, 2u, 0); }
        if (!rc) { stage = 3u; rc = wait_bit(0u, 3u, 2u, 1000000u, &v); }
        if (!rc) { stage = 4u; rc = cmd52(1, 1u, 0x1000Eu, 0x29u, 0); }
        if (!rc) rc = wait_bit(1u, 0x1000Eu, 0x40u, 100000u, &v);
        if (!rc) { stage = 5u; rc = sb_rd(0x18000000u, &v); }
        us = us_since(t);
        if (rc || v != id) {
            if (bad++ < 3u) { kv("  Lauf ", i); kv(" Schritt ", stage); kx(" rc=", rc, 8); kx(" Wert=", v, 8); nl(); }
            continue;
        }
        if (us < lo) lo = us;
        if (us > hi) hi = us;
    }
    kv("  20 x Soft-Reset ueber CCCR: Fehler ", bad); kv(" us min ", lo); kv(" max ", hi); nl();
    check("20 Re-Initialisierungen ueber CCCR", bad == 0u);
}

static void run(void)
{
    static const uint8_t divs[] = { 38, 14, 6, 2, 0 };      /* 400 kHz, 1, 2, 4, 8 MHz */
    static const uint16_t bytes[] = { 4, 8, 16, 32, 64 };
    static const uint16_t blocks[] = { 64, 128, 256, 512, 1024 };
    uint32_t *p, sum = 0, rc, id = 0, stage = 0, us = 0, i, j, w, v;

    for (p = __image_start; p < __image_end; p++) sum += *p;
    ps("\r\n=== SDIO-Basistest AZ3166, RAM-Programm\r\n");
    kx("  Abbildsumme=", sum, 8); kv(" Byte=", (uint32_t)((char *)__image_end - (char *)__image_start));
    kx(" IDCODE=", R(0xE0042000u), 8); kx(" RCC_CSR=", RCC_CSR, 8); kx(" RCC_CFGR=", RCC_CFGR, 8); nl();

    ps("[1] Leitungen (CLK CMD D0 D1 D2 D3)\r\n");
    kx("  Chip im Reset: Pull-up ", levels(1u), 2); kx(" Pull-down ", levels(2u), 2); nl();
    chip_reset(0);
    wait_us(100000);
    kx("  Reset frei   : Pull-up ", levels(1u), 2); kx(" Pull-down ", levels(2u), 2); nl();
    sdio_pins(1);
    host_on();

    ps("[2] Erkennung, 400 kHz, 1 Bit\r\n");
    rc = bring_up(1, &id, &stage, &us);
    kx("  Ergebnis rc=", rc, 8); kv(" Schritt ", stage); kv(" us=", us); nl();
    check("Chip antwortet", rc == 0u);
    if (rc) {
        ps("  Abbruch: ohne Karte sind die weiteren Tests sinnlos\r\n");
        return;
    }
    ps("[3] CCCR und FBR\r\n");
    dump("CCCR ", 0x000u, 0x18u);
    dump("CCCR ", 0x0F0u, 0x04u);
    dump("FBR1 ", 0x100u, 0x13u);
    dump("FBR2 ", 0x200u, 0x13u);
    cis("Karte", 0x009u);
    cis("Funktion 1", 0x109u);
    cis("Funktion 2", 0x209u);
    ps("[4] Register\r\n");
    regs_test();
    (void)window(0x18000000u);
    id_test(id);
    (void)cmd52(1, 1u, 0x1000Eu, 0x29u, 0);
    (void)wait_bit(1u, 0x1000Eu, 0x40u, 100000u, &us);
    cores("nach Reset");

    ps("[5] Byte- und Blockzugriffe auf das Chip-RAM (Testmuster, keine Firmware)\r\n");
    rc = core_stop(0x18103000u);
    if (!rc) rc = core_start(0x18104000u);
    kx("  ARM anhalten, RAM-Kern starten: rc=", rc, 8); nl();
    cores("danach");
    for (w = 0; w < 2u; w++) {
        rc = cmd52(0, 0u, 7u, 0, &v);
        if (!rc) rc = cmd52(1, 0u, 7u, (v & ~3u) | (w ? 2u : 0u), 0);
        kx("  Busbreite setzen rc=", rc, 8); kx(" CCCR 0x07=", rd1(0, 7u), 2); nl();
        for (i = 0; i < sizeof divs; i++) {
            clk(divs[i], (int)w);
            (void)window(RAMBASE);
            for (j = 0; j < 5u; j++) ram_case(divs[i], (int)w, bytes[j], 0, 50u);
            for (j = 0; j < 5u; j++) ram_case(divs[i], (int)w, blocks[j], 1, 50u);
        }
    }
    ps("[6] Fehlerpfade, 4 Bit, 8 MHz\r\n");
    clk(0u, 1);
    rc = sb_rd(0x18000000u, &v);
    check("Kennung bei 8 MHz, 4 Bit", rc == 0u && v == id);
    errors(id);
    ps("[7] Re-Initialisierung ohne Board-Neustart\r\n");
    reinit(id);
}

#include "../common/sdio_start.h"
