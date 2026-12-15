/*
 * sdio_basis.c - SDIO-Basistest STM32F412 <-> BCM43362 auf dem AZ3166. Laeuft nur im RAM.
 *
 * Polling ohne DMA, ohne Interrupts, HSI 16 MHz. Kein Firmware-Upload, kein Funk, kein Flash-Zugriff.
 * Pins: CLK PC12, CMD PD2, D0..D2 PC8..PC10, D3 PB5 (alle AF12), Reset PA9 aktiv low, PA8 fest low.
 * Pinquelle: MXCHIP/mico-os, Commit 9b09de78, board/AZ3166 (nur gelesen, nichts uebernommen).
 * Registerlage: RM0402. Ausgabe: USART6 (PA11), 115200 Bd.
 */
#include <stdint.h>

#define R(a) (*(volatile uint32_t *)(a))

#define RCC         0x40023800u
#define RCC_CFGR    R(RCC + 0x08u)
#define RCC_APB2RST R(RCC + 0x24u)
#define RCC_AHB1ENR R(RCC + 0x30u)
#define RCC_APB2ENR R(RCC + 0x44u)
#define RCC_CSR     R(RCC + 0x74u)
#define RCC_DCKCFG2 R(RCC + 0x94u)
#define GPIO(p)     (0x40020000u + 0x400u * (p))
#define PA 0u
#define PB 1u
#define PC 2u
#define PD 3u
#define USART6      0x40011400u
#define IWDG_KR     R(0x40003000u)
#define DWT_CTRL    R(0xE0001000u)
#define CYCCNT      R(0xE0001004u)
#define DEMCR       R(0xE000EDFCu)
#define VTOR        R(0xE000ED08u)

#define SDIO        0x40012C00u
#define S_POWER     R(SDIO + 0x00u)
#define S_CLKCR     R(SDIO + 0x04u)
#define S_ARG       R(SDIO + 0x08u)
#define S_CMD       R(SDIO + 0x0Cu)
#define S_RESP1     R(SDIO + 0x14u)
#define S_DTIMER    R(SDIO + 0x24u)
#define S_DLEN      R(SDIO + 0x28u)
#define S_DCTRL     R(SDIO + 0x2Cu)
#define S_STA       R(SDIO + 0x34u)
#define S_ICR       R(SDIO + 0x38u)
#define S_MASK      R(SDIO + 0x3Cu)
#define S_FIFO      R(SDIO + 0x80u)

#define CCRCFAIL 0x001u
#define DCRCFAIL 0x002u
#define CTIMEOUT 0x004u
#define DTIMEOUT 0x008u
#define TXUNDERR 0x010u
#define RXOVERR  0x020u
#define CMDREND  0x040u
#define CMDSENT  0x080u
#define DATAEND  0x100u
#define TXACT    0x1000u
#define RXACT    0x2000u
#define TXFIFOHE 0x4000u
#define RXFIFOHF 0x8000u
#define RXDAVL   0x200000u
#define DATAERR  (DCRCFAIL | DTIMEOUT | TXUNDERR | RXOVERR)

/* Rueckgaben: 0 = ok; SDIO_STA-Fehlerbits; E_R5 | Antwortbits; E_SOFT = eigene Frist */
#define E_R5     0x01000000u
#define E_SOFT   0x80000000u
#define R5_ERR   0xCB00u

#define DIV_400K 38u
#define RAMBASE  0x10000u        /* Testbereich im Chip-RAM */
#define BUFW     256u            /* 1024 Byte */

extern uint32_t __image_start[], __image_end[], __bss_start[], __bss_end[], __stack_top[];

static uint32_t g_a[BUFW], g_b[BUFW];
static uint32_t g_rca, g_dto, g_seed, g_fail, g_pass, g_resp, g_ocr;

/* --- Grundlagen --- */

