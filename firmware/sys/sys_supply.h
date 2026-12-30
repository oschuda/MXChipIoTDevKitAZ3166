/*
 * sys_supply.h - Tiefststand der Versorgung (VDDA), aus der inneren Referenz des ADC. C99, Rechenteil ohne Hardware.
 *
 * Der ADC wandelt die Referenz fortlaufend (rund alle 12 us). Sinkt die Versorgung, steigt der Rohwert. Eine Schwelle im ADC
 * (Analog-Watchdog) meldet nur neue Hoechstwerte, dadurch kostet die Messung fast keine Rechenzeit.
 * Grenzen: gemessen wird die gefilterte Versorgung des Prozessors, nicht die Anschluesse des WLAN-Chips. Kuerzere Einbrueche und
 * Einbrueche nur dort bleiben unsichtbar. Ein gemessener Einbruch belegt etwas, ein fehlender schliesst nichts aus.
 */
#ifndef SYS_SUPPLY_H
#define SYS_SUPPLY_H

#include <stdint.h>

typedef struct {
    volatile uint32_t top;                    /* hoechster Rohwert der laufenden Sekunde */
    uint32_t          prev, all;              /* ... der vorigen und seit dem Start */
    uint32_t          cal;                    /* Rohwert der Referenz bei 3,3 V (Werk) */
    uint32_t          t, t_low;               /* Sekunden seit dem Start, und wann der Tiefststand auftrat */
    uint32_t          sum, n;                 /* Mittel der Tiefstwerte je Sekunde */
    volatile uint32_t dips;                   /* so oft fiel VDD unter die Schwelle des Prozessors (nominell 2,9 V) */
} sys_supply_t;

uint32_t supply_mv(const sys_supply_t *s, uint32_t raw);        /* 0 = kein Wert */
uint32_t supply_sample(sys_supply_t *s, uint32_t raw);          /* neuer Hoechstwert; Rueckgabe: neue Schwelle */
void     supply_second(sys_supply_t *s);
uint32_t supply_recent(const sys_supply_t *s);                  /* tiefster Wert der letzten ein bis zwei Sekunden, mV */

/* Auf dem Ziel (sys_supply_stm32.c). s bleibt in Benutzung. tick einmal je Sekunde. */
void     sys_supply_init(sys_supply_t *s);
void     sys_supply_tick(void);

#endif
