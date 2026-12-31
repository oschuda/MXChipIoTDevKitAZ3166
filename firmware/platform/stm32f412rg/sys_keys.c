/*
 * sys_keys.c - Tasten A (PA4) und B (PA10), aktiv low, mit internem Pull-up. Nur lesen, kein Interrupt.
 *
 * Der Schaltplan nennt fuer A PB0. Am Board gemessen ist PA4, wie im Pinblatt (docs/hardware.md).
 */
#include "sys_hw.h"

#ifndef SYS_HW_MOCK
#define R(a) (*(volatile uint32_t *)(a))
#endif
#define GPIOA 0x40020000u
#define MODER 0x00u
#define PUPDR 0x0Cu
#define IDR   0x10u

void sys_keys_init(void)
{
    R(0x40023830u) |= 1u << 0;                                                    /* AHB1ENR: GPIOA */
    (void)R(0x40023830u);
    R(GPIOA + MODER) &= ~(3u << 20 | 3u << 8);
    R(GPIOA + PUPDR) = (R(GPIOA + PUPDR) & ~(3u << 20 | 3u << 8)) | 1u << 20 | 1u << 8;
}

uint32_t sys_keys_read(void)
{
    uint32_t a = R(GPIOA + IDR);

    return ((a >> 4 & 1u) == 0u ? 1u : 0u) | ((a >> 10 & 1u) == 0u ? 2u : 0u);
}
