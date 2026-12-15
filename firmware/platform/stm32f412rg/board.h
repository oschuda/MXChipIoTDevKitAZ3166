/*
 * Board-Schicht für MXChip AZ3166 (Phase 1, AP 2 und AP 4).
 *
 * Diese Schnittstelle ist die einzige Stelle, an der die Anwendung auf die Plattform zugreift.
 * Der Core und die Anwendung kennen keine Register.
 */

#pragma once

#include <stdint.h>

/* Compile-Schalter: Independent Watchdog. Standard aus, bis der Ablauf auf dem Board geprüft ist. */
#ifndef EDGE_IWDG_ENABLE
#define EDGE_IWDG_ENABLE 0
#endif

/* Nur für den IWDG-Test: ab dieser Zeit (ms) wird nicht mehr gefüttert. 0 = aus. */
#ifndef EDGE_IWDG_TEST_HANG_MS
#define EDGE_IWDG_TEST_HANG_MS 0
#endif

namespace board {

/* Takt auf HSI (16 MHz) und SysTick auf 1 kHz. Kein PLL-Umschalten in diesem Schritt. */
void clock_init();

/* Millisekunden seit Start (SysTick-gezählt) */
uint32_t millis();

/* Serielle Konsole USART6, 115200 Bd, 8N1, nur Senden, Polling. */
void uart_init();

/* Ein Zeichen senden. Gibt false zurück, wenn nach begrenzter Wartezeit kein Platz frei ist. */
bool uart_putc(char c);

/*
 * Reset-Ursache: liest die RCC_CSR-Flags und löscht sie danach.
 * Rückgabe: Bitmaske wie RCC_CSR (Bit 25 bis 31). 0 bedeutet, dass keine Flags gesetzt waren.
 */
uint32_t reset_flags_read_and_clear();

/* Ergebnis von watchdog_start. Bei allen Werten außer InvalidTimeout läuft der Watchdog. */
enum class WatchdogStatus {
    Ok,                      /* läuft mit dem gewünschten Timeout */
    InvalidTimeout,          /* nicht gestartet */
    PrescalerUpdateTimeout,  /* läuft, PVU blieb gesetzt */
    ReloadUpdateTimeout,     /* läuft, RVU blieb gesetzt */
    BothUpdateTimeout        /* läuft, PVU und RVU blieben gesetzt */
};

/*
 * Independent Watchdog starten. Timeout in ms, maximal 4095.
 * Der Takt ist der interne LSI (ca. 32 kHz, Toleranz ungeprüft), Teiler 32, etwa 1 Tick pro ms.
 * Nach dem Start kann der Watchdog nicht mehr angehalten werden (Hardwareverhalten).
 * Bei einem Update-Timeout gilt möglicherweise der Standard-Timeout (nominal 512 ms).
 * Die Anwendung muss deshalb auch dann weiter füttern. Setzt einen laufenden SysTick voraus.
 */
WatchdogStatus watchdog_start(uint32_t timeout_ms);

/* Watchdog zurücksetzen. Ohne Wirkung, wenn der Watchdog nicht gestartet wurde. */
void watchdog_kick();

}  // namespace board
