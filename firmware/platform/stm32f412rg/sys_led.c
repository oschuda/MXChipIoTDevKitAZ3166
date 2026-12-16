/* sys_led.c - Benutzer-LED PC13 (docs/hardware.md). Polaritaet auf dem Board UNGEMESSEN: hier "high = an". */
#include "sys_hw.h"

#ifndef SYS_HW_MOCK                           /* Host-Test (tests/host/test_hw.c) lenkt die Registerzugriffe um */
#define R(a) (*(volatile uint32_t *)(a))
#endif
#define GPIOC 0x40020800u

void sys_led_init(void)
{
    R(0x40023830u) |= 1u << 2;                                                    /* AHB1ENR: GPIOC */
    (void)R(0x40023830u);
    R(GPIOC + 0x18u) = 1u << (13u + 16u);
    R(GPIOC + 0x00u) = (R(GPIOC + 0x00u) & ~(3u << 26)) | (1u << 26);
}
void sys_led_set(int on) { R(GPIOC + 0x18u) = on ? 1u << 13 : 1u << (13u + 16u); }
