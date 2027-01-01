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
#include "edge_config.h"
#include "i2c1_poll.h"
#include "phase2_slots.h"
#include "sys_mem.h"
#include "sys_supply.h"
#if EDGE_NET_ENABLE
#include "discovery.h"
#endif
#include "sensor_port_i2c1.h"
#include "sgp30.h"
#include "mgas.h"
#include "lps22.h"
#include "panel.h"
#include "oled.h"
#if EDGE_NET_PORT
#include "sys_hw.h"
#include "sys_netapp.h"
#endif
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

#if EDGE_NET_PORT
/* Netzbetrieb ueber den eigenen WLAN-Treiber. Alles auf dem Board ungemessen. */
sys_netapp_t g_app;
sys_sdio_t   g_sdio;
sys_flash_t  g_flash;
sys_rng_t    g_rng;
sys_ring_t   g_rx;
sys_supply_t g_supply;
uint32_t     g_reset_flags, g_marker;         /* Rohwerte zum Startgrund */
bool         g_power_mark = false;            /* Kennung "eingeschaltet" liegt noch im Backup-Register */
uint32_t     g_t_supply;
uint32_t     g_starts, g_before, g_t_keep;    /* Starts seit dem Einschalten, Laufzeit des vorigen in ms */
bcm_bus_t    g_bus;
char         g_lock_lines[3][SYS_LV_LINE];
panel_t      g_panel;

void port_puts(void *, const char *s)
{
    while (*s != '\0') {
        (void)board::uart_putc(*s++);
    }
}
int port_blob(void *, const uint8_t **fw, uint32_t *fw_len, const uint8_t **nv, uint32_t *nv_len)
{
#if EDGE_BLOB_EXT_TEST                        /* nur Pruefstand: so tun, als waere der Chip-Bereich leer */
    static const uint8_t blank[16] = { 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255 };
    const uint8_t *area = blank;
    const uint32_t size = sizeof blank;
#else
    const uint8_t *area = reinterpret_cast<const uint8_t *>(SYS_BLOB_BASE);
    const uint32_t size = SYS_BLOB_SIZE;
#endif
    return static_cast<int>(sys_blob_select(area, size, reinterpret_cast<const uint8_t *>(SYS_BLOB_FACT_BASE), SYS_BLOB_FACT_SIZE,
                                            [] { return reinterpret_cast<const uint8_t *>(sys_qspi_map()); }, fw, fw_len, nv, nv_len));
}
void port_reset(void *, uint32_t marker) { sys_reset_now(marker); }
void port_led(void *, int on) { sys_led_set(on); }
void port_net_led(void *, int wifi, int mqtt) { sys_led_net(wifi, mqtt); }
void port_rgb(void *, int on, const uint8_t color[3]) { sys_led_rgb(on, color); }
void port_oled(void *, const char lines[3][SYS_LV_LINE])
{
    for (uint32_t i = 0u; i < 3u; ++i) {
        for (uint32_t k = 0u; k < SYS_LV_LINE; ++k) {
            g_lock_lines[i][k] = lines[i][k];
        }
    }
}
void port_u32(void (*puts)(void *, const char *), void *ctx, const char *name, uint32_t v)
{
    char b[11];
    int i = 10;

    b[i] = '\0';
    do {
        b[--i] = static_cast<char>('0' + v % 10u);
        v /= 10u;
    } while (v != 0u);
    puts(ctx, name);
    puts(ctx, &b[i]);
}
void port_status_gas(void (*puts)(void *, const char *), void *ctx);

