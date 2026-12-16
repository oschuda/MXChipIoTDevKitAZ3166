/*
 * sys_rng.h - Zufallszahlen aus dem Hardware-Generator (STM32F412RG) mit Pruefung, fail-closed, C99.
 *
 * Verwendet nur fuer lwIP (Portnummern, DNS-Kennungen, TCP-Anfangsnummern, DHCP-Kennung). Die Schluessel der WPA2-Aushandlung
 * entstehen in der Firmware des Chips (Herkunft [UNBEKANNT]). Ist die Quelle ausgefallen, bleibt sie ausgefallen bis
 * zum Neustart: sys_rng_ok() ist dann 0 und das Netz wird nicht gestartet oder beendet.
 * Der Hardwarezugriff steht in sys_rng_stm32.c; Verhalten des echten Generators ist ungemessen.
 */
#ifndef SYS_RNG_H
#define SYS_RNG_H

#include <stdint.h>

#define SYS_RNG_DRDY 1u                       /* Wert bereit */
#define SYS_RNG_CECS 2u                       /* Taktfehler */
#define SYS_RNG_SECS 4u                       /* Startfehler (Seed) */

typedef struct {
    void     *ctx;
    uint32_t (*status)(void *ctx);            /* SYS_RNG_* */
    uint32_t (*data)(void *ctx);              /* nur wenn DRDY */
    void     (*recover)(void *ctx);           /* nach Fehler: Generator neu starten */
} sys_rng_hw_t;

#define SYS_RNG_POLLS     100000u             /* Wartegrenze je Wort (Aufrufe von status) */
#define SYS_RNG_RECOVERS  3u                  /* Wiederanlaeufe, danach gesperrt */
#define SYS_RNG_SELFTEST  16u                 /* Worte beim Start */

typedef struct {
    sys_rng_hw_t hw;
    uint32_t     last;
    uint32_t     words;
    uint32_t     errors;                      /* Fehler- und Timeoutereignisse */
    uint8_t      have_last;
    uint8_t      failed;                      /* 1 = gesperrt */
    uint8_t      recovers;
} sys_rng_t;

/* Selbsttest: SYS_RNG_SELFTEST Worte, nicht alle gleich, nicht alle 0. 0 = ok, -1 = gesperrt. */
int  sys_rng_init(sys_rng_t *g, const sys_rng_hw_t *hw);
/* Ein Wort. 0 = ok, -1 = Quelle gesperrt (*out unveraendert). */
int  sys_rng_u32(sys_rng_t *g, uint32_t *out);
int  sys_rng_ok(const sys_rng_t *g);

#endif
