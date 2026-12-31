/*
 * sys_aes.h - AES-128-Entschluesselung (FIPS 197) und Key Unwrap (RFC 3394), eigene Umsetzung, C99.
 * Nur zum Auspacken des Gruppenschluessels bei der WPA2-Anmeldung. Die Funkdaten verschluesselt der Chip selbst.
 */
#ifndef SYS_AES_H
#define SYS_AES_H

#include <stdint.h>

#define SYS_UNWRAP_MAX 512u

typedef struct {
    uint32_t rk[44];
    uint32_t td[256];
    uint8_t  inv[256];
} sys_aes_t;                                  /* 1,5 KB, liegt nur waehrend des Auspackens auf dem Stapel */

void sys_aes_key(sys_aes_t *a, const uint8_t key[16]);
void sys_aes_decrypt(const sys_aes_t *a, uint8_t b[16]);

/* Packt buf (len Byte, 24 bis SYS_UNWRAP_MAX, Vielfaches von 8) an Ort und Stelle aus: Klartext ab buf + 8, len - 8 Byte.
 * 0 = ok, -1 = Laenge falsch oder Pruefwert falsch; bei falschem Pruefwert ist buf danach geloescht. */
int  sys_key_unwrap(const uint8_t kek[16], uint8_t *buf, uint32_t len);

#endif
