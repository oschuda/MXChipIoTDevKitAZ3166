/*
 * phase2_main.cpp - Einstieg der Phase-2-Logik (nur EDGE_PHASE2=ON, Ziel phase2.elf).
 *
 * Ablauf: Hauptschleife ohne Warten. Pro Durchlauf: Watchdog fuettern, hoechstens ein
 * faelliger Slot (app_step), bei Rahmenende eine Protokollzeile, bei Abbruch alle 10 s eine
 * Abbruchzeile. Abbruch stoppt die Sensoren, startet aber nicht neu.
 *
 * Nicht geflasht. Nicht hardwaregeprueft. Kein printf, kein malloc (Symbolpruefung im Post-Link).
 */

#include <stdint.h>

#include "board.h"
#include "core/log.h"

extern "C" {
#include "app_logic.h"
#include "i2c1_poll.h"
#include "phase2_slots.h"
#if EDGE_NET_ENABLE
#include "discovery.h"
#endif
#include "sensor_port_i2c1.h"
#include "ssd1306.h"
}

namespace {

/* Setup-Bits: 1..256 je Konfigurationsschritt (phase2_configure_sensors), 512 = Bus-Init */
constexpr uint32_t kSetupBusBit = 512u;

phase2_t g_p;

void log_frame(const phase2_t &p)
{
    core::log::write("F ");
    core::log::write_uint(p.app.frames);
    core::log::write(" HTS rc=");
    core::log::write_uint(p.hts_ok ? 0u : 1u);
    core::log::write(" LSM rc=");
    core::log::write_uint(p.lsm_ok ? 0u : 1u);
    core::log::write(" LIS rc=");
    core::log::write_uint(p.lis_ok ? 0u : 1u);
    core::log::line("");
}

void log_abort(const app_t &a)
{
    char l0[24];
    char l1[24];
    (void)app_fmt_abort_lines(&a, l0, sizeof l0, l1, sizeof l1);
    core::log::write(l0); /* l0 enthaelt bereits das Praefix "ABBRUCH E<code>" */
    core::log::write(" Sensoren: ");
    core::log::write(l1);
    core::log::line(" (Sensoren gestoppt, kein Neustart)");
}

}  // namespace

int main()
{
    board::clock_init();
    board::uart_init();
    core::log::init(board::uart_putc);

    core::log::line("PHASE2 start (EDGE_PHASE2, app_step, 3-s-Rahmen, I2C1 100 kHz)");

    const uint32_t reset_flags = board::reset_flags_read_and_clear();
    core::log::write("reset flags=0x");
    core::log::write_hex32(reset_flags);
    core::log::line("");

#if EDGE_IWDG_ENABLE
    {
        const board::WatchdogStatus st = board::watchdog_start(2000u);
        core::log::write("IWDG start status=");
        core::log::write_uint(static_cast<uint32_t>(st));
        core::log::line("");
    }
#else
    core::log::line("IWDG aus (EDGE_IWDG_ENABLE=0)");
#endif

    /* Bus und Anzeige. Ein Fehler wird als Setup-Bit gemeldet (Abbruch E1), nicht durch Neustart. */
    const int rc_bus = sensor_port_i2c1_init();
    ssd1306_Init();
    sensor_port_i2c1_lis2mdl_ctx(&g_p.lis_ctx);
    const uint32_t setup_bits = phase2_configure_sensors(&g_p.lis_ctx) |
                                ((rc_bus != 0) ? kSetupBusBit : 0u);

    app_clock_t clk;
    app_clock_port_init(&clk);
    phase2_start(&g_p, &clk);
    if (!app_setup_ok(setup_bits)) {
        app_raise_abort(&g_p.app, APP_ABORT_SETUP, 0u);
    }

    core::log::write("SETUP bits=0x");
    core::log::write_hex32(setup_bits);
    core::log::line("");

    uint32_t last_frames = g_p.app.frames;
    bool bus_stopped = false;
    for (;;) {
        board::watchdog_kick();      /* Fuetterung nur in der Hauptschleife, nie in einem Slot */

        (void)app_step(&g_p.app);    /* hoechstens ein Slot, kehrt sofort zurueck */

#if EDGE_NET_ENABLE
        /* Verbindungsschicht: im ABBRUCH pausiert (2.57 A, D). Ohne freigegebenen Funk-Port bleiben die Ports NULL. */
        if (g_p.app.abort_code == APP_ABORT_NONE) {
            net_tick(&g_p.net, clk.now_ms(clk.clk), nullptr, nullptr);
            /* Discovery nach jedem MQTT-Verbindungsaufbau neu einreihen. -1 (FIFO voll): naechster Durchlauf. */
            (void)net_announce_pending(&g_p.net, &g_p.disc_seen, discovery_messages(), DISCOVERY_COUNT);
        }
#endif

        /* Abbruch: Sensorslots sind gestoppt, die Anzeige ist einmal gezeichnet. Danach
         * I2C1 stilllegen, damit keine Busaktivitaet mehr stattfindet. Einmal, ohne Neustart. */
        if (!bus_stopped && app_abort_bus_stop_due(&g_p.app) != 0) {
            i2c1_poll_disable();
            bus_stopped = true;
            core::log::line("I2C1 stillgelegt (Abbruch)");
        }

        if (g_p.app.frames != last_frames) {
            last_frames = g_p.app.frames;
            if (g_p.app.abort_code == APP_ABORT_NONE) {
                log_frame(g_p);
            }
        }

        if (app_abort_log_due(&g_p.app) != 0) {
            log_abort(g_p.app);
        }
    }
    return 0;
}
