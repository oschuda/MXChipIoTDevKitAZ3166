/*
 * sys_mem.h - Speicherverbrauch fuer "status". C99, ohne Heap.
 *
 * Stapelspeicher: Nach dem Start wird der freie Bereich zwischen den festen Daten und dem Stapel mit einem Muster gefuellt.
 * Was davon noch steht, hat der Stapel nie erreicht. Der Hoechststand gilt also seit dem Start und sinkt nicht.
 */
#ifndef SYS_MEM_H
#define SYS_MEM_H

#include <stdint.h>

typedef struct {
    uint32_t flash_used, flash_size;          /* Abbild und seine Grenze (Sektor 5: Herstellerdaten) */
    uint32_t ram_fixed, ram_size;             /* feste Daten (.data, .bss) und ganzer Arbeitsspeicher */
    uint32_t stack_max, stack_size;           /* hoechster Stand seit dem Start und Platz bis zu den festen Daten */
} sys_mem_t;

/* [lo, hi) mit dem Muster fuellen */
void     sys_mem_fill(volatile uint32_t *lo, volatile uint32_t *hi);
/* Bytes ab lo, in denen das Muster noch lueckenlos steht */
uint32_t sys_mem_untouched(const volatile uint32_t *lo, const volatile uint32_t *hi);

/* Auf dem Ziel (sys_mem_stm32.c). init einmal, so frueh wie moeglich. */
void     sys_mem_init(void);
void     sys_mem_read(sys_mem_t *m);

#endif
