/*
 * sys_hw.h - Hardwareschichten der Bausteine in firmware/sys fuer den STM32F412RG (nur ARM). C99.
 *
 * Alles hier ist gegen RM0402 geschrieben und mit arm-none-eabi-gcc uebersetzt, aber auf dem Board NICHT gelaufen:
 * Flash-Zeiten, DMA, Interrupts, 48-MHz-Takt fuer den Zufallsgenerator, SDIO-Takt und Signale sind [UNBEKANNT].
 */
#ifndef SYS_HW_H
#define SYS_HW_H

#include <stdint.h>
#include "sys_flash.h"
#include "sys_rng.h"
#include "sys_ring.h"
#include "sys_sdio.h"

#define SYS_HW_CPU_MHZ 16u                    /* HSI, wie clock_init */

/* Zeitzaehler (DWT_CYCCNT) einschalten. Vor Flash und SDIO aufrufen. */
void sys_hw_cycles_init(void);

/* Flash: nur Sektor 10 und 11 sind beschreibbar, alles andere wird abgelehnt (Abbild und Blob-Bereich sind tabu). */
const sys_flash_hw_t *sys_flash_stm32(void);

/* Zufallsgenerator: schaltet die PLL nur fuer PLLQ (48 MHz) ein, SYSCLK bleibt HSI. 0 = ok. */
int  sys_rng_stm32_init(void);
const sys_rng_hw_t *sys_rng_stm32(void);

/* Serieller Empfang: USART6 RX (PA12) mit Interrupt in einen Ringpuffer. */
void sys_uart_rx_init(sys_ring_t *r);

/* SDIO mit DMA2 Stream 3 Kanal 4. sdio erhaelt Meldungen der Karte aus dem Interrupt. */
const sys_sdio_hw_t *sys_sdio_stm32(sys_sdio_t *sdio, uint32_t (*millis)(void));

/* Zustandsanzeige: Benutzer-LED PC13 (an = high laut Schaltplan [UNBEKANNT]: Polaritaet ungemessen) */
void sys_led_init(void);
void sys_led_set(int on);

#endif
