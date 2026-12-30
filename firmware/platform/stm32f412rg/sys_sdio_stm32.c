/*
 * sys_sdio_stm32.c - SDIO-Host (STM32F412RG, RM0402) mit DMA2 Stream 3 Kanal 4 fuer CMD53, Befehle ueber Register.
 *
 * Ableitung aus den Testprogrammen (tests/board/common/sdio_hw.h), dort mit Polling bis 4 Bit / 8 MHz auf dem Board gelaufen.
 * Neu und UNGEMESSEN: DMA-Betrieb (Flusssteuerung durch SDIO, Bursts zu 4 Worten, FIFO-Schwelle voll), Betrieb im Dauerlauf,
 * Karteninterrupt. Gruende fuer DMA: bei 8 MHz und 4 Bit kommt alle 1 us ein Wort; ein Interrupt waehrend einer
 * Polling-Fuellung laesst das FIFO leerlaufen (TXUNDERR). Der DMA fuellt das FIFO unabhaengig von Interrupts.
 *
 * Puffer: sys_sdio.c gibt einen auf 4 Byte ausgerichteten Zwischenpuffer (2048 Byte) und prueft Laenge und Modus.
 * Kartenmeldung: SDIOIT (DAT1) wird abgefragt (irq_pending). Ein Interrupt-Weg ist vorbereitet (SDIO_IRQHandler), aber
 * NICHT eingeschaltet: ob der Chip In-Band- oder Out-of-Band-Meldung nutzt, ist [UNBEKANNT]; der Treiber fragt alle 100 ms.
 * Der Anschluss fuer eine Out-of-Band-Leitung (Pin) ist nicht belegt, weil keiner belegt werden darf, ohne dass er bekannt ist.
 */
#include "sys_hw.h"

#ifndef SYS_HW_MOCK                           /* Host-Test (tests/host/test_hw.c) lenkt die Registerzugriffe um */
#define R(a) (*(volatile uint32_t *)(a))
#endif
#define RCC 0x40023800u
#define GPIO(p) (0x40020000u + 0x400u * (p))
#define PA 0u
#define PB 1u
#define PC 2u
#define PD 3u
#define SDIO 0x40012C00u
#define S_POWER  R(SDIO + 0x00u)
#define S_CLKCR  R(SDIO + 0x04u)
#define S_ARG    R(SDIO + 0x08u)
#define S_CMD    R(SDIO + 0x0Cu)
#define S_RESP1  R(SDIO + 0x14u)
#define S_DTIMER R(SDIO + 0x24u)
#define S_DLEN   R(SDIO + 0x28u)
#define S_DCTRL  R(SDIO + 0x2Cu)
#define S_STA    R(SDIO + 0x34u)
#define S_ICR    R(SDIO + 0x38u)
#define S_MASK   R(SDIO + 0x3Cu)
#define S_FIFO_ADDR (SDIO + 0x80u)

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
#define SDIOIT   0x400000u
#define WR_MAX_MS 50u                          /* laengste Wartezeit nach dem Schreiben */
#define DATAERR  (DCRCFAIL | DTIMEOUT | TXUNDERR | RXOVERR)
#define R5_ERR   0xCB00u
#define CYCCNT   R(0xE0001004u)
#define IWDG_KR  R(0x40003000u)
#define DIV_400K 38u

/* DMA2 Stream 3 */
#define DMA2     0x40026400u
#define D_LISR   R(DMA2 + 0x00u)
#define D_LIFCR  R(DMA2 + 0x08u)
#define D_CR     R(DMA2 + 0x10u + 0x18u * 3u)
#define D_NDTR   R(DMA2 + 0x14u + 0x18u * 3u)
#define D_PAR    R(DMA2 + 0x18u + 0x18u * 3u)
#define D_M0AR   R(DMA2 + 0x1Cu + 0x18u * 3u)
#define D_FCR    R(DMA2 + 0x24u + 0x18u * 3u)
#define D_FLAGS  (0x3Du << 22)                                                      /* FEIF DMEIF TEIF HTIF TCIF von Stream 3 */
#define D_TCIF   (1u << 27)
#define D_ERRS   ((1u << 25) | (1u << 24))                                          /* TEIF, DMEIF */