void port_bus_status(void *, void (*puts)(void *, const char *), void *ctx)
{
    port_u32(puts, ctx, "SDIO: Fehler gesamt ", g_sdio.errors);
    port_u32(puts, ctx, " Suche ", g_sdio.enum_fail);
    port_u32(puts, ctx, g_sdio.err_wr != 0u ? " zuletzt schreiben Funktion " : " zuletzt lesen Funktion ", g_sdio.err_fn);
    port_u32(puts, ctx, " Adresse ", g_sdio.err_addr);
    port_u32(puts, ctx, " Laenge ", g_sdio.err_len);
    port_u32(puts, ctx, " Code ", g_sdio.err_code);
    port_u32(puts, ctx, " Abbrueche ", g_sdio.abort_n);
    port_u32(puts, ctx, " Ergebnis ", g_sdio.abort_code);
    puts(ctx, "\r\nSDIO-Folge:");
    /* aeltester zuerst: ms seit Start, r/w, Funktion, Adresse, Laenge, Code */
    for (uint32_t i = g_sdio.hist_n > SYS_SDIO_HIST ? g_sdio.hist_n - SYS_SDIO_HIST : 0u; i != g_sdio.hist_n; i++) {
        const auto &h = g_sdio.hist[i % SYS_SDIO_HIST];
        port_u32(puts, ctx, " ", h.t);
        port_u32(puts, ctx, h.wr != 0u ? "w" : "r", h.fn);
        port_u32(puts, ctx, "/", h.addr);
        port_u32(puts, ctx, "/", h.len);
        port_u32(puts, ctx, "=", h.code);
    }
    port_u32(puts, ctx, "\r\nSDIO-Schreiben: belegt ", g_sdio.wr_busy);
    port_u32(puts, ctx, " max us ", g_sdio.wr_max);
    port_u32(puts, ctx, " gescheitert ", g_sdio.wr_fail);
    port_u32(puts, ctx, " belegt vor Befehl ", g_sdio.low_n);
    port_u32(puts, ctx, g_sdio.prev_wr != 0u ? " vor dem Fehler w" : " vor dem Fehler r", g_sdio.prev_fn);
    port_u32(puts, ctx, "/", g_sdio.prev_len);
    port_u32(puts, ctx, "\r\nVersorgung mV: zuletzt ", supply_recent(&g_supply));
    port_u32(puts, ctx, " Mittel ", g_supply.n != 0u ? g_supply.sum / g_supply.n : 0u);
    port_u32(puts, ctx, " tiefster ", supply_mv(&g_supply, g_supply.all));
    port_u32(puts, ctx, " bei s ", g_supply.t_low);
    port_u32(puts, ctx, " Einbrueche ", g_supply.dips);
    puts(ctx, "\r\n");
}

void port_status(void *, void (*puts)(void *, const char *), void *ctx)
{
    sys_mem_t m;

    sys_mem_read(&m);
    port_u32(puts, ctx, "Speicher: Programm ", m.flash_used);
    port_u32(puts, ctx, " von ", m.flash_size);
    port_u32(puts, ctx, " fest ", m.ram_fixed);
    port_u32(puts, ctx, " von ", m.ram_size);
    port_u32(puts, ctx, " Stapel max ", m.stack_max);
    port_u32(puts, ctx, " von ", m.stack_size);
    port_u32(puts, ctx, "\r\nStartwerte: Flags ", g_reset_flags >> 24);
    port_u32(puts, ctx, " Kennung ", (g_marker & ~0xFFu) == RS_MARK ? g_marker & 0xFFu : g_marker);
    port_u32(puts, ctx, " Start ", g_starts);
    port_u32(puts, ctx, " davor ms ", g_before);
    puts(ctx, "\r\n");
    port_u32(puts, ctx, "Flash: Loeschen zuletzt us ", g_flash.last_erase_us);
    port_u32(puts, ctx, " laengstes us ", g_flash.max_erase_us);
    port_u32(puts, ctx, " groesste Tritt-Luecke us ", g_flash.max_gap_us);
    puts(ctx, g_flash.budget_ok ? " Budget ok\r\n" : " Budget VERLETZT\r\n");
    port_u32(puts, ctx, "Konsole: verlorene Zeichen ", g_rx.overrun);
    port_u32(puts, ctx, "  SDIO: Fehler ", g_sdio.errors);
    puts(ctx, "\r\n");
    puts(ctx, "Luftdruck: ");
    puts(ctx, g_p.lps.ok ? "ok" : "kein Wert");
    port_u32(puts, ctx, " Fehler ", g_p.lps.errors);
    port_u32(puts, ctx, "\r\nTasten: A ", g_app.shared.values.keys[0]);
    port_u32(puts, ctx, " B ", g_app.shared.values.keys[1]);
    {
        const uint32_t k = sys_keys_read();       /* 0 = gedrueckt */

        port_u32(puts, ctx, " Pins PA4 ", ~k & 1u);
        port_u32(puts, ctx, " PA10 ", ~k >> 1 & 1u);
    }
    puts(ctx, "\r\n");
    port_status_gas(puts, ctx);
}

