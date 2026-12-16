/* schritt_a_host.h - fuer Schritt A bis E: Ersatz fuer tests/board/common/sdio_hw.h auf dem Host: gleiche Funktionen, simulierter Chip. */
#ifndef SCHRITT_A_HOST_H
#define SCHRITT_A_HOST_H

#include <stdio.h>
#include <string.h>
#include "chip_sim.h"

#define E_SOFT   0x80000000u
#define E_BUS    0x00000002u
#define DIV_400K 38u

static chip_sim_t g_sim;
static uint32_t   g_a[BUFW], g_b[BUFW];
static uint32_t   g_rca, g_seed, g_fail, g_pass, g_ocr;
static uint32_t   g_cyc;            /* 16 Takte je us */
static char       g_out[65536];
static uint32_t   g_out_n;
static uint32_t   g_big;            /* CMD53 mit 2048 Byte */
static int        g_stuck_window;   /* Stoerung: Fensterregister 0x1000B bleibt stehen */
static int        g_short_big;      /* Stoerung: 2048-Byte-Transfers scheitern */
static uint32_t   g_reads;          /* CMD53 lesend, mindestens 64 Byte */
static uint32_t   g_flip_read;      /* Stoerung: in diesem Lesezugriff (ab 1) kippt ein Bit */
static uint32_t   g_ns_byte;        /* Rechenzeit je Byte und Durchlauf (schreiben: 1, lesen und vergleichen: 2), 0 = keine */
static uint32_t   g_us_frame;       /* Rechenzeit je gesendetem Rahmen auf Funktion 2, 0 = keine */
#define CYCCNT g_cyc

static void     (*g_on_ms)(void);  /* Zeitgeber des Testprogramms, einmal je ms; NULL = aus */

static void tick(uint32_t us)
{
    uint32_t ms = g_cyc / 16000u, end;

    g_cyc += us * 16u;
    end = g_cyc / 16000u;
    while (g_on_ms != NULL && ms < end) {       /* auch in langen Wartezeiten jede ms einzeln */
        chip_sim_time(&g_sim, 1000u + ++ms);
        g_on_ms();
    }
    chip_sim_time(&g_sim, 1000u + end);
}
static void kick(void) { }
static uint32_t us_since(uint32_t t) { return (g_cyc - t) / 16u; }
static void wait_us(uint32_t us) { tick(us); }
static void putch(char c) { if (g_out_n + 1u < sizeof g_out) g_out[g_out_n++] = c; }
static void ps(const char *s) { while (*s) putch(*s++); }
static void px(uint32_t v, int n) { while (n-- > 0) putch("0123456789ABCDEF"[(v >> (4 * n)) & 15u]); }
static void pd(uint32_t v) { char b[12]; (void)snprintf(b, sizeof b, "%lu", (unsigned long)v); ps(b); }
static void nl(void) { ps("\r\n"); }
static void kv(const char *k, uint32_t v) { ps(k); pd(v); }
static void kx(const char *k, uint32_t v, int n) { ps(k); ps("0x"); px(v, n); }
static void check(const char *name, int ok)
{
    ps(ok ? "  OK    " : "  FEHLT "); ps(name); nl();
    if (ok) g_pass++; else g_fail++;
}
static uint32_t rnd(void) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5; return g_seed; }

static void sdio_pins(int on) { (void)on; }
static void host_on(void) { }
static void clk(uint32_t div, int wide) { (void)div; (void)wide; }
static void chip_reset(int active) { (void)chip_sim_power(&g_sim, !active); }

static uint32_t cmd52(int wr, uint32_t fn, uint32_t addr, uint32_t val, uint32_t *out)
{
    uint8_t b = (uint8_t)val;
    int     rc;

    tick(20);
    if (wr && g_stuck_window && fn == 1u && addr == 0x1000Bu) return 0u;
    rc = wr ? chip_sim_write(&g_sim, (uint8_t)fn, addr, &b, 1u) : chip_sim_read(&g_sim, (uint8_t)fn, addr, &b, 1u);
    if (rc == 0 && out) *out = b;
    return rc ? E_BUS : 0u;
}
static uint32_t rd1(uint32_t fn, uint32_t addr) { uint32_t v = 0; return cmd52(0, fn, addr, 0, &v) ? 0xFFFFu : v; }
static uint32_t cmd53(int wr, uint32_t fn, uint32_t addr, uint32_t *buf, uint32_t len, int blk, int slow)
{
    uint8_t b[2048];
    int     rc;

    (void)slow;
    if (len > sizeof b || (blk && (len % 64u) != 0u)) return E_SOFT;
    tick(len / 3u + len * (wr ? 1u : 2u) * g_ns_byte / 1000u + (wr && fn == 2u ? g_us_frame : 0u));
    if (len == 2048u) { g_big++; if (g_short_big) return E_BUS; }
    memcpy(b, buf, len);
    rc = wr ? chip_sim_write(&g_sim, (uint8_t)fn, addr, b, len) : chip_sim_read(&g_sim, (uint8_t)fn, addr, b, len);
    if (rc == 0 && !wr) memcpy(buf, b, len);
    if (rc == 0 && !wr && len >= 64u && ++g_reads == g_flip_read) buf[0] ^= 0x100u;
    return rc ? E_BUS : 0u;
}
static uint32_t enumerate(uint32_t limit_ms, uint32_t *ms, uint32_t *tries)
{
    uint32_t t = g_cyc;
    int      rc;

    for (*tries = 1u; ; ++*tries) {
        tick(1000);
        if (g_sim.now - g_sim.t_power < 10u) continue;      /* ab dem Einschalten, der Treiber wartet selbst schon */
        rc = chip_sim_enumerate(&g_sim);
        *ms = us_since(t) / 1000u;
        if (rc == 0) return 0u;
        if (rc < 0 || *ms > limit_ms) return E_BUS;
    }
}

#endif
