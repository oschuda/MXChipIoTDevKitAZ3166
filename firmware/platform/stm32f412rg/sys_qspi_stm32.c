/*
 * sys_qspi_stm32.c - externen Flash des Moduls (QUADSPI, Bank 2, 2 MB) zum Lesen in den Adressraum einblenden.
 *
 * Eingestellt ist nur der Lesebefehl 03 im eingeblendeten Betrieb (RM0402, FMODE 11). In diesem Betrieb kann der Prozessor den
 * Flash nicht beschreiben. Schreib- und Loeschbefehle gibt es hier nicht.
 * Pins laut Werksabbild und am Board bestaetigt: CS PC11, Takt PB1, Daten PA6, PA7, PC4, PC5. Takt 8 MHz.
 */
#include "sys_hw.h"

#ifndef SYS_HW_MOCK                           /* Host-Test (tests/host/test_hw.c) lenkt die Registerzugriffe um */
#define R(a) (*(volatile uint32_t *)(a))
#endif
#define RCC_AHB3RSTR 0x40023818u
#define RCC_AHB1ENR  0x40023830u
#define RCC_AHB3ENR  0x40023838u
#define QSPI_CR      0xA0001000u
#define QSPI_DCR     0xA0001004u
#define QSPI_CCR     0xA0001014u

static void pin(uint32_t port, uint32_t n, uint32_t af)
{
    uint32_t b = 0x40020000u + 0x400u * port;                                     /* GPIOA, B, C */
    uint32_t a = b + (n < 8u ? 0x20u : 0x24u), s = 4u * (n & 7u);

    R(a) = (R(a) & ~(15u << s)) | af << s;
    R(b + 8u) = (R(b + 8u) & ~(3u << (2u * n))) | 1u << (2u * n);
    R(b) = (R(b) & ~(3u << (2u * n))) | 2u << (2u * n);
}

uint32_t sys_qspi_map(void)
{
    R(RCC_AHB1ENR) |= 7u;
    R(RCC_AHB3ENR) |= 2u;
    (void)R(RCC_AHB3ENR);
    R(RCC_AHB3RSTR) |= 2u;
    R(RCC_AHB3RSTR) &= ~2u;
    R(QSPI_DCR) = 20u << 16 | 7u << 8;                                            /* 2^21 Byte, lange Pause zwischen Zugriffen */
    R(QSPI_CR) = 1u << 24 | 1u << 7 | 1u;                                         /* halber Takt, Bank 2, ein */
    pin(2u, 11u, 9u); pin(1u, 1u, 9u);
    pin(0u, 6u, 10u); pin(0u, 7u, 10u); pin(2u, 4u, 10u); pin(2u, 5u, 10u);
    R(QSPI_CCR) = 3u << 26 | 1u << 24 | 2u << 12 | 1u << 10 | 1u << 8 | 0x03u;    /* eingeblendet, alles einadrig, 24 Bit Adresse */
    return SYS_QSPI_MAP;
}
