/* sys_sha256.h - SHA-256 (FIPS 180-4), eigene Umsetzung, C99. Prueft Firmware und NVRAM des WLAN-Chips vor der Verwendung. */
#ifndef SYS_SHA256_H
#define SYS_SHA256_H

#include <stdint.h>

typedef struct {
    uint32_t h[8];
    uint8_t  buf[64];
    uint32_t n;                               /* Bytes in buf */
    uint64_t total;
} sys_sha256_t;

void sys_sha256_begin(sys_sha256_t *s);
void sys_sha256_add(sys_sha256_t *s, const uint8_t *p, uint32_t len);
void sys_sha256_end(sys_sha256_t *s, uint8_t out[32]);

#endif
