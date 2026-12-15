/*
 * sdio_hw.h - Grundlagen der RAM-Testprogramme: Uhr, USART6, Pins, SDIO-Host (CMD52, CMD53), Kartensuche.
 *
 * Polling ohne DMA, ohne Interrupts, HSI 16 MHz. Kein Flash-Zugriff. Geprueft im SDIO-Basistest auf dem Board.
 * FIFO-Regel: cmd53() fuellt das Sende-FIFO in Gruppen zu 8 Worten ohne Statusabfrage dazwischen.
 * Das einbindende Programm legt vorher BUFW fest (Puffergroesse in Worten).
 */
#ifndef SDIO_HW_H
#define SDIO_HW_H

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

#endif
