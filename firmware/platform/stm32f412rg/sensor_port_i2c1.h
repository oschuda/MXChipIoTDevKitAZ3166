/*
 * Sensor-Port über I2C1 (PB8/PB9) für HTS221, LSM6DSL und LIS2MDL. Reines C, ohne HAL, ohne Interrupts.
 *
 * Status: NICHT IM RELEASE-PFAD. Nicht in CMake eingebunden. Nicht hardwaregeprüft.
 *
 * Adressen (7 Bit, Schaltplan EVK3166MS Blatt 3, Pin-Beschaltung und Datenblätter):
 *   HTS221  0x5F  (fest)
 *   LSM6DSL 0x6A  (SA0 an GND)
 *   LIS2MDL 0x1E  (fest). Datenblatt DS12144 Rev. 6.
 * LPS22HB (0x5C), NAU88C10 (0x1A) und STSAFE-A100 werden in diesem Port NICHT angesprochen.
 *
 * Taktrate: SENSOR_PORT_I2C1_SPEED. Standard 100 kHz. Fast-Mode (ca. 381 kHz) ist wählbar.
 * Die Taktrate auf dem Schaltplan ist nicht festgelegt, deshalb ist der Wert hier konfigurierbar.
 *
 * Die Callbacks tragen die Namen, die die Treiber erwarten (HTS221_io_*, LSM6DSL_io_*, stmdev-Callbacks).
 * Rückgabe: 0 = OK, ungleich 0 = Fehler (Konvention der ST-Treiber).
 */
#ifndef SENSOR_PORT_I2C1_H
#define SENSOR_PORT_I2C1_H

#include <stdint.h>

#include "i2c1_poll.h"
#include "lis2mdl_reg.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Bustaktrate. Änderung nur hier, nach Schaltplanabgleich. */
#define SENSOR_PORT_I2C1_SPEED  I2C1_POLL_SPEED_100K

#define SENSOR_PORT_ADDR_HTS221   0x5Fu
#define SENSOR_PORT_ADDR_LSM6DSL  0x6Au
#define SENSOR_PORT_ADDR_LIS2MDL  0x1Eu

/* WHO_AM_I-Ergebnisse. Erwartete Werte: HTS221 0xBC (Reg 0x0F), LSM6DSL 0x6A (Reg 0x0F), LIS2MDL 0x40 (Reg 0x4F). */
typedef struct {
    int     rc_hts221;
    uint8_t id_hts221;
    int     rc_lsm6dsl;
    uint8_t id_lsm6dsl;
    int     rc_lis2mdl;
    uint8_t id_lis2mdl;
} sensor_port_whoami_t;

/* Startet den Bus mit SENSOR_PORT_I2C1_SPEED. */
int sensor_port_i2c1_init(void);

/* Liest die drei WHO_AM_I-Register. Rückgabe 0, wenn alle drei Adressen antworten und die IDs stimmen. */
int sensor_port_i2c1_whoami(sensor_port_whoami_t *out);

/* Füllt den stmdev-Kontext für den LIS2MDL-Treiber (write/read/mdelay). */
void sensor_port_i2c1_lis2mdl_ctx(stmdev_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif
