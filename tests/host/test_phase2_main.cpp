/*
 * test_phase2_main.cpp - die unveraenderte Hauptschleife aus app/phase2/phase2_main.cpp (EDGE_NET_PORT) auf dem Host.
 *
 * phase2_main.cpp wird mit -Dmain=phase2_entry uebersetzt, alles darunter ist hier nachgestellt. Geprueft wird die
 * Verdrahtung: Konsole, Netzschritt, Messwerte und das Verhalten bei "ABBRUCH E...". Kein Board.
 */
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <sys/wait.h>
#include <unistd.h>

#include "board.h"

extern "C" {
#include "app_logic.h"
#include "i2c1_poll.h"
#include "phase2_slots.h"
#include "sys_mem.h"
#include "discovery.h"
#include "sensor_port_i2c1.h"
#include "oled.h"
#include "sys_hw.h"
#include "sys_netapp.h"
#include "sgp30.h"
#include "sys_supply.h"
}

int phase2_entry();

static int g_fail, g_pass;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("FAIL %s (Zeile %d)\n", #c, __LINE__); } } while (0)

static std::jmp_buf g_end;
static phase2_t    *g_p;
static sys_ring_t  *g_ring;
static uint32_t     g_loop, g_ms, g_kicks;
static uint32_t     g_chars, g_steps, g_measures, g_init;
static int32_t      g_temp;
static uint32_t     g_samples, g_mark_samples;
static sys_sample_t g_sample;
static uint32_t     g_mark_steps, g_mark_chars, g_mark_measures;
static uint32_t     g_halts, g_first_halt, g_bus_off, g_bus_off_at;
static int          g_quiet = 1;            /* 0 = Netz laeuft noch */
static char         g_text[64];
static uint32_t     g_reset;
static int          g_gas;                 /* Konfiguration schaltet den Gassensor zu */
static uint32_t     g_gas_writes, g_gas_reads;
static int          g_cold;                /* 1 = Kaltstart statt Neustart */
static uint32_t     g_puts, g_put, g_ticks, g_keep[2] = { 6u, 350u }, g_setup;
static uint32_t     g_keys, g_key[2], g_draws;
static sys_supply_t *g_sup;

static void type(const char *s) { while (*s) (void)sys_ring_put(g_ring, static_cast<uint8_t>(*s++)); }

/* Das Drehbuch laeuft in app_abort_log_due(): genau einmal am Ende jedes Schleifendurchlaufs. */
static void scenario()
{
    ++g_loop;
    g_ms += 10u;
    if (g_loop == 2u) { type("status\r"); CHECK(g_gas_writes == 0u && g_gas_reads == 0u); }   /* ohne Option kein Buszugriff */
    if (g_loop == 2u) CHECK(g_p->tag != nullptr && strcmp(g_p->tag, "--") == 0);
    if (g_loop == 6u) CHECK(strcmp(g_p->tag, "BI") == 0 && strcmp(g_p->link, "MB") == 0);                       /* Kuerzel folgt in jedem Durchlauf */
    if (g_loop == 3u) g_gas = 1;                                                 /* Option an: Suche, Sensor antwortet nicht */
    if (g_loop == 5u) { g_p->hts_ok = 1; g_p->temp_tenth_c = 215; g_p->hum_tenth_pct = 450u; g_p->lsm_ok = 1; g_p->acc_mg[2] = 1000; g_p->mag_mG[1] = -7; g_p->app.frames++; }
    if (g_loop == 6u) CHECK(g_samples == 1u && g_sample.hts_ok == 1 && g_sample.lsm_ok == 1 && g_sample.lis_ok == 0 && g_sample.temp_tenth_c == 215 && g_sample.acc_mg[2] == 1000 && g_sample.mag_mG[1] == -7 && !g_sample.gas.has_sgp30);
    if (g_loop == 8u) { g_p->hts_ok = 0; g_p->app.frames++; }                   /* Rahmen ohne gueltige Messung */
    if (g_loop == 10u) {
        CHECK(g_steps == 10u && g_chars == 7u && g_measures == 1u && g_temp == 215);
        CHECK(g_halts == 0u && g_bus_off == 0u);
        CHECK(g_samples == 2u && g_sample.hts_ok == 0 && g_sample.lsm_ok == 1); /* Modbus sieht auch den Rahmen ohne Klima */
        CHECK(g_gas_writes == 1u && g_gas_reads == 0u);                         /* genau eine Suche, dann Wartezeit */
        g_quiet = 0;                                                            /* das Netz ist an */
        g_p->app.abort_code = APP_ABORT_PLAUS;                                  /* ab hier ABBRUCH E6 */
        g_p->hts_ok = 1;
        g_mark_steps = g_steps; g_mark_chars = g_chars; g_mark_measures = g_measures; g_mark_samples = g_samples;
    }
    /* Kennung "eingeschaltet": nur nach dem Einschalten, nach 10 s einmal geloescht */
    if (g_loop < 13u) CHECK(g_puts == (g_cold ? 1u : 0u) && g_ticks == 0u);
    if (g_loop == 9u) CHECK(g_keep[1] == 1u);
    if (g_loop == 13u) { CHECK(g_keep[1] == 100u); g_ms = RS_POWER_MS - 1u; }
    if (g_loop == 14u) { CHECK(g_puts == (g_cold ? 1u : 0u) && g_ticks == 1u); g_ms = RS_POWER_MS; }
    if (g_loop == 20u) CHECK(g_puts == (g_cold ? 2u : 0u) && g_put == 0u && g_ticks == 7u && g_keep[0] == 7u && g_keep[1] >= RS_POWER_MS - 1u);
    /* Tasten: A zeigt Seite 2 und zaehlt, das Bild kommt sofort. Nach dem Abbruch zaehlen sie weiter, das Abbruchbild bleibt stehen */
    if (g_loop == 1u) { CHECK(g_p->page_text != nullptr && g_p->page_ctx != nullptr && g_p->page == 1u); g_keys = 1u; }
    if (g_loop == 3u) CHECK(g_key[0] == 0u && g_draws == 0u);
    if (g_loop == 9u) { CHECK(g_key[0] == 1u && g_key[1] == 0u && g_draws == 1u && g_p->page == 2u); g_keys = 0u; }
    if (g_loop == 14u) g_keys = 3u;
    if (g_loop == 20u) CHECK(g_key[0] == 2u && g_key[1] == 1u && g_draws == 1u);
    if (g_loop == 12u) type("entsperren\r");
    if (g_loop == 15u) g_p->app.frames++;
    if (g_loop == 16u) {
        CHECK(g_first_halt == 11u && g_halts == 6u);                            /* im ersten Durchlauf nach dem Abbruch, dann weiter */
        CHECK(g_bus_off == 0u);                                                 /* Abbruch noch nicht abgeschlossen: Netz laeuft */
        g_quiet = 1;
    }
    if (g_loop == 20u) {
        CHECK(g_bus_off == 1u && g_bus_off_at == 17u);                          /* erst danach, genau einmal */
        CHECK(g_steps == g_mark_steps + 10u);                                   /* der Netzschritt treibt das Abschalten */
        CHECK(g_chars == g_mark_chars + 11u);                                   /* die Konsole weiter */
        CHECK(g_measures == g_mark_measures && g_samples == g_mark_samples);                                   /* keine Messwerte mehr */
        CHECK(g_gas_writes == 1u && g_gas_reads == 0u);                         /* auch am Gassensor keine Busaktivitaet */
        std::longjmp(g_end, 1);
    }
}

namespace board {
void     clock_init() { g_setup++; CHECK(g_puts == (g_cold ? 1u : 0u) && g_keep[0] == 7u && g_keep[1] == 1u); }        /* die Kennung steht vor allem anderen */
void     uart_init() {}
bool     uart_putc(char) { return true; }
uint32_t millis() { return g_ms; }
uint32_t reset_flags_read_and_clear() { CHECK(g_setup == 0u); return g_cold ? 1u << 27 | 1u << 26 : 1u << 28 | 1u << 26; }
WatchdogStatus watchdog_start(uint32_t ms) { CHECK(ms == SYS_WDG_TIMEOUT_MS); return WatchdogStatus::Ok; }
void     watchdog_kick() { g_kicks++; }
}  // namespace board

extern "C" {
int      sensor_port_i2c1_init(void) { return 0; }
void     sensor_port_i2c1_lis2mdl_ctx(stmdev_ctx_t *) {}
void     oled_init(void) {}
uint32_t phase2_configure_sensors(stmdev_ctx_t *) { return 0u; }
void     app_clock_port_init(app_clock_t *c) { c->clk = nullptr; c->now_ms = [](void *) -> uint32_t { return g_ms; }; }
void     phase2_start(phase2_t *p, const app_clock_t *) { g_p = p; }
int      app_setup_ok(uint32_t bits) { return bits == 0u; }
void     app_raise_abort(app_t *a, uint32_t code, uint32_t) { a->abort_code = code; }
int      app_step(app_t *) { return 0; }
int      app_abort_bus_stop_due(const app_t *a) { return a->abort_code != APP_ABORT_NONE; }
int      app_abort_log_due(app_t *) { scenario(); return 0; }
size_t   app_fmt_abort_lines(const app_t *, char *l0, size_t, char *l1, size_t) { l0[0] = l1[0] = '\0'; return 0; }
void     i2c1_poll_disable(void) { g_bus_off++; g_bus_off_at = g_loop + 1u; }
void sys_netapp_halt(sys_netapp_t *) { if (g_halts++ == 0u) g_first_halt = g_loop + 1u; }
int  sys_netapp_quiet(const sys_netapp_t *) { return g_quiet; }

void sys_hw_cycles_init(void) {}
void sys_led_init(void) {}
void sys_keys_init(void) {}
uint32_t sys_keys_read(void) { return g_keys; }
void sys_netapp_key(sys_netapp_t *, uint32_t key) { g_key[key]++; }
void sys_netapp_page(void *, uint32_t, char (*)[22]) {}
void phase2_draw(phase2_t *) { g_draws++; }
int  i2c1_poll_read_reg(uint8_t, uint8_t, uint8_t *, size_t) { return I2C1_POLL_ERR_NACK; }
static uint32_t g_mem_init;
static char     g_st[1024];
extern "C" void sys_mem_init(void) { g_mem_init++; }
extern "C" void sys_mem_read(sys_mem_t *m) { m->flash_used = 1u; m->flash_size = 2u; m->ram_fixed = 3u; m->ram_size = 4u; m->stack_max = 5u; m->stack_size = 6u; }
static void st_puts(void *, const char *s) { strncat(g_st, s, sizeof g_st - strlen(g_st) - 1u); }
void sys_led_set(int) {}
void sys_led_net(int, int) {}
uint32_t sys_reset_marker_take(void) { return g_cold ? 0u : RS_MARK | RS_MODBUS; }
void sys_reset_marker_put(uint32_t marker) { g_puts++; g_put = marker; }
void sys_reset_keep(uint32_t i, uint32_t v) { g_keep[i] = v; }
uint32_t sys_reset_kept(uint32_t i) { return g_keep[i]; }
void sys_supply_init(sys_supply_t *s) { g_sup = s; }
void sys_supply_tick(void) { g_ticks++; }
void sys_reset_now(uint32_t marker) { g_reset = marker; }
void sys_led_rgb(int, const uint8_t *) {}
void sys_netapp_sample(sys_netapp_t *, const sys_sample_t *s) { g_samples++; g_sample = *s; }
void sys_uart_rx_init(sys_ring_t *r) { g_ring = r; }
const sys_flash_hw_t *sys_flash_stm32(void) { static const sys_flash_hw_t h = {}; return &h; }
int  sys_rng_stm32_init(void) { return 0; }
const sys_rng_hw_t *sys_rng_stm32(void) { static const sys_rng_hw_t h = {}; return &h; }
int  sys_rng_init(sys_rng_t *, const sys_rng_hw_t *) { return 0; }
const sys_sdio_hw_t *sys_sdio_stm32(sys_sdio_t *, uint32_t (*)(void)) { static const sys_sdio_hw_t h = {}; return &h; }
void sys_blob_set_kick(void (*)(void)) {}
uint32_t sys_qspi_map(void) { return SYS_QSPI_MAP; }
sys_blob_err_t sys_blob_select(const uint8_t *a, uint32_t n, const uint8_t *f, uint32_t fn, const uint8_t *(*ext)(void), const uint8_t **, uint32_t *, const uint8_t **, uint32_t *)
{
    CHECK(reinterpret_cast<uintptr_t>(a) == SYS_BLOB_BASE && n == SYS_BLOB_SIZE && reinterpret_cast<uintptr_t>(f) == SYS_BLOB_FACT_BASE && fn == SYS_BLOB_FACT_SIZE);
    CHECK(ext != nullptr && reinterpret_cast<uintptr_t>(ext()) == 0x90000000u);
    return SYS_BLOB_EMPTY;
}
void sys_netapp_init(sys_netapp_t *, const sys_netapp_ports_t *p)
{
    g_init++;
    {
        const uint8_t *x = nullptr; uint32_t l = 0;
        CHECK(p->blob(p->ctx, &x, &l, &x, &l) == SYS_BLOB_EMPTY);
    }
    CHECK(p->start != nullptr && strcmp(p->start, g_cold ? "Einschalten" : "Neustart ueber Modbus") == 0);
    CHECK(g_put == (g_cold ? RS_MARK | RS_POWER : 0u) && g_sup != nullptr);
    CHECK(g_reset == 0u && p->reset != nullptr);
    p->reset(p->ctx, 77u);
    CHECK(g_reset == 77u);
    CHECK(g_mem_init == 1u);                                                    /* vor allem anderen, genau einmal */
    p->extra_status(p->ctx, st_puts, nullptr);
    CHECK(strstr(g_st, g_cold ? "Speicher: Programm 1 von 2 fest 3 von 4 Stapel max 5 von 6\r\nStartwerte: Flags 12 Kennung 0 Start 7 davor ms 350\r\nFlash: "
                              : "Speicher: Programm 1 von 2 fest 3 von 4 Stapel max 5 von 6\r\nStartwerte: Flags 20 Kennung 3 Start 7 davor ms 350\r\nFlash: ") == g_st && strstr(g_st, "\r\nKonsole: ") != nullptr);
    CHECK(strstr(g_st, "\r\nLuftdruck: kein Wert Fehler 0\r\nTasten: A 0 B 0 Pins PA4 1 PA10 1\r\n") != nullptr);
    g_sup->cal = 1500u; g_sup->prev = 1500u; g_sup->all = 1650u; g_sup->t_low = 9u; g_sup->sum = 6400u; g_sup->n = 2u; g_sup->dips = 4u;
    g_st[0] = '\0';
    p->bus_status(p->ctx, st_puts, nullptr);
    CHECK(strstr(g_st, "\r\nVersorgung mV: zuletzt 3300 Mittel 3200 tiefster 3000 bei s 9 Einbrueche 4\r\n") != nullptr);
    *g_sup = sys_supply_t{};
}
void sys_netapp_char(sys_netapp_t *, char c) { if (g_chars < sizeof g_text - 1u) g_text[g_chars] = c; g_chars++; }
void sys_netapp_step(sys_netapp_t *, uint32_t) { g_steps++; }
int  sys_netapp_measure(sys_netapp_t *, int32_t t, uint32_t) { g_measures++; g_temp = t; return 0; }
int  sys_netapp_measure_gases(sys_netapp_t *, int32_t t, uint32_t, const sys_gas_t *) { g_measures++; g_temp = t; return 0; }
const char *sys_netapp_mode_tag(const sys_netapp_t *) { return g_steps < 4u ? "--" : "BI"; }
const char *sys_netapp_link_tag(const sys_netapp_t *) { return g_steps < 4u ? "--" : "MB"; }
unsigned sys_netapp_options(const sys_netapp_t *) { return g_gas; }
int  i2c1_poll_write(uint8_t, const uint8_t *, size_t, const uint8_t *, size_t) { g_gas_writes++; return I2C1_POLL_ERR_NACK; }
int  i2c1_poll_read(uint8_t, uint8_t *, size_t) { g_gas_reads++; return I2C1_POLL_ERR_NACK; }
}

int main()
{
    int   st = 0;
    pid_t child = fork();                                                       /* die Hauptschleife laeuft je Prozess nur einmal */

    if (child == 0) g_cold = 1;
    else if (child < 0 || waitpid(child, &st, 0) != child || st != 0) { g_fail++; printf("FAIL Kaltstart\n"); }
    if (setjmp(g_end) == 0) {
        (void)phase2_entry();
        CHECK(!"Hauptschleife beendet");
    }
    CHECK(g_init == 1u && g_loop == 20u);
    CHECK(g_kicks >= 20u + g_chars);                                            /* je Durchlauf und je Zeichen getreten */
    CHECK(strncmp(g_text, "status\rentsperren\r", 18u) == 0);
    printf("test_phase2_main (%s): %d Pruefungen, %d Fehler\n", g_cold ? "Kaltstart" : "Neustart", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
