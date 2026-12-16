#include "sys_rng.h"

static void fail(sys_rng_t *g) { g->failed = 1u; g->errors++; }

int sys_rng_ok(const sys_rng_t *g) { return g != 0 && !g->failed; }

int sys_rng_u32(sys_rng_t *g, uint32_t *out)
{
    uint32_t polls, st, v;

    if (g->failed) return -1;
    for (;;) {
        for (polls = 0; polls < SYS_RNG_POLLS; polls++) {
            st = g->hw.status(g->hw.ctx);
            if (st & (SYS_RNG_CECS | SYS_RNG_SECS)) break;
            if (st & SYS_RNG_DRDY) goto ready;
        }
        g->errors++;
        if (polls >= SYS_RNG_POLLS || g->recovers >= SYS_RNG_RECOVERS) { fail(g); return -1; }
        g->recovers++;
        g->hw.recover(g->hw.ctx);
        g->have_last = 0u;
    }
ready:
    v = g->hw.data(g->hw.ctx);
    /* Zwei gleiche Worte hintereinander sind laut Referenzhandbuch ein Fehler (kontinuierlicher Test) */
    if (g->have_last && v == g->last) { fail(g); return -1; }
    g->last = v;
    g->have_last = 1u;
    g->words++;
    *out = v;
    return 0;
}

int sys_rng_init(sys_rng_t *g, const sys_rng_hw_t *hw)
{
    uint32_t i, v, first = 0u, same = 1u, zero = 1u;

    g->hw = *hw;
    g->last = 0u; g->words = 0u; g->errors = 0u; g->have_last = 0u; g->failed = 0u; g->recovers = 0u;
    for (i = 0; i < SYS_RNG_SELFTEST; i++) {
        if (sys_rng_u32(g, &v) != 0) return -1;
        if (i == 0u) first = v; else if (v != first) same = 0u;
        if (v != 0u) zero = 0u;
    }
    if (same || zero) { fail(g); return -1; }
    return 0;
}