static uint32_t g_rca, g_resp;
static uint32_t g_err;                        /* letzter Fehler: STA-Bits, Datenleitungen auf 0 (DAT0-3 ab Bit 16), 1u << 24 | R5-Fehlerbits, 1u << 25 | DMA-Bits, 1u << 26 = Karte nach dem Schreiben nicht frei, 1u << 31 = Frist */
static uint32_t (*g_millis)(void);
static struct { uint8_t st; uint16_t n; } g_en;          /* Stand der Kartensuche */
static sys_sdio_t *g_sdio;

static void wait_us(uint32_t us) { uint32_t t = CYCCNT; while (CYCCNT - t < us * SYS_HW_CPU_MHZ) IWDG_KR = 0xAAAAu; }

static void pin(uint32_t p, uint32_t n, uint32_t mode, uint32_t pull, uint32_t af)
{
    uint32_t g = GPIO(p), s = 2u * n, a = g + 0x20u + 4u * (n >> 3), f = 4u * (n & 7u);

    R(a) = (R(a) & ~(15u << f)) | (af << f);
    R(g + 0x0Cu) = (R(g + 0x0Cu) & ~(3u << s)) | (pull << s);
    R(g + 0x08u) = (R(g + 0x08u) & ~(3u << s)) | (2u << s);
    R(g + 0x00u) = (R(g + 0x00u) & ~(3u << s)) | (mode << s);
}
static const uint8_t k_pins[6][2] = { { PC, 12 }, { PD, 2 }, { PC, 8 }, { PC, 9 }, { PC, 10 }, { PB, 5 } };   /* CLK CMD D0 D1 D2 D3 */
static void sdio_pins(int on)
{
    uint32_t i;

    for (i = 0; i < 6u; i++) pin(k_pins[i][0], k_pins[i][1], on ? 2u : 0u, i == 0u ? 0u : 1u, on ? 12u : 0u);
}
static void chip_reset(int active) { R(GPIO(PA) + 0x18u) = active ? 1u << 25 : 1u << 9; }          /* PA9 */

static void clk(uint32_t div, int wide) { S_CLKCR = div | 1u << 8 | (wide ? 1u << 11 : 0u); wait_us(20); }

static void host_on(void)
{
    R(RCC + 0x30u) |= 0xFu | 1u << 22;                                           /* GPIOA-D, DMA2 */
    R(RCC + 0x94u) |= 1u << 28;                                                  /* SDIO-Takt = Systemtakt (wie im Basistest) */
    R(RCC + 0x44u) |= 1u << 11;                                                  /* SDIO */
    (void)R(RCC + 0x44u);
    R(RCC + 0x24u) |= 1u << 11;                                                  /* SDIO zuruecksetzen */
    R(RCC + 0x24u) &= ~(1u << 11);
    sdio_pins(1);
    S_MASK = 0u;
    clk(DIV_400K, 0);
    S_POWER = 3u;
    wait_us(1000);
}
static void host_off(void)
{
    S_MASK = 0u;
    D_CR = 0u;
    S_POWER = 0u;
    S_CLKCR = 0u;
    sdio_pins(0);
}

/* 0 = ok, sonst STA-Fehlerbits oder 0x80000000 (Frist) */
static uint32_t cmd(uint32_t idx, uint32_t arg, int resp, int crc)
{
    uint32_t t, s;

    S_ICR = CCRCFAIL | CTIMEOUT | CMDREND | CMDSENT;
    S_ARG = arg;
    S_CMD = idx | (resp ? 1u << 6 : 0u) | 1u << 10;
    t = CYCCNT;
    do {
        s = S_STA;
        if (CYCCNT - t > 20000u * SYS_HW_CPU_MHZ) return 0x80000000u;
    } while ((s & (resp ? CMDREND | CCRCFAIL | CTIMEOUT : CMDSENT)) == 0u);
    g_resp = S_RESP1;
    if (s & CTIMEOUT) return CTIMEOUT;
    if (crc && (s & CCRCFAIL)) return CCRCFAIL;
    return 0u;
}

static int h_power(void *c, int on)
{
    (void)c;
    g_en.st = 0u; g_en.n = 0u;                                                  /* abgebrochene Suche nicht fortsetzen */
    if (!on) { host_off(); chip_reset(1); return 0; }
    if (on == 2) { host_on(); return 0; }                                       /* Chip bleibt an: Auslesen nach einem Ausfall */
    R(RCC + 0x30u) |= 0xFu;
    R(GPIO(PA) + 0x18u) = 1u << 25;                                              /* PA9 low (Reset aktiv), dann Ausgang */
    pin(PA, 9u, 1u, 0u, 0u);
    host_on();
    chip_reset(0);
    return 0;
}

