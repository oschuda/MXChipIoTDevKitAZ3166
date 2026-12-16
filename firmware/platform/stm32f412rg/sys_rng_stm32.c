/*
 * sys_rng_stm32.c - Hardware-Zufallsgenerator des STM32F412RG (RM0402 Kapitel RNG, 0x50060800).
 *
 * Der Generator braucht 48 MHz (CK48): Die Haupt-PLL laeuft nur fuer PLLQ (HSI 16 MHz / 16 * 192 / 4 = 48 MHz),
 * SYSCLK bleibt HSI. Ob die PLL auf dem Board einrastet und der Generator Werte liefert, ist UNGEMESSEN.
 */
#include "sys_hw.h"

#ifndef SYS_HW_MOCK                           /* Host-Test (tests/host/test_hw.c) lenkt die Registerzugriffe um */
#define R(a) (*(volatile uint32_t *)(a))
#endif
#define RCC_CR      R(0x40023800u)
#define RCC_PLLCFGR R(0x40023804u)
#define RCC_AHB2ENR R(0x40023834u)
#define RCC_DCKCFG2 R(0x40023894u)
#define RNG_CR      R(0x50060800u)
#define RNG_SR      R(0x50060804u)
#define RNG_DR      R(0x50060808u)
#define CYCCNT      R(0xE0001004u)

static int pll_on(void)
{
    uint32_t t;

    if (RCC_CR & (1u << 25)) return 0;                                           /* PLL laeuft schon */
    RCC_PLLCFGR = 16u | (192u << 6) | (1u << 16) | (0u << 22) | (4u << 24) | (2u << 28);   /* M=16 N=192 P=4 HSI Q=4 R=2 */
    RCC_CR |= 1u << 24;
    t = CYCCNT;
    while (!(RCC_CR & (1u << 25))) {
        if (CYCCNT - t > 50u * 1000u * SYS_HW_CPU_MHZ) { RCC_CR &= ~(1u << 24); return -1; }
    }
    return 0;
}

int sys_rng_stm32_init(void)
{
    if (pll_on() != 0) return -1;
    RCC_DCKCFG2 &= ~(1u << 27);                                                   /* CK48MSEL = PLL (PLLQ) */
    RCC_AHB2ENR |= 1u << 6;
    (void)RCC_AHB2ENR;
    RNG_CR = 0u;
    RNG_CR = 1u << 2;                                                             /* RNGEN, ohne Interrupt */
    return 0;
}
static uint32_t h_status(void *c) { (void)c; return RNG_SR & 7u; }               /* DRDY, CECS, SECS = Bits 0..2 */
static uint32_t h_data(void *c) { (void)c; return RNG_DR; }
static void h_recover(void *c)
{
    (void)c;
    RNG_SR &= ~((1u << 5) | (1u << 6));                                           /* CEIS, SEIS loeschen (rc_w0) */
    RNG_CR &= ~(1u << 2);
    RNG_CR |= 1u << 2;
}
const sys_rng_hw_t *sys_rng_stm32(void)
{
    static const sys_rng_hw_t hw = { 0, h_status, h_data, h_recover };

    return &hw;
}