static void kick(void) { IWDG_KR = 0xAAAAu; }   /* ohne Wirkung, wenn der Watchdog nicht laeuft */
static uint32_t us_since(uint32_t t) { return (CYCCNT - t) / 16u; }
static void wait_us(uint32_t us)
{
    uint32_t t = CYCCNT;

    while (CYCCNT - t < us * 16u) {
        kick();
    }
}
static void putch(char c)
{
    while ((R(USART6) & 0x80u) == 0u) { }
    R(USART6 + 4u) = (uint8_t)c;
}
static void ps(const char *s) { while (*s) putch(*s++); kick(); }
static void px(uint32_t v, int n) { while (n-- > 0) putch("0123456789ABCDEF"[(v >> (4 * n)) & 15u]); }
static void pd(uint32_t v)
{
    char b[10];
    int  n = 0;

    do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) putch(b[--n]);
}
static void nl(void) { ps("\r\n"); }
static void kv(const char *k, uint32_t v) { ps(k); pd(v); }
static void kx(const char *k, uint32_t v, int n) { ps(k); ps("0x"); px(v, n); }
static void check(const char *name, int ok)
{
    ps(ok ? "  OK    " : "  FEHLT ");
    ps(name);
    nl();
    if (ok) g_pass++; else g_fail++;
}
static uint32_t rnd(void)
{
    g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5;
    return g_seed;
}

static void pin(uint32_t p, uint32_t n, uint32_t mode, uint32_t pull, uint32_t af)
{
    uint32_t g = GPIO(p), s = 2u * n, a = g + 0x20u + 4u * (n >> 3), f = 4u * (n & 7u);

    R(a) = (R(a) & ~(15u << f)) | (af << f);
    R(g + 0x0Cu) = (R(g + 0x0Cu) & ~(3u << s)) | (pull << s);
    R(g + 0x08u) = (R(g + 0x08u) & ~(3u << s)) | (2u << s);
    R(g + 0x00u) = (R(g + 0x00u) & ~(3u << s)) | (mode << s);
}
static const uint8_t k_pins[6][2] = { { PC, 12 }, { PD, 2 }, { PC, 8 }, { PC, 9 }, { PC, 10 }, { PB, 5 } };
static void sdio_pins(int on)
{
    uint32_t i;

    for (i = 0; i < 6u; i++) pin(k_pins[i][0], k_pins[i][1], on ? 2u : 0u, i == 0u ? 0u : 1u, on ? 12u : 0u);
}
static uint32_t levels(uint32_t pull)           /* Pegel CLK CMD D0 D1 D2 D3 mit eigenem Pull-up/-down */
{
    uint32_t i, v = 0;

    for (i = 0; i < 6u; i++) pin(k_pins[i][0], k_pins[i][1], 0u, pull, 0u);
    wait_us(200);
    for (i = 0; i < 6u; i++) v = v << 1 | ((R(GPIO(k_pins[i][0]) + 0x10u) >> k_pins[i][1]) & 1u);
    return v;
}
static void chip_reset(int active) { R(GPIO(PA) + 0x18u) = active ? 1u << 25 : 1u << 9; }

/* --- SDIO-Host --- */

static void clk(uint32_t div, int wide)
{
    S_CLKCR = div | 1u << 8 | (wide ? 1u << 11 : 0u);
    wait_us(20);
}
static void host_on(void)
{
    RCC_APB2RST |= 1u << 11;
    RCC_APB2RST &= ~(1u << 11);
    S_MASK = 0u;
    clk(DIV_400K, 0);
    S_POWER = 3u;
    wait_us(1000);
    g_dto = 400000u;
}

