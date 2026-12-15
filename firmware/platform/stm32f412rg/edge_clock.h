/*
 * edge_clock.h - C-Zugriff auf die SysTick-Millisekunden (Phase 2).
 *
 * board::millis() ist C++ ohne C-Bindung. Diese Funktion macht den Zeitstand für
 * C-Code zugänglich, z. B. für firmware/platform/stm32f412rg/app_clock_port.c.
 */
#ifndef EDGE_CLOCK_H
#define EDGE_CLOCK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Millisekunden seit Start (SysTick, 1 kHz). Rückgabe ist ein Zählerstand ohne Vorzeichen. */
uint32_t edge_millis_c(void);

#ifdef __cplusplus
}
#endif

#endif /* EDGE_CLOCK_H */
