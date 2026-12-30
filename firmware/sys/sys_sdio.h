/*
 * sys_sdio.h - SDIO-Bus fuer den WLAN-Treiber im Dauerbetrieb (bcm_bus_t), C99. Portabler Teil.
 *
 * Alles, was ohne Register geht, steht hier und ist auf dem Host geprueft: Befehlswahl (CMD52 fuer ein Byte, CMD53 sonst),
 * Bytemodus oder Bloecke zu 64 Byte, Laengenpruefung, ausgerichteter Zwischenpuffer (die DMA-Schicht braucht 4 Byte
 * Ausrichtung, der Treiber garantiert keine), nichtblockierende Kartensuche mit Frist, IRQ-Merker, Zaehler.
 * Die Register und der DMA (SDIO, DMA2 Stream 3) stehen in sys_sdio_stm32.c. Ihr Verhalten ist UNGEMESSEN.
 */
#ifndef SYS_SDIO_H
#define SYS_SDIO_H

#include "bcm_drv.h"

#define SYS_SDIO_BUF_WORDS 512u               /* 2048 Byte Zwischenpuffer */
#define SYS_SDIO_BLOCK     64u
#define SYS_SDIO_HIST      6u
#define SYS_SDIO_ENUM_MS   1000u              /* Frist der Kartensuche */

typedef struct {
    void *ctx;
    int      (*power)(void *ctx, int on);                                   /* 0 = ok */
    int      (*enum_step)(void *ctx, uint32_t now_ms);                      /* 0 fertig, 1 laeuft, -1 Fehler */
    int      (*cmd52)(void *ctx, int wr, uint8_t fn, uint32_t addr, uint8_t val, uint8_t *out);   /* 0 = ok */
    int      (*cmd53)(void *ctx, int wr, uint8_t fn, uint32_t addr, uint32_t *buf, uint32_t len, int blocks); /* 0 = ok */
    int      (*wide4)(void *ctx);                                           /* 4-Bit-Bus und Betriebstakt */
    int      (*irq_pending)(void *ctx);                                     /* NULL erlaubt */
    uint32_t (*now_ms)(void *ctx);
    uint32_t (*last_error)(void *ctx);                                      /* Ursache des letzten Fehlers, NULL erlaubt */
} sys_sdio_hw_t;

typedef struct {
    sys_sdio_hw_t hw;
    uint32_t      buf[SYS_SDIO_BUF_WORDS];
    uint8_t       stage;                      /* 0 aus, 1 Suche, 2 Busbreite lesen, 3 Busbreite setzen, 4 Betriebstakt, 5 fertig */
    uint32_t      t_start;
    volatile uint8_t irq_flag;
    uint32_t      n52, n53, errors, bad_len, enum_fail;
    uint32_t      max_len;
    /* erster Fehler der letzten Fehlerfolge: Was danach kommt, ist meist nur das Aufraeumen */
    uint8_t       in_error, err_wr, err_fn;
    uint32_t      err_addr, err_len, err_code;
    /* die letzten Fehler einzeln, hist_n - 1 ist der juengste (Stelle: Nummer modulo SYS_SDIO_HIST) */
    struct { uint32_t t, addr, code; uint16_t len; uint8_t wr, fn; } hist[SYS_SDIO_HIST];
    uint32_t      hist_n;
    uint8_t       last_wr, last_fn, prev_wr, prev_fn;         /* letzte Uebertragung und die vor dem ersten Fehler der Folge */
    uint16_t      last_len, prev_len;
    /* fuellt die Hardwareschicht: nach dem Schreiben mindestens 10 us belegt, laengste Zeit in us, abgelehnt oder nicht frei,
     * DAT0 schon vor einem Befehl auf 0 */
    uint32_t      wr_busy, wr_max, wr_fail, low_n;
    uint32_t      abort_n, abort_code;        /* Abbruchbefehle an Funktion 1: Zahl und Ergebnis des letzten, 0 = angenommen */
} sys_sdio_t;

void sys_sdio_init(sys_sdio_t *s, const sys_sdio_hw_t *hw);
void sys_sdio_bus(sys_sdio_t *s, bcm_bus_t *bus);                  /* fuellt bus fuer bcm_drv */
void sys_sdio_irq_notify(sys_sdio_t *s);                           /* aus dem Interrupt: Chip meldet etwas */

#endif
