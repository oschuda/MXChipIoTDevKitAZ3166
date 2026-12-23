/*
 * sgp30.h - Gassensor Sensirion SGP30 (eCO2 und TVOC) an I2C, C99, ohne Hardwarezugriff, ohne Warten.
 *
 * Der Bus kommt als Funktionen herein (Host-Test gegen einen simulierten Sensor). Alles laeuft als Zustandsautomat:
 * sgp30_step() sendet ein Kommando und kehrt zurueck. Das Ergebnis wird erst ein paar Millisekunden spaeter gelesen
 * (Kommandodauer laut Datenblatt: Messung bis 12 ms, Initialisierung und Feuchte bis 10 ms). Es gibt keine Warteschleife.
 *
 * Ablauf: Suchen (get_serial_id, CRC-geprueft) -> init_air_quality -> alle 1000 ms measure_air_quality. Die ersten 15
 * Messungen liefert der Sensor feste Werte (400 ppm, 0 ppb): Sie gelten nicht als gueltig. Die absolute Feuchte aus dem
 * HTS221 wird mit set_absolute_humidity uebergeben (hoechstens alle 10 s, nur bei Aenderung).
 * Fehlt der Sensor oder fallen drei Lesungen hintereinander aus, wartet der Automat 30 s und sucht dann neu.
 * Eine gespeicherte Baseline gibt es nicht (Flash-Loeschen stoert den Funk).
 */
#ifndef SGP30_H
#define SGP30_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SGP30_ADDR           0x58u
#define SGP30_PERIOD_MS      1000u   /* Messabstand, vom Sensor so verlangt */
#define SGP30_WARMUP_N       15u     /* Messungen mit festen Werten nach init_air_quality */
#define SGP30_RETRY_MS       30000u  /* Wartezeit nach "nicht gefunden" oder Ausfall */
#define SGP30_HUM_MIN_MS     10000u  /* hoechste Rate fuer set_absolute_humidity */
#define SGP30_WAIT_CMD_MS    12u     /* Wartezeit nach einem Kommando, bevor gelesen oder weitergeschickt wird */
#define SGP30_FAIL_MAX       3u      /* Lesefehler in Folge bis "weg" */

typedef struct {
    int   (*write)(void *ctx, uint8_t addr7, const uint8_t *buf, size_t len);   /* 0 = ACK, sonst Fehler */
    int   (*read)(void *ctx, uint8_t addr7, uint8_t *buf, size_t len);          /* 0 = ok */
    void  *ctx;
} sgp30_io_t;

typedef enum {
    SGP30_OFF = 0,        /* nicht zugeschaltet: kein Buszugriff */
    SGP30_SEARCH,         /* Suche startet */
    SGP30_WAIT_ID,        /* get_serial_id gesendet */
    SGP30_WAIT_INIT,      /* init_air_quality gesendet */
    SGP30_IDLE,           /* wartet auf den naechsten Messzeitpunkt */
    SGP30_WAIT_HUM,       /* set_absolute_humidity gesendet */
    SGP30_WAIT_MEAS,      /* measure_air_quality gesendet */
    SGP30_ABSENT          /* nicht gefunden oder ausgefallen, neuer Versuch nach SGP30_RETRY_MS */
} sgp30_state_t;

typedef struct {
    sgp30_io_t    io;
    sgp30_state_t st;
    uint32_t      t_due;          /* naechste Aktion des Automaten */
    uint32_t      t_meas;         /* naechster Messzeitpunkt */
    uint32_t      t_hum;          /* letzte Feuchteuebergabe */
    uint16_t      eco2;           /* ppm */
    uint16_t      tvoc;           /* ppb */
    uint16_t      serial[3];
    uint16_t      hum;            /* gewuenschte absolute Feuchte, 8.8 g/m3, 0 = unbekannt */
    uint16_t      hum_sent;       /* zuletzt uebergebene, 0 = noch nichts */
    uint8_t       warm;           /* Messungen seit init_air_quality, bis SGP30_WARMUP_N */
    uint8_t       fresh;          /* 1 = eco2/tvoc sind gueltige Messwerte */
    uint8_t       found;          /* 1 = Kennung gelesen */
    uint8_t       fails;
    uint32_t      measures;       /* gueltige Messungen insgesamt */
    uint32_t      errors;         /* Bus- oder Pruefsummenfehler insgesamt */
} sgp30_t;

void sgp30_init(sgp30_t *s, const sgp30_io_t *io);                 /* Zustand OFF */
void sgp30_enable(sgp30_t *s, int on, uint32_t now_ms);            /* on: Suche beginnt; off: nichts mehr am Bus */
void sgp30_set_climate(sgp30_t *s, int32_t temp_tenth_c, uint32_t hum_tenth_pct);   /* aus dem HTS221 */

/* Ein Schritt, kehrt sofort zurueck. 1, wenn gerade ein neuer gueltiger Messwert vorliegt, sonst 0. */
int sgp30_step(sgp30_t *s, uint32_t now_ms);

/* 1, wenn eco2 und tvoc gueltig sind (Aufwaermphase vorbei, letzte Messung in Ordnung). */
int sgp30_ready(const sgp30_t *s);
const char *sgp30_state_name(const sgp30_t *s);                    /* fuer "status" */

uint8_t  sgp30_crc8(const uint8_t *p, size_t len);                 /* Polynom 0x31, Startwert 0xFF */
uint16_t sgp30_abs_humidity(int32_t temp_tenth_c, uint32_t hum_tenth_pct);   /* 8.8 g/m3, 0 = nicht brauchbar */

#ifdef __cplusplus
}
#endif

#endif /* SGP30_H */