/* Kartensuche in Schritten: jeder Aufruf macht hoechstens einen Befehl (plus kurze Wartezeit) und kehrt zurueck. */
static int h_enum_step(void *c, uint32_t now)
{
    uint32_t rc;

    (void)c; (void)now;
    switch (g_en.st) {
    case 0:                                                                     /* CMD0, CMD5 bis zur Antwort */
        (void)cmd(0u, 0u, 0, 0);
        rc = cmd(5u, 0u, 1, 0);
        if (rc != 0u) return 1;                                                 /* noch keine Karte: nochmal beim naechsten Aufruf */
        g_en.st = 1u; g_en.n = 0u;
        return 1;
    case 1:                                                                     /* Spannung 3,2-3,4 V anfordern, auf Bereitschaft warten */
        rc = cmd(5u, 0x00300000u, 1, 0);
        if (rc == 0u && (g_resp & 0x80000000u)) { g_en.st = 2u; return 1; }
        if (++g_en.n >= 500u) { g_en.st = 0u; return -1; }
        wait_us(1000);
        return 1;
    default:                                                                    /* CMD3, CMD7 */
        rc = cmd(3u, 0u, 1, 1);
        if (rc == 0u) { g_rca = g_resp & 0xFFFF0000u; rc = cmd(7u, g_rca, 1, 1); }
        g_en.st = 0u;
        return rc == 0u ? 0 : -1;
    }
}

static int h_cmd52(void *c, int wr, uint8_t fn, uint32_t addr, uint8_t val, uint8_t *out)
{
    uint32_t rc = cmd(52u, (wr ? 1u << 31 : 0u) | (uint32_t)fn << 28 | (addr & 0x1FFFFu) << 9 | val, 1, 1);

    (void)c;
    if (rc) { g_err = rc; return -1; }
    if (g_resp & R5_ERR) g_err = 1u << 24 | (g_resp & R5_ERR);
    if (out) *out = (uint8_t)(g_resp & 0xFFu);
    return (g_resp & R5_ERR) ? -1 : 0;
}

static void dma_off(void)
{
    uint32_t t = CYCCNT;

    D_CR &= ~1u;
    while ((D_CR & 1u) && CYCCNT - t < 1000u * SYS_HW_CPU_MHZ) { }
    D_LIFCR = D_FLAGS;
}
static void data_off(void)
{
    S_DCTRL = 1u << 11;                                                          /* SDIOEN bleibt: sonst keine Kartenmeldung */
    dma_off();
    S_ICR = 0xFFFFFFFFu & ~SDIOIT;
}

/* Datenleitungen, die gerade auf 0 liegen. In Ruhe sind alle auf 1; DAT1 = 0 kann auch eine Meldung der Karte sein. */
static uint32_t lines_low(void)
{
    return ~((R(GPIO(PC) + 0x10u) >> 8 & 7u) | (R(GPIO(PB) + 0x10u) >> 5 & 1u) << 3) & 15u;
}

/* Nach dem letzten Datenbyte ist ein Schreibvorgang nicht zu Ende: Die Karte quittiert die Pruefsumme und haelt DAT0 auf 0, bis
 * sie wieder aufnehmen kann. Ohne diese Wartezeit bliebe ein abgelehnter Block unbemerkt, und der naechste Befehl kaeme zu frueh.
 * Die ersten 2 us (16 Takte) zaehlen nicht als belegt, in ihnen liegt die Quittung. 0 = ok, sonst Fehler wie g_err. */
static uint32_t write_done(void)
{
    uint32_t t = CYCCNT, s, d;

    for (;;) {
        s = S_STA;
        d = CYCCNT - t;
        if (s & DATAERR) { g_sdio->wr_fail++; return (s & DATAERR) | lines_low() << 16; }
        if (d >= 2u * SYS_HW_CPU_MHZ && !(s & TXACT) && !(lines_low() & 1u)) break;
        if (d > WR_MAX_MS * 1000u * SYS_HW_CPU_MHZ) { g_sdio->wr_fail++; return 1u << 26 | lines_low() << 16; }
    }
    d /= SYS_HW_CPU_MHZ;
    if (d >= 10u) g_sdio->wr_busy++;
    if (d > g_sdio->wr_max) g_sdio->wr_max = d;
    return 0u;
}