/* Gassensor SGP30: nur mit zugeschalteter Option (Konfiguration), Bus I2C1 wie die anderen Sensoren. */
sgp30_t g_gas;
bool    g_gas_on = false;
mgas_t  g_mg;
bool    g_mg_on = false;

int gas_write(void *, uint8_t addr, const uint8_t *b, size_t n)
{
    return i2c1_poll_write(addr, b, n, nullptr, 0u) == I2C1_POLL_OK ? 0 : -1;
}
int lps_write(void *, uint8_t reg, uint8_t v)
{
    return i2c1_poll_write(LPS22_ADDR, &reg, 1u, &v, 1u) == I2C1_POLL_OK ? 0 : -1;
}
int lps_read(void *, uint8_t reg, uint8_t *b, uint32_t n)
{
    return i2c1_poll_read_reg(LPS22_ADDR, reg, b, n) == I2C1_POLL_OK ? 0 : -1;
}
int gas_read(void *, uint8_t addr, uint8_t *b, size_t n)
{
    return i2c1_poll_read(addr, b, n) == I2C1_POLL_OK ? 0 : -1;
}

void port_status_gas(void (*puts)(void *, const char *), void *ctx)
{
    puts(ctx, "Gassensor: ");
    puts(ctx, g_gas_on ? sgp30_state_name(&g_gas) : "aus");
    if (g_gas_on && sgp30_ready(&g_gas)) {
        port_u32(puts, ctx, " eCO2 ppm ", g_gas.eco2);
        port_u32(puts, ctx, " TVOC ppb ", g_gas.tvoc);
    }
    if (g_gas_on) {
        port_u32(puts, ctx, " Fehler ", g_gas.errors);
    }
    puts(ctx, "\r\n");
    puts(ctx, "Multigas: ");
    puts(ctx, g_mg_on ? mgas_state_name(&g_mg) : "aus");
    if (g_mg_on && mgas_ready(&g_mg)) {
        port_u32(puts, ctx, " NO2 ", g_mg.raw[0]);
        port_u32(puts, ctx, " Ethanol ", g_mg.raw[1]);
        port_u32(puts, ctx, " VOC ", g_mg.raw[2]);
        port_u32(puts, ctx, " CO ", g_mg.raw[3]);
    }
    if (g_mg_on) {
        port_u32(puts, ctx, " Fehler ", g_mg.errors);
    }
    puts(ctx, "\r\n");
}

void net_port_start()
{
    sys_hw_cycles_init();
    sys_led_init();
    sys_keys_init();
    sys_ring_init(&g_rx);
    sys_uart_rx_init(&g_rx);
    sys_flash_init(&g_flash, sys_flash_stm32());
    const sys_rng_hw_t *rng_hw = sys_rng_stm32();
    if (sys_rng_stm32_init() != 0) {
        core::log::line("RNG: 48-MHz-Takt fehlt");
    }
    (void)sys_rng_init(&g_rng, rng_hw);   /* gescheitert: gesperrt, das Netz bleibt aus */
    sys_sdio_init(&g_sdio, sys_sdio_stm32(&g_sdio, board::millis));
    sys_sdio_bus(&g_sdio, &g_bus);
    sys_blob_set_kick(board::watchdog_kick);

    sys_netapp_ports_t ports = {};
    ports.flash = sys_flash_cfg(&g_flash);
    ports.rng = &g_rng;
    ports.bus = &g_bus;
    ports.puts = port_puts;
    ports.blob = port_blob;
    ports.led = port_led;
    ports.net_led = port_net_led;
    ports.rgb = port_rgb;
    ports.oled = port_oled;
    ports.bus_status = port_bus_status;
    ports.extra_status = port_status;
    ports.reset = port_reset;
    ports.start = restart_cause(g_reset_flags, g_marker);
    sys_supply_init(&g_supply);
    core::log::write("Start: ");
    core::log::line(ports.start);
    g_p.view = &g_app.net.net;
    for (uint32_t i = 0u; i < 3u; ++i) {
        g_p.overlay[i] = g_lock_lines[i];
    }
    lps22_io_t lio = {lps_write, lps_read, nullptr};
    lps22_init(&g_p.lps, &lio);
    panel_init(&g_panel, sys_keys_read(), board::millis());
    g_p.page_text = sys_netapp_page;
    g_p.page_ctx = &g_app;
    sgp30_io_t io = {gas_write, gas_read, nullptr};
    sgp30_init(&g_gas, &io);
    mgas_io_t mio = {gas_write, gas_read, nullptr};
    mgas_init(&g_mg, &mio);
    sys_netapp_init(&g_app, &ports);
}
#endif

}  // namespace

