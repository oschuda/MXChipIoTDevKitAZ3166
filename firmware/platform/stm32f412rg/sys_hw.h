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

/* Benutzer-LED PC13 und RGB-LED PB4 rot, PB3 gruen, PC7 blau per PWM (TIM3 CH1, TIM2 CH2, TIM3 CH2, rund 996 Hz).
 * Polaritaet und Farbzuordnung der Pins sind am Board ungemessen [UNBEKANNT]. Nach sys_led_init() ist alles aus. */
void sys_led_init(void);
void sys_led_set(int on);
void sys_led_net(int wifi, int azure);        /* gruen PB2, blau PC0 */
void sys_led_rgb(int on, const uint8_t color[3]);

/* Tasten. sys_keys_read: Bit 0 = Taste A (PA4), Bit 1 = Taste B (PA10). 1 = gedrueckt (Pin auf Masse) */
void     sys_keys_init(void);
uint32_t sys_keys_read(void);

/* Externen Flash (2 MB) zum Lesen ab SYS_QSPI_MAP einblenden, Rueckgabe ist diese Adresse. Beliebig oft aufrufbar, nie schreibend. */
#define SYS_QSPI_MAP 0x90000000u
uint32_t sys_qspi_map(void);

/* Kennung aus dem Backup-Register lesen und dort loeschen. Einmal nach dem Start rufen (restart_cause). */
uint32_t sys_reset_marker_take(void);
void     sys_reset_marker_put(uint32_t marker);
/* Zwei Werte, die einen Reset ueberstehen, nicht aber den Verlust der Versorgung: 0 Zahl der Starts, 1 Laufzeit in ms */
void     sys_reset_keep(uint32_t i, uint32_t v);
uint32_t sys_reset_kept(uint32_t i);
/* Kennung ablegen und den Prozessor zuruecksetzen. Kehrt nicht zurueck. */
void     sys_reset_now(uint32_t marker);

#endif
