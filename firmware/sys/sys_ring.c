#include "sys_ring.h"

void sys_ring_init(sys_ring_t *r)
{
    uint32_t i;

    r->head = 0u; r->tail = 0u; r->overrun = 0u;
    for (i = 0; i < SYS_RING_SIZE; i++) r->buf[i] = 0u;
}

int sys_ring_put(sys_ring_t *r, uint8_t c)
{
    uint32_t h = r->head, t = r->tail;

    if (((h + 1u) & (SYS_RING_SIZE - 1u)) == (t & (SYS_RING_SIZE - 1u))) {
        r->overrun++;
        return -1;
    }
    r->buf[h & (SYS_RING_SIZE - 1u)] = c;
    r->head = (h + 1u) & (SYS_RING_SIZE - 1u);
    return 0;
}

int sys_ring_get(sys_ring_t *r)
{
    uint32_t t = r->tail;
    uint8_t  c;

    if ((t & (SYS_RING_SIZE - 1u)) == (r->head & (SYS_RING_SIZE - 1u))) return -1;
    c = r->buf[t & (SYS_RING_SIZE - 1u)];
    r->buf[t & (SYS_RING_SIZE - 1u)] = 0u;    /* Eingaben koennen Kennwoerter sein */
    r->tail = (t + 1u) & (SYS_RING_SIZE - 1u);
    return (int)c;
}
