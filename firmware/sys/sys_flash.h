/*
 * sys_flash.h - Flash-Zugriff fuer config_store (cfg_flash_t) mit Watchdog-Budgetpruefung (Gate G-F), C99.
 *
 * Sektor 10 und 11 (je 128 KB) sind die beiden Kopien. Loeschen und Programmieren laufen auf dem Board aus dem RAM
 * (der Flash steht waehrenddessen), mit gesperrten Interrupts, und treten den Watchdog (IWDG, 2000 ms) in der Warteschleife.
 * Dieser Teil prueft, was die Hardwareschicht meldet:
 *   - laengste Luecke zwischen zwei Tritten <= SYS_FLASH_GAP_MS (halbe Watchdog-Frist, Reserve fuer Takt- und Zaehlerabweichung)
 *   - Gesamtdauer <= SYS_FLASH_ABORT_MS, sonst bricht die Schleife ab, tritt nicht mehr und der Watchdog setzt zurueck
 * Die tatsaechliche Loeschzeit eines 128-KB-Sektors ist UNGEMESSEN [UNBEKANNT]. Die Werte last/max stehen fuer die Messung bereit.
 */
#ifndef SYS_FLASH_H
#define SYS_FLASH_H

#include "config_store.h"

#define SYS_WDG_TIMEOUT_MS   2000u            /* IWDG, phase2_main.cpp */
#define SYS_FLASH_GAP_MS     1000u            /* hoechste erlaubte Luecke zwischen zwei Tritten */
#define SYS_FLASH_ABORT_MS   10000u           /* Hoechstdauer eines Loeschvorgangs */
#define SYS_FLASH_SECTOR0    10u              /* Kopie 0 = Sektor 10, Kopie 1 = Sektor 11 */
#define SYS_FLASH_COPY_SIZE  0x20000u

/* Ergebnis eines Loeschens oder Programmierens, von der Hardwareschicht gemessen (in Mikrosekunden). */
typedef struct {
    uint32_t total_us;
    uint32_t max_gap_us;                      /* groesster Abstand zwischen zwei Tritten, Anfang und Ende eingeschlossen */
    uint8_t  aborted;                         /* 1 = Hoechstdauer erreicht, Hardwareschicht hat aufgegeben */
} sys_flash_meas_t;

typedef struct {
    void *ctx;
    int (*read)(void *ctx, uint32_t sector, uint32_t off, uint8_t *buf, uint32_t len);          /* 0 = ok */
    int (*erase)(void *ctx, uint32_t sector, sys_flash_meas_t *m);                              /* 0 = ok */
    int (*program)(void *ctx, uint32_t sector, uint32_t off, const uint8_t *buf, uint32_t len, sys_flash_meas_t *m);
} sys_flash_hw_t;

typedef struct {
    sys_flash_hw_t hw;
    uint32_t last_erase_us, max_erase_us;     /* Messwerte fuer G-F */
    uint32_t max_gap_us;                      /* ueber alle Vorgaenge */
    uint32_t erases, programs;
    uint32_t budget_violations;               /* Luecke oder Dauer ausser Budget */
    uint8_t  budget_ok;                       /* 0 sobald eine Verletzung vorkam (haelt bis Neustart) */
    cfg_flash_t cfg;                          /* fuer config_store */
} sys_flash_t;

void sys_flash_init(sys_flash_t *f, const sys_flash_hw_t *hw);
const cfg_flash_t *sys_flash_cfg(sys_flash_t *f);

#endif
