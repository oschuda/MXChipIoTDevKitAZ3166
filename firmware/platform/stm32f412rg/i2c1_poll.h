/*
 * I2C1, Polling-Master. Reines C auf Registerebene, ohne HAL, ohne Interrupts.
 *
 * Status: NICHT IM RELEASE-PFAD. Nicht in CMake eingebunden. Nicht hardwaregeprüft.
 * Pins: PB8 = SCL, PB9 = SDA (AF4, Open-Drain, Pull-up). Quelle: Schaltplan EVK3166MS
 *       Blatt 2 (Netznamen PB8/I2C1_SCL, PB9/I2C1_SDA), Bildprüfung.
 * Takt: wählbar bei i2c1_poll_init(). Bei PCLK1 = 16 MHz (HSI, siehe system_clock.cpp):
 *   - I2C1_POLL_SPEED_100K: Standard-Mode, CCR = 80, TRISE = 17.
 *   - I2C1_POLL_SPEED_400K: Fast-Mode, DUTY = 0, CCR = 14 (ca. 381 kHz, unter 400 kHz), TRISE = 6.
 *
 * Jede Warteschleife ist begrenzt (I2C1_POLL_WAIT_MAX). Bei Fehlern wird STOP gesendet.
 */
#ifndef I2C1_POLL_H
#define I2C1_POLL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define I2C1_POLL_OK           0
#define I2C1_POLL_ERR_ARG     (-1)
#define I2C1_POLL_ERR_TIMEOUT (-2)
#define I2C1_POLL_ERR_NACK    (-3)
#define I2C1_POLL_ERR_BUS     (-4)

typedef enum {
    I2C1_POLL_SPEED_100K = 0,  /* Standard-Mode, 100 kHz */
    I2C1_POLL_SPEED_400K = 1   /* Fast-Mode, ca. 381 kHz */
} i2c1_poll_speed_t;

/* Aktiviert Takt und Pins, setzt den Takt, schaltet PE ein.
 * Mehrfacher Aufruf ist erlaubt. Ein erneuter Aufruf mit anderem Takt setzt nur den Takt neu. */
int i2c1_poll_init(i2c1_poll_speed_t speed);

/* Schreibtransaktion: START, Adresse (7 Bit) + W, head[], body[], STOP.
 * head und body werden hintereinander gesendet, ohne Kopie.
 * Register-Schreiben: head = Registeradresse, body = Daten. */
int i2c1_poll_write(uint8_t addr7, const uint8_t *head, size_t head_len,
                    const uint8_t *body, size_t body_len);

/* Lesen ohne Registeradresse: START, Adresse + R, len Bytes, STOP. len >= 1. Fuer Geraete mit Kommandos
 * statt Registern (SGP30). Gleiche Empfangsfolge wie i2c1_poll_read_reg. */
int i2c1_poll_read(uint8_t addr7, uint8_t *buf, size_t len);

/* Adressprobe ohne Datenbyte. OK = ACK, I2C1_POLL_ERR_NACK = keine Antwort. */
int i2c1_poll_probe(uint8_t addr7);

/* Registerlesen: START, Adresse + W, reg, RESTART, Adresse + R, len Bytes, STOP.
 * len >= 1. Die Sequenz für 1, 2 und mehr Bytes folgt RM0402 (ACK/POS-Handhabung). */
int i2c1_poll_read_reg(uint8_t addr7, uint8_t reg, uint8_t *buf, size_t len);

/* Abschalten des Busses (PE = 0). Danach liefern alle Zugriffe ARG, bis i2c1_poll_init()
 * erneut aufgerufen wird. Für das Abbruchverhalten (2.33 B). */
void i2c1_poll_disable(void);

#ifdef __cplusplus
}
#endif

#endif
