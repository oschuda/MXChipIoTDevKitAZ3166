/* sys_mem.c - siehe sys_mem.h */
#include "sys_mem.h"

#define FILL 0xC5A5C5A5u

void sys_mem_fill(volatile uint32_t *lo, volatile uint32_t *hi)
{
    while (lo < hi) {
        *lo++ = FILL;
    }
}

uint32_t sys_mem_untouched(const volatile uint32_t *lo, const volatile uint32_t *hi)
{
    const volatile uint32_t *p = lo;

    while (p < hi && *p == FILL) {
        p++;
    }
    return (uint32_t)((uintptr_t)p - (uintptr_t)lo);
}
