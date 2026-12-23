/*
 * mgas.h - Grove Multichannel Gas Sensor V2 (Seeed, I2C-Adresse 0x08) mit vier Elementen:
 * GM-102B (NO2), GM-302B (Ethanol), GM-502B (VOC), GM-702B (CO). C99, ohne Hardwarezugriff, ohne Warten.
 *
 * Protokoll nach der Bibliothek Seeed_Arduino_MultiGas (MIT): Kanalkommando senden (1 Byte: 0x01, 0x03, 0x05, 0x07),
 * danach 4 Byte lesen, little-endian. Der Wert ist der Rohwert des Wandlers (Zaehlwert, 10 Bit). Eine Umrechnung in ppm
 * liefert der Hersteller nicht, sie wird hier auch nicht erfunden: Gemeldet werden Rohwerte. Heizer ein: 0xFE.
 * Die Aufheizzeit nennt der Hersteller nicht [UNBEKANNT]: Bis MGAS_WARMUP_MS nach dem Einschalten gelten die Werte
 * als nicht gueltig (vorsichtiger Annahmewert, am Geraet zu pruefen).
 *
 * Ablauf: Suchen (0xFE senden, ACK = da) -> je Messzeitpunkt (1000 ms) vier Kanaele nacheinander: senden, MGAS_WAIT_MS
 * warten, lesen. Drei Fehler in Folge oder fehlender Sensor: 30 s Pause, dann neue Suche. Keine Warteschleife.
 */
#ifndef MGAS_H
#define MGAS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MGAS_ADDR        0x08u
#define MGAS_PERIOD_MS   1000u
#define MGAS_WAIT_MS     2u         /* Pause nach dem Kommando (Hersteller: 1 ms) */
#define MGAS_RETRY_MS    30000u
#define MGAS_WARMUP_MS   30000u     /* Annahme, vom Hersteller nicht angegeben */
#define MGAS_FAIL_MAX    3u
#define MGAS_CH          4u
#define MGAS_RAW_MAX     0xFFFFu    /* groessere Lesewerte gelten als Lesefehler */

#define MGAS_CMD_HEAT_ON 0xFEu

typedef struct {
    int   (*write)(void *ctx, uint8_t addr7, const uint8_t *buf, size_t len);   /* 0 = ACK, sonst Fehler */
    int   (*read)(void *ctx, uint8_t addr7, uint8_t *buf, size_t len);          /* 0 = ok */
    void  *ctx;
} mgas_io_t;

typedef enum {
    MGAS_OFF = 0,
    MGAS_SEARCH,
    MGAS_IDLE,
    MGAS_WAIT_READ,      /* Kanalkommando gesendet, Lesen steht an */
    MGAS_ABSENT
} mgas_state_t;

typedef struct {
    mgas_io_t    io;
    mgas_state_t st;
    uint32_t     t_due;
    uint32_t     t_meas;
    uint32_t     t_on;            /* Beginn der Aufheizzeit */
    uint32_t     raw[MGAS_CH];    /* NO2, Ethanol, VOC, CO */
    uint32_t     cur[MGAS_CH];    /* Rundenpuffer */
    uint8_t      ch;              /* laufender Kanal */
    uint8_t      fresh;           /* 1 = raw[] ist eine vollstaendige, junge Runde */
    uint8_t      fails;
    uint32_t     rounds;
    uint32_t     errors;
} mgas_t;

void mgas_init(mgas_t *m, const mgas_io_t *io);
void mgas_enable(mgas_t *m, int on, uint32_t now_ms);
/* Ein Schritt, kehrt sofort zurueck. 1, wenn gerade eine vollstaendige Runde fertig wurde und gueltig ist. */
int  mgas_step(mgas_t *m, uint32_t now_ms);
int  mgas_ready(const mgas_t *m);
const char *mgas_state_name(const mgas_t *m);

#ifdef __cplusplus
}
#endif

#endif /* MGAS_H */
