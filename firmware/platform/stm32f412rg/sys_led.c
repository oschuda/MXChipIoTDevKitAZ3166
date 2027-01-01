/*
 * sys_led.c - Benutzer-LED PC13, Wi-Fi-LED PB2, Azure-LED PC0 und RGB-LED (docs/hardware.md, docs/leds.md).
 *
 * RGB: PB4 rot TIM3_CH1 (AF2), PB3 gruen TIM2_CH2 (AF1), PC7 blau TIM3_CH2 (AF2). Beide Timer laufen mit 16 MHz und denselben
 * Teilern, also gleich schnell: 16 MHz / 63 / 255 = 996 Hz. Vergleichswert 0 = dauernd aus, 255 (groesser als ARR) = dauernd an.
 * PB3 und PB4 sind nach dem Reset JTAG-Pins (JTDO, NJTRST). Umstellen in MODER und AFRL genuegt, SWD (PA13, PA14) bleibt frei.
 * Polaritaet "high = an" bei allen LEDs, am Board gesehen (2027-01-01). Andere Boardrevision: hier die Konstante aendern.
 */
#include "sys_hw.h"

#ifndef LED_USER_ACTIVE_LOW
#define LED_USER_ACTIVE_LOW 0
#endif
#ifndef LED_NET_ACTIVE_LOW                    /* Wi-Fi und Azure */
#define LED_NET_ACTIVE_LOW  0
#endif
#ifndef LED_RGB_ACTIVE_LOW
#define LED_RGB_ACTIVE_LOW  0
#endif

#ifndef SYS_HW_MOCK                           /* Host-Test (tests/host/test_hw.c) lenkt die Registerzugriffe um */
#define R(a) (*(volatile uint32_t *)(a))
#endif
#define GPIOB 0x40020400u
#define GPIOC 0x40020800u
#define TIM2  0x40000000u
#define TIM3  0x40000400u
#define MODER 0x00u
#define PUPDR 0x0Cu
#define BSRR  0x18u
#define AFRL  0x20u
#define PWM_PSC 62u
#define PWM_ARR 254u

/* PWM-Betrieb 1 mit Vorladung. ch1: auch Kanal 1. Kanal 2 immer. */
static void timer_init(uint32_t t, int ch1)
{
    uint32_t pol = LED_RGB_ACTIVE_LOW ? 0x22u : 0u;                               /* CC2P, CC1P */

    R(t + 0x00u) = 1u << 7;                                                       /* CR1: ARPE, noch angehalten */
    R(t + 0x28u) = PWM_PSC;
    R(t + 0x2Cu) = PWM_ARR;
    R(t + 0x34u) = 0u;
    R(t + 0x38u) = 0u;
    R(t + 0x18u) = 6u << 12 | 1u << 11 | (ch1 ? 6u << 4 | 1u << 3 : 0u);          /* CCMR1: OCxM = 110, OCxPE */
    R(t + 0x20u) = (0x10u | (ch1 ? 0x01u : 0u)) | (pol & (ch1 ? 0x22u : 0x20u));  /* CCER */
    R(t + 0x14u) = 1u;                                                            /* EGR: UG uebernimmt die Werte */
    R(t + 0x00u) = 1u << 7 | 1u;                                                  /* CEN */
}

void sys_led_init(void)
{
    R(0x40023830u) |= 1u << 2 | 1u << 1;                                          /* AHB1ENR: GPIOC, GPIOB */
    (void)R(0x40023830u);
    R(0x40023840u) |= 1u << 1 | 1u << 0;                                          /* APB1ENR: TIM3, TIM2 */
    (void)R(0x40023840u);
    sys_led_set(0);
    sys_led_net(0, 0);
    R(GPIOC + MODER) = (R(GPIOC + MODER) & ~(3u << 26 | 3u)) | 1u << 26 | 1u;     /* PC13, PC0 Ausgang */
    R(GPIOB + MODER) = (R(GPIOB + MODER) & ~(3u << 4)) | 1u << 4;                 /* PB2 Ausgang */

    timer_init(TIM2, 0);                                                          /* erst dunkel stellen, dann die Pins umschalten */
    timer_init(TIM3, 1);
    R(GPIOB + PUPDR) &= ~(0xFu << 6);                                             /* nach dem Reset: Pull-up an PB4 */
    R(GPIOB + AFRL) = (R(GPIOB + AFRL) & ~(0xFFu << 12)) | 1u << 12 | 2u << 16;   /* PB3 AF1, PB4 AF2 */
    R(GPIOB + MODER) = (R(GPIOB + MODER) & ~(0xFu << 6)) | 2u << 6 | 2u << 8;
    R(GPIOC + AFRL) = (R(GPIOC + AFRL) & ~(0xFu << 28)) | 2u << 28;               /* PC7 AF2 */
    R(GPIOC + MODER) = (R(GPIOC + MODER) & ~(3u << 14)) | 2u << 14;
}

void sys_led_set(int on)
{
    R(GPIOC + BSRR) = (on != 0) != (LED_USER_ACTIVE_LOW != 0) ? 1u << 13 : 1u << (13u + 16u);
}

static uint32_t pin(uint32_t n, int on)
{
    return (on != 0) != (LED_NET_ACTIVE_LOW != 0) ? 1u << n : 1u << (n + 16u);
}

void sys_led_net(int wifi, int azure)
{
    R(GPIOB + BSRR) = pin(2u, wifi);
    R(GPIOC + BSRR) = pin(0u, azure);
}

void sys_led_rgb(int on, const uint8_t color[3])
{
    R(TIM3 + 0x34u) = on ? color[0] : 0u;
    R(TIM2 + 0x38u) = on ? color[1] : 0u;
    R(TIM3 + 0x38u) = on ? color[2] : 0u;
}
