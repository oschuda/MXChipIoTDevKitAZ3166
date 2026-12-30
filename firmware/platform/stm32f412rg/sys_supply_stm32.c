/*
 * sys_supply_stm32.c - Messung zu sys_supply.h: ADC1 Kanal 17 (innere Referenz) fortlaufend mit Analog-Watchdog, dazu der
 * Spannungswaechter des Prozessors (PVD, Stufe 7). Register nach RM0402 (ADC, PWR_CR, EXTI Leitung 16).
 */
#include "sys_supply.h"

#ifndef SYS_HW_MOCK                           /* Host-Test (tests/host/test_hw.c) lenkt die Registerzugriffe um */
#define R(a) (*(volatile uint32_t *)(a))
#endif
#define ADC_SR    R(0x40012000u)
#define ADC_CR1   R(0x40012004u)
#define ADC_CR2   R(0x40012008u)
#define ADC_SMPR1 R(0x4001200Cu)
#define ADC_HTR   R(0x40012024u)
#define ADC_LTR   R(0x40012028u)
#define ADC_SQR1  R(0x4001202Cu)
#define ADC_SQR3  R(0x40012034u)
#define ADC_DR    R(0x4001204Cu)
#define ADC_CCR   R(0x40012304u)
#define EXTI_IMR  R(0x40013C00u)
#define EXTI_RTSR R(0x40013C08u)
#define EXTI_PR   R(0x40013C14u)
#define PWR_CR    R(0x40007000u)
#define PVD_LINE  (1u << 16)

static sys_supply_t *g_s;

void sys_supply_init(sys_supply_t *s)
{
    volatile uint32_t wait;

    g_s = s;
    s->cal = R(0x1FFF7A28u) >> 16;                                               /* VREFINT_CAL (0x1FFF7A2A), 12 Bit bei 3,3 V */
    R(0x40023844u) |= 1u << 8;                                                   /* ADC1 */
    R(0x40023840u) |= 1u << 28;                                                  /* PWR */
    (void)R(0x40023840u);
    ADC_CCR = 1u << 23;                                                          /* Referenz an, ADC-Takt 16 MHz / 2 */
    ADC_SMPR1 = 4u << 21;                                                        /* 84 Takte = 10,5 us, verlangt sind 10 */
    ADC_SQR1 = 0u;
    ADC_SQR3 = 17u;
    ADC_LTR = 0u;
    ADC_HTR = 0u;                                                                /* der erste Wert meldet sich */
    ADC_CR1 = 1u << 23 | 1u << 9 | 1u << 6 | 17u;                                /* AWDEN, nur Kanal 17, AWDIE */
    ADC_CR2 = 1u << 1 | 1u;                                                      /* CONT, ADON */
    for (wait = 0u; wait < 100u; wait++) { }                                     /* Anlauf von ADC und Referenz, ueber 10 us */
    ADC_SR = 0u;
    ADC_CR2 = 1u << 30 | 1u << 1 | 1u;                                           /* los */

    PWR_CR = (PWR_CR & ~(7u << 5)) | 7u << 5 | 1u << 4;                          /* Schwelle 2,9 V nominell, PVD an */
    EXTI_RTSR |= PVD_LINE;                                                       /* steigend = VDD faellt unter die Schwelle */
    EXTI_PR = PVD_LINE;
    EXTI_IMR |= PVD_LINE;
    R(0xE000E100u) = 1u << 18 | 1u << 1;                                         /* ADC, PVD */
}

void sys_supply_tick(void)
{
    supply_second(g_s);
    ADC_HTR = 0u;                                                                /* neue Sekunde, neuer Hoechstwert */
}

void ADC_IRQHandler(void);
void ADC_IRQHandler(void)
{
    uint32_t raw = ADC_DR & 0xFFFu;

    ADC_HTR = supply_sample(g_s, raw);
    ADC_SR = ~1u;                                                                /* AWD */
}

void PVD_IRQHandler(void);
void PVD_IRQHandler(void)
{
    EXTI_PR = PVD_LINE;
    g_s->dips++;
}
