/*
 * HomeSphere.EdgeNode, Einstiegspunkt (Phase 1, AP 2 und AP 4).
 *
 * Zweck des Grundgerüsts: Start, Reset-Ursache, optionaler Watchdog, Konsole und periodische Lebenszeichen.
 * Ohne Sensor-, WLAN- oder Audiofunktion. Start und Konsolenausgabe sind
 * auf dem Board geprüft (E-056, E-057).
 */

#include <stdint.h>

#include "board.h"
#include "core/log.h"

namespace {

/* Reset-Ursache als lesbare Namen ausgeben (eine Zeile, nur die gesetzten Ursachen) */
void log_reset_cause(uint32_t flags)
{
    core::log::write("reset flags=0x");
    core::log::write_hex32(flags);
    core::log::write(" (");
    if (flags == 0u) {
        core::log::write("keine");
    }
    if ((flags & (1u << 31)) != 0u) core::log::write("LP ");
    if ((flags & (1u << 30)) != 0u) core::log::write("WWDG ");
    if ((flags & (1u << 29)) != 0u) core::log::write("IWDG ");
    if ((flags & (1u << 28)) != 0u) core::log::write("SOFT ");
    if ((flags & (1u << 27)) != 0u) core::log::write("POR ");
    if ((flags & (1u << 26)) != 0u) core::log::write("PIN ");
    if ((flags & (1u << 25)) != 0u) core::log::write("BOR ");
    core::log::line(")");
}

}  // namespace

int main()
{
    board::clock_init();
    board::uart_init();
    core::log::init(board::uart_putc);

    core::log::line("HomeSphere.EdgeNode: Grundgeruest gestartet");

    /* Reset-Ursache lesen und löschen, damit der nächste Start eine eigene Aussage hat */
    const uint32_t reset_flags = board::reset_flags_read_and_clear();
    log_reset_cause(reset_flags);

#if EDGE_IWDG_ENABLE
    constexpr uint32_t kWatchdogTimeoutMs = 2000u;
    switch (board::watchdog_start(kWatchdogTimeoutMs)) {
    case board::WatchdogStatus::Ok:
        core::log::line("IWDG gestartet, Timeout 2000 ms");
        break;
    case board::WatchdogStatus::InvalidTimeout:
        core::log::line("IWDG nicht gestartet: ungueltiger Timeout");
        break;
    case board::WatchdogStatus::PrescalerUpdateTimeout:
        core::log::line("IWDG laeuft, Konfiguration unbestaetigt: PVU gesetzt");
        break;
    case board::WatchdogStatus::ReloadUpdateTimeout:
        core::log::line("IWDG laeuft, Konfiguration unbestaetigt: RVU gesetzt");
        break;
    case board::WatchdogStatus::BothUpdateTimeout:
        core::log::line("IWDG laeuft, Konfiguration unbestaetigt: PVU und RVU gesetzt");
        break;
    }
#else
    core::log::line("IWDG aus (EDGE_IWDG_ENABLE=0)");
#endif

    /* Nur Testbuild (EDGE_IWDG_TEST_HANG_MS > 0): Ab dieser Zeit wird nicht mehr gefüttert,
     * damit der Watchdog-Reset ausgelöst wird. Ein Start nach einem IWDG-Reset füttert normal weiter,
     * damit keine Reset-Schleife entsteht. */
#if EDGE_IWDG_ENABLE && (EDGE_IWDG_TEST_HANG_MS > 0)
    const bool hang_this_boot = (reset_flags & (1u << 29)) == 0u;
    bool hang_logged = false;
#endif

    uint32_t last_report = 0u;
    for (;;) {
        const uint32_t now = board::millis();
#if EDGE_IWDG_ENABLE
#if EDGE_IWDG_TEST_HANG_MS > 0
        if (hang_this_boot && now >= EDGE_IWDG_TEST_HANG_MS) {
            if (!hang_logged) {
                core::log::line("IWDG-Test: Fuetterung ab jetzt angehalten");
                hang_logged = true;
            }
        } else {
            board::watchdog_kick();
        }
#else
        board::watchdog_kick();
#endif
#endif
        if (now - last_report >= 1000u) {
            last_report = now;
            core::log::write("alive ms=");
            core::log::write_uint(now);
            core::log::write(" dropped=");
            core::log::write_uint(core::log::dropped_chars());
            /* Reset-Ursache in jeder Zeile: nach einem Kaltstart ist die Startzeile schon gesendet,
             * bevor /dev/ttyACM0 am Host wieder existiert. */
            core::log::write(" reset=0x");
            core::log::write_hex32(reset_flags);
            core::log::line("");
        }
    }
    return 0;
}
