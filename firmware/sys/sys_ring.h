/*
 * sys_ring.h - Ringpuffer fuer den seriellen Empfang: ein Erzeuger (Interrupt), ein Verbraucher (Hauptschleife), C99.
 *
 * Kein Sperren noetig: put() schreibt nur head, get() nur tail. Ist der Puffer voll, geht das neue Zeichen verloren
 * und overrun zaehlt (nie ein altes ueberschreiben). Nur auf dem Host geprueft; der Interrupt auf dem Board ist ungemessen.
 */
#ifndef SYS_RING_H
#define SYS_RING_H

#include <stdint.h>

#define SYS_RING_SIZE 256u                    /* Zweierpotenz */

typedef struct {
    volatile uint32_t head;                   /* nur put() */
    volatile uint32_t tail;                   /* nur get() */
    volatile uint32_t overrun;                /* verlorene Zeichen */
    uint8_t           buf[SYS_RING_SIZE];
} sys_ring_t;

void sys_ring_init(sys_ring_t *r);
int  sys_ring_put(sys_ring_t *r, uint8_t c);  /* 0 = abgelegt, -1 = voll (overrun gezaehlt) */
int  sys_ring_get(sys_ring_t *r);             /* 0..255, oder -1 = leer */

#endif