/* Befehl senden. Antwort in g_resp. crc=0: CRC-Fehler ist erwartet (CMD5, Antwort R4 ohne CRC). */
static uint32_t cmd(uint32_t idx, uint32_t arg, int resp, int crc)
{
    uint32_t t, s;

    S_ICR = CCRCFAIL | CTIMEOUT | CMDREND | CMDSENT;   /* Datenmeldungen stehen lassen */
    S_ARG = arg;
    S_CMD = idx | (resp ? 1u << 6 : 0u) | 1u << 10;
    t = CYCCNT;
    do {
        s = S_STA;
        if (CYCCNT - t > 16u * 20000u) return E_SOFT;
    } while ((s & (resp ? CMDREND | CCRCFAIL | CTIMEOUT : CMDSENT)) == 0u);
    g_resp = S_RESP1;
    if (s & CTIMEOUT) return CTIMEOUT;
    if (crc && (s & CCRCFAIL)) return CCRCFAIL;
    return 0u;
}
static uint32_t cmd52(int wr, uint32_t fn, uint32_t addr, uint32_t val, uint32_t *out)
{
    uint32_t rc = cmd(52u, (wr ? 1u << 31 : 0u) | fn << 28 | (addr & 0x1FFFFu) << 9 | (val & 0xFFu), 1, 1);

    if (rc) return rc;
    if (out) *out = g_resp & 0xFFu;
    return (g_resp & R5_ERR) ? E_R5 | (g_resp & 0xFF00u) : 0u;
}
static uint32_t rd1(uint32_t fn, uint32_t addr) { uint32_t v = 0; return cmd52(0, fn, addr, 0, &v) ? 0xFFFFu : v; }

static void data_off(void)
{
    uint32_t i;

    S_DCTRL = 0u;
    for (i = 0; i < 40u && (S_STA & RXDAVL); i++) (void)S_FIFO;
    S_ICR = 0xFFFFFFFFu;
}

/* CMD53, aufsteigende Adresse. blk: Bloecke zu 64 Byte, sonst Bytemodus mit Zweierpotenz. slow: FIFO nicht leeren. */
static uint32_t cmd53(int wr, uint32_t fn, uint32_t addr, uint32_t *buf, uint32_t len, int blk, int slow)
{
    uint32_t arg, dctrl, bs = 0, rc, s, t, n = len / 4u, i = 0;

    while ((1u << bs) < (blk ? 64u : len)) bs++;
    arg = (wr ? 1u << 31 : 0u) | fn << 28 | (blk ? 1u << 27 : 0u) | 1u << 26 | (addr & 0x1FFFFu) << 9 |
          ((blk ? len / 64u : len) & 0x1FFu);
    dctrl = 1u << 11 | bs << 4 | (wr ? 0u : 2u) | 1u;
    S_DCTRL = 0u;
    S_DTIMER = g_dto;
    S_DLEN = len;
    S_ICR = 0xFFFFFFFFu;
    if (!wr) S_DCTRL = dctrl;
    rc = cmd(53u, arg, 1, 1);
    if (rc == 0u && (g_resp & R5_ERR)) rc = E_R5 | (g_resp & 0xFF00u);
    if (rc) { data_off(); return rc; }
    if (wr) S_DCTRL = dctrl;
    t = CYCCNT;
    for (;;) {
        s = S_STA;
        if (wr) {
            if (i + 8u <= n && (s & TXFIFOHE)) {
                uint32_t *p = buf + i;
                S_FIFO = p[0]; S_FIFO = p[1]; S_FIFO = p[2]; S_FIFO = p[3];
                S_FIFO = p[4]; S_FIFO = p[5]; S_FIFO = p[6]; S_FIFO = p[7];
                i += 8u;
                continue;
            }
            if (i < n && n - i < 8u && (s & TXFIFOHE)) {    /* Rest am Stueck: 8 Plaetze sind frei */
                do { S_FIFO = buf[i++]; } while (i < n);
                continue;
            }
        } else if (!slow) {
            if (i + 8u <= n && (s & RXFIFOHF)) {
                uint32_t *p = buf + i;
                p[0] = S_FIFO; p[1] = S_FIFO; p[2] = S_FIFO; p[3] = S_FIFO;
                p[4] = S_FIFO; p[5] = S_FIFO; p[6] = S_FIFO; p[7] = S_FIFO;
                i += 8u;
                continue;
            }
            if (i < n && (s & RXDAVL) && (n - i < 8u || (s & DATAEND))) { buf[i++] = S_FIFO; continue; }
        }
        if (s & DATAERR) { data_off(); return s & DATAERR; }
        if ((s & DATAEND) && (i == n || slow) && !(s & (TXACT | RXACT))) { data_off(); return 0u; }
        if (CYCCNT - t > 16u * 500000u) { data_off(); return E_SOFT; }
    }
}

