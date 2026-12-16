/*
 * sys_uart_rx.c - Serieller Empfang auf USART6 (PA12 RX, AF8, 115200 Bd, wie uart_backend) mit Interrupt und Ringpuffer.
 * Das Senden bleibt unveraendert (Polling, uart_backend.cpp). Verhalten auf dem Board: UNGEMESSEN.
 */
#include "sys_hw.h"

#ifndef SYS_HW_MOCK                           /* Host-Test (tests/host/test_hw.c) lenkt die Registerzugriffe um */
#define R(a) (*(volatile uint32_t *)(a))
#endif
#define USART6_SR  R(0x40011400u)
#define USART6_DR  R(0x40011404u)
#define USART6_CR1 R(0x4001140Cu)
#define GPIOA      0x40020000u
#define NVIC_ISER2 R(0xE000E108u)                                                 /* IRQ 64..95 */

static sys_ring_t *g_ring;

void sys_uart_rx_init(sys_ring_t *r)
{
    g_ring = r;
    R(GPIOA + 0x24u) = (R(GPIOA + 0x24u) & ~(15u << 16)) | (8u << 16);            /* AFRH: PA12 = AF8 */
    R(GPIOA + 0x0Cu) = (R(GPIOA + 0x0Cu) & ~(3u << 24)) | (1u << 24);             /* Pull-up */
    R(GPIOA + 0x00u) = (R(GPIOA + 0x00u) & ~(3u << 24)) | (2u << 24);             /* Alternativfunktion */
    (void)USART6_SR; (void)USART6_DR;
    USART6_CR1 |= (1u << 2) | (1u << 5);                                          /* RE, RXNEIE */
    NVIC_ISER2 = 1u << (71u - 64u);
}

void USART6_IRQHandler(void)
{
    uint32_t sr = USART6_SR, d = USART6_DR;                                       /* Lesen von SR und DR loescht ORE, FE, NE */

    if ((sr & (1u << 5)) && g_ring != 0) {
        if ((sr & ((1u << 1) | (1u << 2) | (1u << 3))) == 0u) (void)sys_ring_put(g_ring, (uint8_t)d);
        else g_ring->overrun++;                                                   /* Rahmen-, Rausch- oder Ueberlauffehler */
    }
}