#if EDGE_NET_PORT
/* lwIP: darf nicht zurueckkehren. Ohne Tritte setzt der Watchdog zurueck. */
extern "C" void edge_net_assert(const char *msg)
{
    core::log::write("ASSERT lwIP: ");
    core::log::line(msg);
    for (;;) {
    }
}
#endif

int main()
{
#if EDGE_NET_PORT
    sys_mem_init();                           /* zuerst, damit der Hoechststand des Stapels ab dem Start gilt */
    /* Sofort danach: Der Programmieradapter kann kurz nach dem Einschalten noch einen Reset ausloesen. Bis dahin muss die
     * Kennung stehen, denn das Kennzeichen des Prozessors ist dann schon geloescht. */
    const uint32_t reset_flags = board::reset_flags_read_and_clear();
    g_reset_flags = reset_flags;
    g_marker = sys_reset_marker_take();
    if (restart_power_on(g_reset_flags, g_marker)) {
        sys_reset_marker_put(RS_MARK | RS_POWER);
        g_power_mark = true;
    }
    g_starts = sys_reset_kept(0u) + 1u;
    g_before = sys_reset_kept(1u);
    sys_reset_keep(0u, g_starts);
    sys_reset_keep(1u, 1u);                   /* bis zur Hauptschleife */
#endif
    board::clock_init();
    board::uart_init();
    core::log::init(board::uart_putc);

    core::log::line("PHASE2 start (EDGE_PHASE2, app_step, 3-s-Rahmen, I2C1 100 kHz)");

#if !EDGE_NET_PORT
    const uint32_t reset_flags = board::reset_flags_read_and_clear();
#endif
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
    oled_init();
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

#if EDGE_NET_PORT
    net_port_start();
#endif

    uint32_t last_frames = g_p.app.frames;
    bool bus_stopped = false;
    for (;;) {
        board::watchdog_kick();      /* Fuetterung nur in der Hauptschleife, nie in einem Slot */

        (void)app_step(&g_p.app);    /* hoechstens ein Slot, kehrt sofort zurueck */

#if EDGE_NET_PORT
        /* Gassensor: nur wenn die Konfiguration ihn zuschaltet und kein Abbruch vorliegt. Ohne Option kein Buszugriff. */
        {
            const bool run = g_p.app.abort_code == APP_ABORT_NONE;
            const unsigned opt = sys_netapp_options(&g_app);
            const bool want = run && (opt & CFG_OPT_GAS) != 0u;
            const bool want_mg = run && (opt & CFG_OPT_MGAS) != 0u;

            if (want != g_gas_on) {
                g_gas_on = want;
                sgp30_enable(&g_gas, want ? 1 : 0, board::millis());
            }
            if (g_gas_on) {
                (void)sgp30_step(&g_gas, board::millis());
            }
            if (want_mg != g_mg_on) {
                g_mg_on = want_mg;
                mgas_enable(&g_mg, want_mg ? 1 : 0, board::millis());
            }
            if (g_mg_on) {
                (void)mgas_step(&g_mg, board::millis());
            }
        }
#endif

#if EDGE_NET_PORT
        /* Konsole immer. Im ABBRUCH wird das Netz geordnet beendet und der WLAN-Chip ausgeschaltet, sonst liefe er
         * unueberwacht weiter. Discovery reiht edge_net selbst ein. */
        if (g_p.app.abort_code != APP_ABORT_NONE) {
            sys_netapp_halt(&g_app);
        }
        for (int c = sys_ring_get(&g_rx); c >= 0; c = sys_ring_get(&g_rx)) {
            board::watchdog_kick();
            sys_netapp_char(&g_app, static_cast<char>(c));
        }
        sys_netapp_step(&g_app, board::millis());
        if (board::millis() - g_t_keep >= 100u) {
            g_t_keep = board::millis();
            sys_reset_keep(1u, g_t_keep);
        }
        if (g_power_mark && board::millis() >= RS_POWER_MS) {
            g_power_mark = false;
            sys_reset_marker_put(0u);
        }
        if (board::millis() - g_t_supply >= 1000u) {
            g_t_supply += 1000u;
            sys_supply_tick();
        }
        g_p.tag = sys_netapp_mode_tag(&g_app);
        g_p.link = sys_netapp_link_tag(&g_app);
        {
            g_panel.v6 = (sys_netapp_options(&g_app) & CFG_OPT_IPV6) != 0u ? 1u : 0u;
            const uint32_t ev = panel_step(&g_panel, sys_keys_read(), board::millis());

            if ((ev & PANEL_A) != 0u) {
                sys_netapp_key(&g_app, 0u);
            }
            if ((ev & PANEL_B) != 0u) {
                sys_netapp_key(&g_app, 1u);
            }
            g_p.page = static_cast<uint8_t>(panel_page(&g_panel));
            if ((ev & PANEL_REDRAW) != 0u && g_p.app.abort_code == APP_ABORT_NONE) {
                phase2_draw(&g_p);
            }
        }
#elif EDGE_NET_ENABLE
        /* Verbindungsschicht: im ABBRUCH pausiert (2.57 A, D). Ohne freigegebenen Funk-Port bleiben die Ports NULL. */
        if (g_p.app.abort_code == APP_ABORT_NONE) {
            net_tick(&g_p.net, clk.now_ms(clk.clk), nullptr, nullptr);
            /* Keine Discovery: Ohne Funk-Port und ohne Konfiguration gibt es weder Broker noch Knotenkennung. */
        }
#endif

        /* Abbruch: Sensorslots sind gestoppt, die Anzeige ist einmal gezeichnet. Danach
         * I2C1 stilllegen, damit keine Busaktivitaet mehr stattfindet. Einmal, ohne Neustart. */
        /* Der Abbruch ist erst abgeschlossen, wenn auch Netz und Funk aus sind (spaetestens SYS_HALT_MAX_MS). */
        bool radio_quiet = true;
#if EDGE_NET_PORT
        radio_quiet = sys_netapp_quiet(&g_app) != 0;
#endif
        if (!bus_stopped && radio_quiet && app_abort_bus_stop_due(&g_p.app) != 0) {
            i2c1_poll_disable();
            bus_stopped = true;
            core::log::line("I2C1 stillgelegt (Abbruch)");
        }

        if (g_p.app.frames != last_frames) {
            last_frames = g_p.app.frames;
            if (g_p.app.abort_code == APP_ABORT_NONE) {
                log_frame(g_p);
#if EDGE_NET_PORT
                if (g_p.hts_ok && g_gas_on) {
                    sgp30_set_climate(&g_gas, g_p.temp_tenth_c, g_p.hum_tenth_pct);
                }
                sys_sample_t s = {};
                s.hts_ok = g_p.hts_ok;
                s.lsm_ok = g_p.lsm_ok;
                s.lis_ok = g_p.lis_ok;
                s.temp_tenth_c = g_p.temp_tenth_c;
                s.hum_tenth_pct = g_p.hum_tenth_pct;
                for (uint32_t i = 0u; i < 3u; ++i) {
                    s.acc_mg[i] = g_p.acc_mg[i];
                    s.mag_mG[i] = g_p.mag_mG[i];
                    s.gyr_tenth_dps[i] = g_p.gyr_tenth_dps[i];
                }
                s.gyr_ok = g_p.gyr_ok;
                s.press_ok = g_p.lps.ok;
                s.press_tenth_hpa = g_p.lps.tenth_hpa;
                if (g_gas_on && sgp30_ready(&g_gas)) {
                    s.gas.has_sgp30 = 1u;
                    s.gas.eco2_ppm = g_gas.eco2;
                    s.gas.tvoc_ppb = g_gas.tvoc;
                }
                if (g_mg_on && mgas_ready(&g_mg)) {
                    s.gas.has_mgas = 1u;
                    s.gas.no2 = g_mg.raw[0];
                    s.gas.eth = g_mg.raw[1];
                    s.gas.voc = g_mg.raw[2];
                    s.gas.co = g_mg.raw[3];
                }
                sys_netapp_sample(&g_app, &s);          /* Modbus: jeder Rahmen, auch bei ausgefallenem HTS221 */
                if (g_p.hts_ok) {
                    (void)sys_netapp_measure_gases(&g_app, g_p.temp_tenth_c, g_p.hum_tenth_pct, &s.gas);
                }
#endif
            }
        }

        if (app_abort_log_due(&g_p.app) != 0) {
            log_abort(g_p.app);
        }
    }
    return 0;
}
