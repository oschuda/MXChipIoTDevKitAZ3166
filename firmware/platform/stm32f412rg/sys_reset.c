/*
 * sys_reset.c - Software-Reset mit Kennung im Backup-Register RTC_BKP0R, dazu RTC_BKP1R und 2R fuer die Diagnose (RM0402: PWR_CR DBP, RTC_BKPxR; Cortex-M4: AIRCR).
 *
 * Die Register ueberleben einen Reset, nicht aber den Verlust der Versorgung (und VBAT). Sie werden sonst nirgends benutzt.
 * Schreiben braucht den Takt von PWR und DBP = 1. DBP bleibt nur fuer den Zugriff gesetzt.
 */
#include "sys_hw.h"

#ifndef SYS_HW_MOCK                           /* Host-Test (tests/host/test_hw.c) lenkt die Registerzugriffe um */
#define R(a) (*(volatile uint32_t *)(a))
#define BARRIER() __asm volatile ("dsb 0xF" ::: "memory")
#else
#define BARRIER() (void)0
#endif
#define RCC_APB1ENR 0x40023840u
#define PWR_CR      0x40007000u
#define BKP0R       0x40002850u
#define AIRCR       0xE000ED0Cu
#define DBP         (1u << 8)

static void put(uint32_t reg, uint32_t v)
{
    R(RCC_APB1ENR) |= 1u << 28;
    (void)R(RCC_APB1ENR);
    R(PWR_CR) |= DBP;
    (void)R(PWR_CR);
    R(reg) = v;
    (void)R(reg);
    R(PWR_CR) &= ~DBP;
}

void     sys_reset_marker_put(uint32_t v) { put(BKP0R, v); }
void     sys_reset_keep(uint32_t i, uint32_t v) { put(BKP0R + 4u + 4u * i, v); }
uint32_t sys_reset_kept(uint32_t i) { return R(BKP0R + 4u + 4u * i); }

uint32_t sys_reset_marker_take(void)
{
    uint32_t v = R(BKP0R);

    sys_reset_marker_put(0u);
    return v;
}

void sys_reset_now(uint32_t marker)
{
    sys_reset_marker_put(marker);
    BARRIER();
    R(AIRCR) = 0x05FA0000u | (R(AIRCR) & 0x700u) | 1u << 2;            /* SYSRESETREQ, Prioritaetsgruppen bleiben */
    BARRIER();
#ifndef SYS_HW_MOCK
    for (;;) {
    }
#endif
}
