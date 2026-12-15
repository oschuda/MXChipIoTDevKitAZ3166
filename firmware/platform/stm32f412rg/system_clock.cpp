/*
 * Takt und SysTick für STM32F412RG (Phase 1, AP 2).
 *
 * Systemtakt bleibt auf HSI (16 MHz). Die PLL-Konfiguration (Zephyr-Referenz: HSE 26 MHz,
 * PLL 96 MHz) wird erst nach Board-Test eingeführt. Begründung: Ein Taktfehler wäre ohne
 * Hardwaretest nicht zu diagnostizieren. [PLAUSIBEL]
 */

#include "board.h"
#include "edge_clock.h"
#include "regs.h"

namespace {

volatile uint32_t g_millis = 0;

}  // namespace

extern "C" void SysTick_Handler(void)
{
    ++g_millis;
}

namespace board {

void clock_init()
{
    /* 1-ms-Takt: Reload = Takt / 1000 - 1 */
    hw::reg(hw::kSystRvr) = (hw::kHsiHz / 1000u) - 1u;
    hw::reg(hw::kSystCvr) = 0u;

    /* CLKSOURCE = Prozessortakt (Bit 2), TICKINT = Interrupt (Bit 1), ENABLE (Bit 0) */
    hw::reg(hw::kSystCsr) = (1u << 2) | (1u << 1) | (1u << 0);
}

uint32_t millis()
{
    /* 32-Bit-Lesen ist auf Cortex-M4 atomar bei ausgerichtetem Zugriff */
    return g_millis;
}

}  // namespace board

/* C-Zugriff für Phase-2-Code (C ohne C++-Namensraum). */
extern "C" uint32_t edge_millis_c(void)
{
    return board::millis();
}
