/*
 * Fault-Ausgabe: CFSR, HFSR, gestapelter PC und LR über die Konsole, danach Anhalten.
 * Aufgerufen aus Default_Handler (startup.c). Läuft ohne Heap und ohne Interrupts.
 * Läuft der IWDG, löst er nach dem Anhalten einen Reset aus (Reset-Ursache IWDG).
 */

#include "board.h"
#include "core/log.h"
#include "regs.h"

namespace {

constexpr uintptr_t kScbCfsr = 0xE000ED28u;
constexpr uintptr_t kScbHfsr = 0xE000ED2Cu;

/* Stapelrahmen nur lesen, wenn er im SRAM liegt (sonst droht ein Lockup im Handler) */
constexpr uintptr_t kRamStart = 0x20000000u;
constexpr uintptr_t kRamEnd   = 0x20040000u;  /* 256 KB laut RM0402 */
constexpr uintptr_t kFrameBytes = 32u;

void field(const char *name, uint32_t value)
{
    core::log::write(name);
    core::log::write("=0x");
    core::log::write_hex32(value);
}

}  // namespace

extern "C" __attribute__((used, noreturn)) void fault_report(const uint32_t *frame, uint32_t exc_return)
{
    uint32_t ipsr = 0;
    __asm volatile("mrs %0, ipsr" : "=r"(ipsr));

    board::uart_init();
    core::log::init(board::uart_putc);

    core::log::line("");
    core::log::write("FAULT exception=");
    core::log::write_uint(ipsr);
    field(" cfsr", hw::reg(kScbCfsr));
    field(" hfsr", hw::reg(kScbHfsr));

    const uintptr_t address = reinterpret_cast<uintptr_t>(frame);
    if (address >= kRamStart && address <= kRamEnd - kFrameBytes && (address & 3u) == 0u) {
        field(" pc", frame[6]);
        field(" lr", frame[5]);
    } else {
        field(" sp_invalid", static_cast<uint32_t>(address));
    }
    field(" exc_return", exc_return);
    core::log::line("");

    for (;;) {
    }
}
