/*
 * app_clock_port.c - Zeitquelle fuer die Phase-2-Logik (app_logic) auf dem Ziel.
 * Bindet app_clock_t an edge_millis_c() (SysTick, 1 kHz). Nur bei EDGE_PHASE2=ON gebaut.
 */
#include <stdint.h>

#include "app_logic.h"
#include "edge_clock.h"
#include "phase2_slots.h"

static uint32_t app_clock_port_now(void *clk)
{
    (void)clk;
    return edge_millis_c();
}

void app_clock_port_init(app_clock_t *clk)
{
    clk->now_ms = app_clock_port_now;
    clk->clk = (void *)0;
}
