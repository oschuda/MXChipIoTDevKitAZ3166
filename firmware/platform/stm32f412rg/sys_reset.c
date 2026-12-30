/*
 * sys_reset.c - Software-Reset mit Kennung im Backup-Register RTC_BKP0R (RM0402: PWR_CR DBP, RTC_BKPxR; Cortex-M4: AIRCR).
 *
 * Das Register ueberlebt einen Reset, nicht aber den Verlust der Versorgung (und VBAT). Es wird sonst nirgends benutzt.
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

static void put(uint32_t v)
{
    R(RCC_APB1ENR) |= 1u << 28;
    (void)R(RCC_APB1ENR);
    R(PWR_CR) |= DBP;
    (void)R(PWR_CR);
    R(BKP0R) = v;
    (void)R(BKP0R);
    R(PWR_CR) &= ~DBP;
}

uint32_t sys_reset_marker_take(void)
{
    uint32_t v = R(BKP0R);

    put(0u);
    return v;
}

void sys_reset_now(uint32_t marker)
{
    put(marker);
    BARRIER();
    R(AIRCR) = 0x05FA0000u | (R(AIRCR) & 0x700u) | 1u << 2;            /* SYSRESETREQ, Prioritaetsgruppen bleiben */
    BARRIER();
#ifndef SYS_HW_MOCK
    for (;;) {
    }
#endif
}
