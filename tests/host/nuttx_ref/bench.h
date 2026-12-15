/* bench.h - gemeinsame Last fuer den Laufzeitvergleich. Beide Pfade bekommen dieselben Faelle. */
#ifndef BENCH_H
#define BENCH_H

#include <stdint.h>

#define BENCH_BUF 1600u

typedef enum {
    LOAD_CONTROL,               /* Anfrage bauen und senden, Antwort empfangen und kopieren */
    LOAD_TX,                    /* Datenrahmen bauen und senden */
    LOAD_RX                     /* Rahmen empfangen und zerlegen */
} bench_kind_t;

typedef struct {
    /* CONTROL */
    const char *name;
    uint8_t     set;
    uint32_t    len;            /* Daten der Anfrage bzw. Ethernet-Laenge */
    uint8_t     data[BENCH_BUF];
    /* fertiger Empfangsrahmen: Antwort (CONTROL) oder Fall (RX) */
    uint32_t    rx_len;
    uint8_t     rx[BENCH_BUF];
} bench_case_t;

/* "Bus": reine Kopie, fuer beide Pfade derselbe Code in einer eigenen Uebersetzungseinheit. */
extern uint8_t bench_sink[BENCH_BUF];
extern uint32_t bench_bytes, bench_regs;   /* Zaehler: beide Pfade muessen gleich viel bewegen */
void bench_bus_write(const uint8_t *p, uint32_t n);
void bench_bus_read(uint8_t *p, const uint8_t *from, uint32_t n);
void bench_bus_reg(void);

/* Verarbeitet n Faelle einmal. Rueckgabe: Zahl der angenommenen Faelle. */
uint32_t own_pass(bench_kind_t k, bench_case_t *c, uint32_t n);
uint32_t ref_pass(bench_kind_t k, bench_case_t *c, uint32_t n);
void     own_bench_init(void);       /* definierter Ausgangszustand */
void     ref_bench_init(void);

/* Rueckstaende nach einer Messreihe: NULL = sauber, sonst Beschreibung. sent: Sendungen seit init. */
const char *own_state(bench_kind_t k, uint32_t sent);
const char *ref_state(bench_kind_t k, uint32_t sent);

/* Ergebnisse des letzten Vorgangs fuer den Inhaltsvergleich ausserhalb der Messung. */
extern uint8_t own_answer[BENCH_BUF], ref_answer[BENCH_BUF];
extern uint8_t own_event[48], ref_event[48];

/* Gleiche Lage der Rahmenpuffer: sonst misst man die Ausrichtung der Kopie statt des Codecs. */
uintptr_t ref_buffer(void);
void      own_set_buffer(uintptr_t like);

/* Zusatzarbeit von NuttX, einzeln gemessen (nur zur Erklaerung der Unterschiede). */
void ref_diag_frame(uint32_t n);    /* Rahmenpuffer holen und zurueckgeben */
void ref_diag_malloc(uint32_t n);   /* kmm_malloc/kmm_free mit 64 Byte, wie bei GET */

#endif
