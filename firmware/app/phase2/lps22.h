/*
 * lps22.h - Luftdruck mit dem LPS22HB (I2C 0x5C), eigene Fassung nach dem Datenblatt DS11211. C99, ohne Hardwarezugriff.
 *
 * Ein Ausfall fuehrt nie zum Sensorabbruch: Der Wert ist dann ungueltig, und die Einrichtung wird im naechsten Rahmen wiederholt.
 */
#ifndef LPS22_H
#define LPS22_H

#include <stdint.h>

#define LPS22_ADDR 0x5Cu

typedef struct {
    int (*write)(void *ctx, uint8_t reg, uint8_t value);                /* 0 = ok */
    int (*read)(void *ctx, uint8_t reg, uint8_t *buf, uint32_t n);      /* 0 = ok, Registeradresse zaehlt weiter */
    void *ctx;
} lps22_io_t;

typedef struct {
    lps22_io_t io;
    uint8_t    ready;                   /* eingerichtet */
    uint8_t    ok;                      /* tenth_hpa gilt */
    uint16_t   tenth_hpa;               /* Druck am Ort, nicht auf Meereshoehe umgerechnet */
    uint32_t   errors;
} lps22_t;

void lps22_init(lps22_t *s, const lps22_io_t *io);

/* Einmal je Messrahmen: richtet ein, falls noetig, und liest. Hoechstens drei kurze Buszugriffe. Ergebnis in ok und tenth_hpa. */
void lps22_step(lps22_t *s);

#endif
