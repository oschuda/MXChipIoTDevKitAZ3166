/* sys_supply.c - siehe sys_supply.h */
#include "sys_supply.h"

uint32_t supply_mv(const sys_supply_t *s, uint32_t raw)
{
    return raw == 0u ? 0u : 3300u * s->cal / raw;
}

uint32_t supply_sample(sys_supply_t *s, uint32_t raw)
{
    if (raw > s->top) {
        s->top = raw;
    }
    return s->top;
}

void supply_second(sys_supply_t *s)
{
    uint32_t top = s->top;

    s->t++;
    if (top == 0u) {
        return;                               /* nichts gemessen: der vorige Wert bleibt stehen */
    }
    s->top = 0u;
    s->prev = top;
    if (top > s->all) {
        s->all = top;
        s->t_low = s->t;
    }
    if (s->n >= 0x80000u) {
        s->sum /= 2u;
        s->n /= 2u;
    }
    s->sum += supply_mv(s, top);
    s->n++;
}

uint32_t supply_recent(const sys_supply_t *s)
{
    uint32_t top = s->top;

    return supply_mv(s, top > s->prev ? top : s->prev);
}