/* CMD53, aufsteigende Adresse. buf ist auf 4 Byte ausgerichtet (sys_sdio.c). blocks: Bloecke zu 64 Byte, sonst Bytemodus. */
static int h_cmd53(void *c, int wr, uint8_t fn, uint32_t addr, uint32_t *buf, uint32_t len, int blocks)
{
    uint32_t arg, dctrl, bs = 0u, rc, s, t;

    (void)c;
    while ((1u << bs) < (blocks ? 64u : len)) bs++;
    arg = (wr ? 1u << 31 : 0u) | (uint32_t)fn << 28 | (blocks ? 1u << 27 : 0u) | 1u << 26 | (addr & 0x1FFFFu) << 9 |
          ((blocks ? len / 64u : len) & 0x1FFu);
    dctrl = 1u << 11 | bs << 4 | (wr ? 0u : 2u) | 1u << 3 | 1u;                   /* SDIOEN, Blockgroesse, Richtung, DMAEN, DTEN */

    if (lines_low() & 1u) g_sdio->low_n++;                                       /* Karte schon vor dem Befehl belegt */
    dma_off();
    D_PAR = S_FIFO_ADDR;
    D_M0AR = (uint32_t)(uintptr_t)buf;
    D_NDTR = len / 4u;
    D_FCR = (1u << 2) | 3u;                                                      /* FIFO-Modus (DMDIS), Schwelle voll */
    D_CR = 4u << 25 | 1u << 23 | 1u << 21 | 2u << 16 | 2u << 13 | 2u << 11 | 1u << 10 | (wr ? 1u << 6 : 0u) | 1u << 5;   /* Kanal 4, Bursts 4, Wort, MINC, PFCTRL */
    D_CR |= 1u;

    S_DCTRL = 0u;
    S_DTIMER = 400000u;
    S_DLEN = len;
    S_ICR = 0xFFFFFFFFu & ~SDIOIT;
    if (!wr) S_DCTRL = dctrl;
    rc = cmd(53u, arg, 1, 1);
    if (rc == 0u && (g_resp & R5_ERR)) rc = 1u << 24 | (g_resp & R5_ERR);
    if (rc) { g_err = rc; data_off(); return -1; }
    if (wr) S_DCTRL = dctrl;
    t = CYCCNT;
    for (;;) {
        s = S_STA;
        if (s & DATAERR) { g_err = (s & DATAERR) | lines_low() << 16; data_off(); return -1; }
        if (s & DATAEND) break;
        if (CYCCNT - t > 500000u * SYS_HW_CPU_MHZ) { g_err = 1u << 31; data_off(); return -1; }
    }
    while ((D_LISR & D_TCIF) == 0u && !(D_LISR & D_ERRS)) {                      /* DMA hat das FIFO geleert */
        if (CYCCNT - t > 500000u * SYS_HW_CPU_MHZ) { g_err = 1u << 31 | 1u << 25; data_off(); return -1; }
        if (!(D_CR & 1u)) break;
    }
    rc = D_LISR & D_ERRS;
    if (rc) g_err = 1u << 25 | rc >> 24;
    else if (wr) { rc = write_done(); if (rc) g_err = rc; }
    data_off();
    return rc ? -1 : 0;
}
static int h_wide4(void *c) { (void)c; clk(0u, 1); S_DCTRL = 1u << 11; return 0; }
static int h_irq_pending(void *c)
{
    (void)c;
    if ((S_STA & SDIOIT) == 0u) return 0;
    S_ICR = SDIOIT;                                                              /* meldet die Karte weiter, steht es wieder an */
    return 1;
}
static uint32_t h_last_error(void *c) { (void)c; return g_err; }
static uint32_t h_now(void *c) { (void)c; return g_millis(); }                  /* CYCCNT liefe nach 268 s ueber */

/* Vorbereitet, nicht eingeschaltet: Interrupt der Karte (SDIOIT) meldet dem Bus-Merker. S_MASK bleibt 0. */
void SDIO_IRQHandler(void)
{
    if (S_STA & SDIOIT) {
        S_ICR = SDIOIT;
        S_MASK &= ~SDIOIT;
        if (g_sdio != 0) sys_sdio_irq_notify(g_sdio);
    }
}

const sys_sdio_hw_t *sys_sdio_stm32(sys_sdio_t *sdio, uint32_t (*millis)(void))
{
    static const sys_sdio_hw_t hw = { 0, h_power, h_enum_step, h_cmd52, h_cmd53, h_wide4, h_irq_pending, h_now, h_last_error };

    g_sdio = sdio;
    g_millis = millis;
    return &hw;
}
