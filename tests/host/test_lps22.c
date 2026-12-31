/* test_lps22.c - Luftdruck (lps22.c) gegen ein Registermodell des LPS22HB */
#include <stdio.h>
#include <string.h>
#include "lps22.h"

static int     g_pass, g_fail, g_dead;
static uint8_t g_r[0x40];
static unsigned g_reads, g_writes;
static lps22_t g_s;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("FAIL Zeile %d: %s\n", __LINE__, #c); } } while (0)

static int wr(void *c, uint8_t reg, uint8_t v)
{
    (void)c; g_writes++;
    if (g_dead) return -1;
    CHECK(reg == 0x10u && v == 0x2Au);          /* 10 Hz, Tiefpass, BDU */
    g_r[reg] = v;
    return 0;
}
static int rd(void *c, uint8_t reg, uint8_t *b, uint32_t n)
{
    (void)c; g_reads++;
    if (g_dead) return -1;
    memcpy(b, g_r + reg, n);
    if (reg <= 0x2Au && reg + n > 0x2Au) g_r[0x27] &= 0xFEu;        /* PRESS_OUT_H gelesen */
    return 0;
}
static void raw(uint32_t v) { g_r[0x27] = 0x03u; g_r[0x28] = (uint8_t)v; g_r[0x29] = (uint8_t)(v >> 8); g_r[0x2A] = (uint8_t)(v >> 16); }
static void fresh(void)
{
    static const lps22_io_t io = { wr, rd, NULL };

    memset(g_r, 0, sizeof g_r); g_r[0x0F] = 0xB1u; g_dead = 0; g_reads = g_writes = 0u;
    lps22_init(&g_s, &io);
}

int main(void)
{
    fresh();
    lps22_step(&g_s); CHECK(!g_s.ok && g_s.ready && g_r[0x10] == 0x2Au && g_reads == 1u && g_writes == 1u);
    raw(1013u * 4096u + 1024u); lps22_step(&g_s); CHECK(g_s.ok && g_s.tenth_hpa == 10133u && g_reads == 2u);     /* 1013,25 */
    raw(0x3FF58Du); lps22_step(&g_s); CHECK(g_s.ok && g_s.tenth_hpa == 10233u);                                  /* 1023,35 */
    lps22_step(&g_s); CHECK(!g_s.ok && !g_s.ready && g_s.errors == 1u);                                          /* kein neuer Wert */
    lps22_step(&g_s); CHECK(!g_s.ok && g_s.ready && g_writes == 2u);                                             /* neu eingerichtet */
    raw(260u * 4096u); lps22_step(&g_s); CHECK(g_s.ok && g_s.tenth_hpa == 2600u);
    raw(1260u * 4096u); lps22_step(&g_s); CHECK(g_s.ok && g_s.tenth_hpa == 12600u);
    raw(1260u * 4096u + 1u); lps22_step(&g_s); CHECK(!g_s.ok);
    lps22_step(&g_s); raw(0u); lps22_step(&g_s); CHECK(!g_s.ok);
    lps22_step(&g_s); raw(0xFFFFFFu); lps22_step(&g_s); CHECK(!g_s.ok);
    lps22_step(&g_s); raw(1000u * 4096u); lps22_step(&g_s); CHECK(g_s.ok && g_s.tenth_hpa == 10000u);
    g_dead = 1; lps22_step(&g_s); CHECK(!g_s.ok && !g_s.ready);
    lps22_step(&g_s); CHECK(!g_s.ok && g_writes == 5u);                                                          /* antwortet nicht: nur eine Anfrage */
    g_dead = 0; lps22_step(&g_s); raw(1000u * 4096u); lps22_step(&g_s); CHECK(g_s.ok);
    fresh(); g_r[0x0F] = 0xB3u; lps22_step(&g_s); CHECK(!g_s.ready && !g_s.ok && g_writes == 0u && g_s.errors == 1u);     /* anderer Baustein */
    printf("test_lps22: %d Pruefungen, %d Fehler\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