/* --- Karte --- */

static uint32_t enumerate(uint32_t limit_ms, uint32_t *ms, uint32_t *tries)
{
    uint32_t t = CYCCNT, rc, i, n = 0;

    for (;;) {
        (void)cmd(0u, 0u, 0, 0);
        rc = cmd(5u, 0u, 1, 0);
        n++;
        if (rc == 0u) break;
        if (us_since(t) > limit_ms * 1000u) { *ms = us_since(t) / 1000u; *tries = n; return rc; }
        wait_us(500);
    }
    g_ocr = g_resp;
    for (i = 0; i < 500u; i++) {                /* Spannung 3,2-3,4 V anfordern, auf Bereitschaft warten */
        rc = cmd(5u, 0x00300000u, 1, 0);
        if (rc == 0u && (g_resp & 0x80000000u)) break;
        wait_us(1000);
    }
    *tries = n;
    g_ocr = g_resp;
    if (i == 500u) { *ms = us_since(t) / 1000u; return rc ? rc : E_SOFT; }
    rc = cmd(3u, 0u, 1, 1);
    if (rc == 0u) { g_rca = g_resp & 0xFFFF0000u; rc = cmd(7u, g_rca, 1, 1); }
    *ms = us_since(t) / 1000u;
    return rc;
}
static uint32_t wait_bit(uint32_t fn, uint32_t addr, uint32_t mask, uint32_t limit_us, uint32_t *us)
{
    uint32_t t = CYCCNT, v;

    for (;;) {
        if (cmd52(0, fn, addr, 0, &v) == 0u && (v & mask)) { *us = us_since(t); return 0u; }
        if (us_since(t) > limit_us) { *us = us_since(t); return E_SOFT; }
    }
}
static uint32_t window(uint32_t a)
{
    uint32_t rc = cmd52(1, 1u, 0x1000Au, (a >> 8) & 0x80u, 0);

    if (!rc) rc = cmd52(1, 1u, 0x1000Bu, (a >> 16) & 0xFFu, 0);
    if (!rc) rc = cmd52(1, 1u, 0x1000Cu, (a >> 24) & 0xFFu, 0);
    return rc;
}
static uint32_t sb_rd(uint32_t a, uint32_t *v)
{
    uint32_t rc = window(a);

    *v = 0xDEADBEEFu;
    return rc ? rc : cmd53(0, 1u, (a & 0x7FFFu) | 0x8000u, v, 4u, 0, 0);
}
static uint32_t sb_wr(uint32_t a, uint32_t v)
{
    uint32_t rc = window(a);

    return rc ? rc : cmd53(1, 1u, (a & 0x7FFFu) | 0x8000u, &v, 4u, 0, 0);
}
static uint32_t core_stop(uint32_t c)           /* gleicher Ablauf wie k_boot in bcm_drv.c */
{
    uint32_t v, rc = sb_rd(c + 0x800u, &v);

    if (!rc && !(v & 1u)) {
        wait_us(10000);
        rc = sb_wr(c + 0x408u, 3u);
        if (!rc) rc = sb_wr(c + 0x800u, 1u);
        wait_us(1000);
    }
    if (!rc) rc = sb_wr(c + 0x408u, 3u);
    wait_us(1000);
    return rc;
}
static uint32_t core_start(uint32_t c)
{
    uint32_t rc = core_stop(c);

    if (!rc) rc = sb_wr(c + 0x800u, 0u);
    wait_us(1000);
    if (!rc) rc = sb_wr(c + 0x408u, 1u);
    wait_us(1000);
    return rc;
}

