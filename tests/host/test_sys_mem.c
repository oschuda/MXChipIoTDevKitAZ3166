/* test_sys_mem.c - Hoechststand des Stapels an einem nachgestellten Speicherbereich. */
#include <stdio.h>
#include "sys_mem.h"

static int g_pass, g_fail;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("FAIL Zeile %d: %s\n", __LINE__, #c); } } while (0)

int main(void)
{
    static uint32_t m[66];
    uint32_t i;

    m[0] = 7u; m[65] = 9u;
    sys_mem_fill(&m[1], &m[65]);
    CHECK(m[0] == 7u && m[65] == 9u);                             /* Nachbarn unberuehrt */
    CHECK(sys_mem_untouched(&m[1], &m[65]) == 256u);
    for (i = 64u; i > 40u; i--) m[i] = i;                         /* der Stapel waechst von oben nach unten */
    CHECK(sys_mem_untouched(&m[1], &m[65]) == 160u);
    m[20] = 0u;                                                   /* tiefste beruehrte Stelle zaehlt, auch mit Luecken darueber */
    CHECK(sys_mem_untouched(&m[1], &m[65]) == 76u);
    m[1] = 0u;
    CHECK(sys_mem_untouched(&m[1], &m[65]) == 0u);                /* ganz voll */
    m[1] = 5u;
    sys_mem_fill(&m[1], &m[1]);                                   /* leerer Bereich */
    sys_mem_fill(&m[2], &m[1]);                                   /* verkehrte Grenzen: nichts schreiben */
    CHECK(m[1] == 5u && sys_mem_untouched(&m[1], &m[1]) == 0u);
    printf("test_sys_mem: %d Pruefungen, %d Fehler\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
