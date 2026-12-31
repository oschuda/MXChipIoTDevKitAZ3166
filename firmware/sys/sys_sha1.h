/*
 * sys_sha1.h - SHA-1 (FIPS 180-4), HMAC-SHA1 (RFC 2104), PBKDF2 (RFC 8018) und PRF (IEEE 802.11), eigene Umsetzung, C99.
 * Nur fuer die WPA2-Anmeldung (wpa2.c), die diese Verfahren vorschreibt. Fuer Pruefsummen gibt es sys_sha256.
 */
#ifndef SYS_SHA1_H
#define SYS_SHA1_H

#include <stdint.h>

typedef struct {
    uint32_t h[5];
    uint32_t n;                               /* Bytes bisher */
    uint8_t  buf[64];
} sys_sha1_t;

void sys_sha1_begin(sys_sha1_t *s);
void sys_sha1_add(sys_sha1_t *s, const uint8_t *p, uint32_t len);
void sys_sha1_end(sys_sha1_t *s, uint8_t out[20]);

/* Schluessel hoechstens 64 Byte (laengere kommen bei WPA2 nicht vor): laengere werden auf 64 gekuerzt */
typedef struct { sys_sha1_t in, out; } sys_hmac_t;

void sys_hmac_begin(sys_hmac_t *m, const uint8_t *key, uint32_t key_len);
void sys_hmac_end(sys_hmac_t *m, uint8_t out[20]);          /* Daten vorher mit sys_sha1_add(&m->in, ...); loescht m */

/* PBKDF2-HMAC-SHA1 mit 4096 Runden und 32 Byte Ergebnis (WPA2-PMK), in Teilschritten */
#define SYS_PBKDF2_ROUNDS 8192u                /* zwei Bloecke zu je 4096 */
typedef struct {
    uint32_t in[5], out[5];                   /* Zustand nach dem Schluesselblock */
    uint32_t u[5], t[5];
    uint32_t left;                            /* Runden bis zum Ende */
    uint8_t  salt[32];
    uint8_t  salt_len;
    uint8_t  key[32];
} sys_pbkdf2_t;

void sys_pbkdf2_begin(sys_pbkdf2_t *p, const char *pass, uint32_t pass_len, const uint8_t *salt, uint32_t salt_len);
int  sys_pbkdf2_step(sys_pbkdf2_t *p, uint32_t rounds);     /* 1 = fertig, key gilt */

/* Schluesselableitung PRF-n (IEEE 802.11, Abschnitt 12.7.1.2): HMAC(key, label | 0 | data | Zaehler) */
void sys_prf(const uint8_t *key, uint32_t key_len, const char *label, const uint8_t *data, uint32_t data_len,
             uint8_t *out, uint32_t out_len);

void sys_wipe(void *p, uint32_t len);         /* wird vom Uebersetzer nicht weggelassen */
int  sys_differ(const uint8_t *a, const uint8_t *b, uint32_t len);   /* 0 = gleich; Laufzeit haengt nicht vom Inhalt ab */

#endif