/* Reset ueber PA9, Kartensuche, Funktion 1, ALP-Takt, Kennung. stage: letzter Schritt. */
static uint32_t bring_up(int verbose, uint32_t *id, uint32_t *stage, uint32_t *total_us)
{
    uint32_t t, rc, ms, tries, us = 0;

    chip_reset(1);
    wait_us(10000);
    clk(DIV_400K, 0);
    chip_reset(0);
    t = CYCCNT;
    *stage = 1; rc = enumerate(1000u, &ms, &tries);
    if (verbose) {
        kx("  Kartensuche rc=", rc, 8); kv(" ms=", ms); kv(" Versuche=", tries); kx(" OCR=", g_ocr, 8);
        kx(" RCA=", g_rca >> 16, 4); nl();
    }
    if (rc) return rc;
    *stage = 2; rc = cmd52(1, 0u, 0x110u, 64u, 0); if (!rc) rc = cmd52(1, 0u, 0x111u, 0u, 0);
    if (rc) return rc;
    *stage = 3; rc = cmd52(1, 0u, 0x02u, 2u, 0); if (!rc) rc = wait_bit(0u, 0x03u, 2u, 1000000u, &us);
    if (verbose) { kx("  Funktion 1 rc=", rc, 8); kv(" us=", us); nl(); }
    if (rc) return rc;
    *stage = 4; rc = cmd52(1, 1u, 0x1000Eu, 0x29u, 0); if (!rc) rc = wait_bit(1u, 0x1000Eu, 0x40u, 100000u, &us);
    if (verbose) { kx("  ALP-Takt rc=", rc, 8); kv(" us=", us); kx(" CSR=", rd1(1u, 0x1000Eu), 2); nl(); }
    if (rc) return rc;
    *stage = 5; rc = sb_rd(0x18000000u, id);
    *total_us = us_since(t);
    return rc;
}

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

static void vec_fault(void)
{
    ps("\r\n!!! Fault, CFSR="); px(R(0xE000ED28u), 8); kx(" HFSR=", R(0xE000ED2Cu), 8); nl();
    for (;;) kick();
}

static __attribute__((used, noreturn)) void start_c(void)
{
    uint32_t *p;

    for (p = __bss_start; p < __bss_end; p++) *p = 0u;
    VTOR = (uint32_t)__image_start;
    DEMCR |= 1u << 24;
    CYCCNT = 0u;
    DWT_CTRL |= 1u;
    kick();
    RCC_AHB1ENR |= 0xFu;
    RCC_DCKCFG2 |= 1u << 28;                    /* SDIO-Takt = Systemtakt, keine PLL */
    RCC_APB2ENR |= 1u << 5 | 1u << 11;
    (void)RCC_APB2ENR;
    R(GPIO(PA) + 0x18u) = 1u << 25 | 1u << 24;  /* PA9 und PA8 low, erst danach Ausgang */
    pin(PA, 9u, 1u, 0u, 0u);
    pin(PA, 8u, 1u, 0u, 0u);
    pin(PA, 11u, 2u, 0u, 8u);
    R(USART6 + 8u) = 0x8Bu;
    R(USART6 + 12u) = 1u << 13 | 1u << 3;
    g_seed = 0x43362u;
    run();
    S_POWER = 0u;
    S_CLKCR = 0u;
    sdio_pins(0);
    chip_reset(1);
    kv("=== ENDE: bestanden ", g_pass); kv(" nicht bestanden ", g_fail); nl();
    for (;;) kick();
}
__attribute__((naked, used)) void entry(void)
{
    __asm volatile("cpsid i\n ldr r0, =__stack_top\n msr msp, r0\n b start_c\n .ltorg\n");
}

__attribute__((section(".vectors"), used)) static void *const k_vec[16] = {
    __stack_top, (void *)entry, (void *)vec_fault, (void *)vec_fault, (void *)vec_fault, (void *)vec_fault, (void *)vec_fault
};
