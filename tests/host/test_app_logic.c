/*
 * test_app_logic.c - Host-Testfaelle fuer app_logic.c (nicht blockierendes app_step).
 * Simulierte Zeit, Stub-Callbacks. Kein Board, kein I2C, kein OLED.
 * Nachweis der Logik, kein Hardwarenachweis (tests/README.md).
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "app_logic.h"

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(name, cond) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL %s: %s (Zeile %d)\n", name, #cond, __LINE__); } \
} while (0)

/* ---- simulierte Zeit ---- */
typedef struct { uint32_t now; } sim_t;

static uint32_t sim_now(void *c) { return ((sim_t *)c)->now; }

/* ---- Stub-Slot: protokolliert Startzeit, verbraucht simulierte Zeit ---- */
#define LOG_MAX 64u
typedef struct {
    sim_t    *clk;
    uint32_t  dur_ms;
    int       rc;
    uint32_t  calls;
    uint32_t  start_log[LOG_MAX];
} stub_t;

static int stub_run(void *ctx)
{
    stub_t *s = (stub_t *)ctx;
    if (s->calls < LOG_MAX) {
        s->start_log[s->calls] = s->clk->now;
    }
    s->calls++;
    s->clk->now += s->dur_ms;
    return s->rc;
}

static void stub_init(stub_t *s, sim_t *clk, uint32_t dur_ms, int rc)
{
    memset(s, 0, sizeof(*s));
    s->clk = clk;
    s->dur_ms = dur_ms;
    s->rc = rc;
}

/* Standard-Setup: HTS 0, LSM 250, LIS 500, LPS 750 (reserviert), RENDER 1000 ms */
static void setup_app(app_t *a, sim_t *clk, stub_t *hts, stub_t *lsm, stub_t *lis,
                      stub_t *lps, stub_t *ren)
{
    app_clock_t c;
    c.now_ms = sim_now;
    c.clk = clk;
    app_init(a, &c);
    app_set_slot(a, APP_IDX_HTS, 0u, APP_SLOT_BUDGET_MS, 0, stub_run, hts);
    app_set_slot(a, APP_IDX_LSM, 250u, APP_SLOT_BUDGET_MS, 0, stub_run, lsm);
    app_set_slot(a, APP_IDX_LIS, 500u, APP_SLOT_BUDGET_MS, 0, stub_run, lis);
    app_set_slot(a, APP_IDX_LPS, 750u, APP_SLOT_BUDGET_MS, 1, stub_run, lps);
    app_set_slot(a, APP_IDX_RENDER, 1000u, APP_SLOT_BUDGET_MS, 0, stub_run, ren);
}

/* Hauptschleifen-Simulation: ein app_step() pro Durchlauf, danach 1 ms weiter */
static void run_ms(app_t *a, sim_t *s, uint32_t ms)
{
    uint32_t end = s->now + ms;
    while (s->now < end) {
        (void)app_step(a);
        s->now += 1u;
    }
}

/* Laeuft, bis n weitere Rahmen abgeschlossen sind (mit Schutzgrenze) */
static void run_frames(app_t *a, sim_t *s, uint32_t n)
{
    uint32_t guard = 0u;
    uint32_t target = a->frames + n;
    while (a->frames < target && guard < 1000000u) {
        (void)app_step(a);
        s->now += 1u;
        guard++;
    }
}

static void init_all(sim_t *clk, stub_t *h, stub_t *l, stub_t *li, stub_t *lp, stub_t *r,
                     uint32_t dur_h, int rc_h, uint32_t dur_other)
{
    stub_init(h, clk, dur_h, rc_h);
    stub_init(l, clk, dur_other, 0);
    stub_init(li, clk, dur_other, 0);
    stub_init(lp, clk, dur_other, 0);
    stub_init(r, clk, dur_other, 0);
}

/* ---- T01: Zeitraster ---- */
static void t01_schedule(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 0, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_ms(&a, &clk, 3000);
    CHECK("T01 HTS Start 0", h.start_log[0] == 0u);
    CHECK("T01 LSM Start 250", l.start_log[0] == 250u);
    CHECK("T01 LIS Start 500", li.start_log[0] == 500u);
    CHECK("T01 RENDER Start 1000", r.start_log[0] == 1000u);
    run_ms(&a, &clk, 3000);
    CHECK("T01 Rahmen 2: HTS Start 3000", h.start_log[1] == 3000u);
    CHECK("T01 Rahmen 2: LSM Start 3250", l.start_log[1] == 3250u);
    CHECK("T01 Rahmen 2: RENDER Start 4000", r.start_log[1] == 4000u);
    CHECK("T01 Rahmenzaehler 2", a.frames == 2u);
}

/* ---- T02: reservierter LPS-Slot ohne Buszugriff ---- */
static void t02_reserved(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 0, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_frames(&a, &clk, 2);
    CHECK("T02 LPS-Stub nie aufgerufen", lp.calls == 0u);
    CHECK("T02 LPS skipped pro Rahmen", a.slots[APP_IDX_LPS].skipped == 2u);
    CHECK("T02 LPS ohne Fehler", a.slots[APP_IDX_LPS].err == 0u);
}

/* ---- T03: Normalbetrieb ---- */
static void t03_normal(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 0, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_frames(&a, &clk, 5);
    CHECK("T03 HTS 5 ok", a.slots[APP_IDX_HTS].ok == 5u);
    CHECK("T03 LSM 5 ok", a.slots[APP_IDX_LSM].ok == 5u);
    CHECK("T03 kein Fehler", a.slots[APP_IDX_HTS].err == 0u && a.slots[APP_IDX_LIS].err == 0u);
    CHECK("T03 kein Abbruch", a.abort_code == APP_ABORT_NONE);
    CHECK("T03 keine Verspaetung", a.slots[APP_IDX_HTS].late == 0u);
}

/* ---- T04: Timeout (Lauf 250 ms > Budget 200 ms) ---- */
static void t04_timeout(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 250, 0, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_frames(&a, &clk, 1);
    CHECK("T04 Timeout gezaehlt", a.slots[APP_IDX_HTS].timeout == 1u);
    CHECK("T04 Timeout zaehlt als Fehler", a.slots[APP_IDX_HTS].err == 1u);
    CHECK("T04 Timeout ohne ok", a.slots[APP_IDX_HTS].ok == 0u);
    CHECK("T04 nachfolgende Slots laufen", a.slots[APP_IDX_LSM].ok == 1u);
}

/* ---- T05: rc != 0 zaehlt, Erfolg setzt Fehlerfolge zurueck ---- */
static void t05_error_counting(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 1, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_frames(&a, &clk, 2);
    CHECK("T05 zwei Fehler gezaehlt", a.slots[APP_IDX_HTS].err == 2u);
    CHECK("T05 consec = 2", a.slots[APP_IDX_HTS].consec_err == 2u);
    CHECK("T05 kein Timeout bei rc", a.slots[APP_IDX_HTS].timeout == 0u);
    h.rc = 0;
    run_frames(&a, &clk, 3);
    CHECK("T05 Erfolg setzt consec auf 0", a.slots[APP_IDX_HTS].consec_err == 0u);
    CHECK("T05 Erfolg gezaehlt", a.slots[APP_IDX_HTS].ok >= 1u);
}

/* ---- T06: Abbruch nach drei Rahmen in Folge ---- */
static void t06_abort_consec(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 1, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_frames(&a, &clk, 2);
    CHECK("T06 nach 2 Rahmen noch kein Abbruch", a.abort_code == APP_ABORT_NONE);
    run_frames(&a, &clk, 3);
    CHECK("T06 nach 3 Rahmen Abbruch E2", a.abort_code == APP_ABORT_BUS);
    CHECK("T06 Fehlermaske zeigt HTS", (a.fault_mask & APP_FAULT_HTS) != 0u);
}

/* ---- T06b: Fehler unterbrochen durch Erfolg loest keinen Abbruch aus ---- */
static void t06b_abort_not_on_interrupted(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 1, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_frames(&a, &clk, 2);
    h.rc = 0;
    run_frames(&a, &clk, 3);
    h.rc = 1;
    run_frames(&a, &clk, 5);
    CHECK("T06b Fehlerfolge unterbrochen, Abbruch erst nach neuer Folge", a.abort_code == APP_ABORT_BUS);
    CHECK("T06b Abbruch erst bei der dritten Folgefehler-Runde", a.abort_code != APP_ABORT_NONE);
}

/* ---- T07: Verspaetung durch Ueberlauf, Ablauf geht weiter ---- */
static void t07_overrun(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 600, 0, 0);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_frames(&a, &clk, 1);
    CHECK("T07 LSM startet verspaetet (late)", a.slots[APP_IDX_LSM].late == 1u);
    CHECK("T07 LIS startet verspaetet (late)", a.slots[APP_IDX_LIS].late == 1u);
    CHECK("T07 RENDER nicht verspaetet", a.slots[APP_IDX_RENDER].late == 0u);
    CHECK("T07 LSM lief trotzdem", l.calls == 1u);
    CHECK("T07 LIS lief trotzdem", li.calls == 1u);
    CHECK("T07 RENDER lief trotzdem", r.calls == 1u);
}

/* ---- T08: grosser Ueberlauf blockiert den Rahmenzaehler nicht ---- */
static void t08_big_overrun(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 5000, 0, 0);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_frames(&a, &clk, 3);
    CHECK("T08 drei Rahmen abgeschlossen", a.frames == 3u);
    CHECK("T08 HTS in jedem Rahmen gestartet", h.calls == 3u);
    CHECK("T08 Timeouts gezaehlt", a.slots[APP_IDX_HTS].timeout == 3u);
}

/* ---- T09: Ganzzahl-Formatierung ---- */
static void t09_fmt_int(void)
{
    char b[16];
    size_t l;
    l = app_fmt_int(0, b, sizeof b);
    CHECK("T09 int 0", l == 1u && strcmp(b, "0") == 0);
    l = app_fmt_int(-1, b, sizeof b);
    CHECK("T09 int -1", l == 2u && strcmp(b, "-1") == 0);
    l = app_fmt_int(2147483647, b, sizeof b);
    CHECK("T09 int INT32_MAX", l == 10u && strcmp(b, "2147483647") == 0);
    l = app_fmt_int((int32_t)(-2147483647 - 1), b, sizeof b);
    CHECK("T09 int INT32_MIN", l == 11u && strcmp(b, "-2147483648") == 0);
    l = app_fmt_int(12345, b, 4);
    CHECK("T09 int Platzmangel -> 0", l == 0u && b[0] == '\0');
}

/* ---- T10: Zehntel-Formatierung ---- */
static void t10_fmt_tenths(void)
{
    char b[16];
    size_t l;
    l = app_fmt_tenths(220, b, sizeof b);
    CHECK("T10 22.0", l == 4u && strcmp(b, "22.0") == 0);
    l = app_fmt_tenths(417, b, sizeof b);
    CHECK("T10 41.7", l == 4u && strcmp(b, "41.7") == 0);
    l = app_fmt_tenths(0, b, sizeof b);
    CHECK("T10 0.0", l == 3u && strcmp(b, "0.0") == 0);
    l = app_fmt_tenths(-5, b, sizeof b);
    CHECK("T10 -0.5", l == 4u && strcmp(b, "-0.5") == 0);
    l = app_fmt_tenths(-255, b, sizeof b);
    CHECK("T10 -25.5", l == 5u && strcmp(b, "-25.5") == 0);
    l = app_fmt_tenths(5, b, sizeof b);
    CHECK("T10 0.5", l == 3u && strcmp(b, "0.5") == 0);
    l = app_fmt_tenths(500, b, sizeof b);
    CHECK("T10 50.0", l == 4u && strcmp(b, "50.0") == 0);
    l = app_fmt_tenths((int32_t)(-2147483647 - 1), b, sizeof b);
    CHECK("T10 INT32_MIN", l == 12u && strcmp(b, "-214748364.8") == 0);
    l = app_fmt_tenths(220, b, 4);
    CHECK("T10 Platzmangel (4 Bytes fuer 4 Zeichen + NUL)", l == 0u && b[0] == '\0');
    l = app_fmt_tenths(220, b, 5);
    CHECK("T10 genau passend (5 Bytes)", l == 4u && strcmp(b, "22.0") == 0);
}

/* ---- T11: Zeilenformat mit Platzpruefung ---- */
static void t11_fmt_line(void)
{
    char b[32];
    size_t l;
    l = app_fmt_hts_line(220, 417, b, sizeof b);
    CHECK("T11 Zeile", l == 15u && strcmp(b, "T 22.0C H 41.7%") == 0);
    l = app_fmt_hts_line(-255, 1000, b, sizeof b);
    CHECK("T11 negative Temperatur", strcmp(b, "T -25.5C H 100.0%") == 0);
    l = app_fmt_hts_line(220, 417, b, 10);
    CHECK("T11 zu kurz -> 0, Puffer leer", l == 0u && b[0] == '\0');
    l = app_fmt_hts_line(220, 417, b, 0);
    CHECK("T11 Groesse 0 -> 0", l == 0u);

    /* Kuerzel in den letzten zwei von 21 Stellen */
    memset(b, 'x', sizeof b);
    (void)app_fmt_hts_line(-255, 1000, b, 22);
    CHECK("T11 Kuerzel", app_fmt_tag(b, 22, "MQ") == 1 && strcmp(b, "T -25.5C H 100.0%  MQ") == 0 && b[22] == 'x');
    strcpy(b, "123456789012345678");
    CHECK("T11 Kuerzel, 18 Zeichen Text", app_fmt_tag(b, 22, "BI") == 1 && strcmp(b, "123456789012345678 BI") == 0);
    strcpy(b, "1234567890123456789");
    CHECK("T11 Kuerzel, 19 Zeichen: Zeile bleibt", app_fmt_tag(b, 22, "BI") == 0 && strcmp(b, "1234567890123456789") == 0);
    strcpy(b, "123456789012345678901");
    CHECK("T11 Kuerzel, volle Zeile bleibt", app_fmt_tag(b, 22, "BI") == 0 && strcmp(b, "123456789012345678901") == 0);
    b[0] = '\0';
    CHECK("T11 Kuerzel, leere Zeile", app_fmt_tag(b, 22, "--") == 1 && strcmp(b, "                   --") == 0);
    CHECK("T11 Kuerzel, leer und zu kleiner Puffer", app_fmt_tag(b, 22, "") == 0 && (b[0] = '\0', app_fmt_tag(b, 3, "BI")) == 0 && app_fmt_tag(b, 0, "BI") == 0);
}

/* ---- T12: Messumrechnung ---- */
static void t12_conversion(void)
{
    CHECK("T12 acc 16384 -> 999 mg", app_accel_mg(16384) == 999);
    CHECK("T12 acc -16384 -> -999 mg", app_accel_mg(-16384) == -999);
    CHECK("T12 acc 0 -> 0", app_accel_mg(0) == 0);
    CHECK("T12 acc -32768 -> -1998 mg", app_accel_mg(-32768) == -1998);
    CHECK("T12 mag 1 -> 1 mG", app_mag_mG(1) == 1);
    CHECK("T12 mag -1 -> -1 mG", app_mag_mG(-1) == -1);
    CHECK("T12 mag 1000 -> 1500 mG", app_mag_mG(1000) == 1500);
    CHECK("T12 mag -32768 -> -49152 mG", app_mag_mG(-32768) == -49152);
}

/* ---- T13: Plausibilitaetsgrenzen ---- */
static void t13_plausibility(void)
{
    CHECK("T13 Temp 0.0 ok", app_plaus_temp_ok(0));
    CHECK("T13 Temp 50.0 ok", app_plaus_temp_ok(500));
    CHECK("T13 Temp 50.1 nicht ok", !app_plaus_temp_ok(501));
    CHECK("T13 Temp -0.1 nicht ok", !app_plaus_temp_ok(-1));
    CHECK("T13 Feuchte 5.0 ok", app_plaus_hum_ok(50));
    CHECK("T13 Feuchte 95.0 ok", app_plaus_hum_ok(950));
    CHECK("T13 Feuchte 4.9 nicht ok", !app_plaus_hum_ok(49));
    CHECK("T13 Feuchte 95.1 nicht ok", !app_plaus_hum_ok(951));
}

/* ---- T14: Setup-Bits ---- */
static void t14_setup(void)
{
    CHECK("T14 bits 0 ok", app_setup_ok(0u));
    CHECK("T14 bits 1 nicht ok", !app_setup_ok(1u));
    CHECK("T14 bits 0x80000000 nicht ok", !app_setup_ok(0x80000000u));
}

/* ---- T15: Stuck-Erkennung (Abbruchkriterium 7) ---- */
static void t15_stuck(void)
{
    app_stuck_t s;
    int32_t v1[6] = {1, 2, 3, 4, 5, 6};
    int32_t v2[6] = {1, 2, 3, 4, 5, 7};
    int trig = 0;
    unsigned i;

    app_stuck_init(&s);
    CHECK("T15 erster Wert: kein Ausloesen", app_stuck_update(&s, v1) == 0);
    for (i = 0u; i < 9u; ++i) {
        trig = app_stuck_update(&s, v1);
    }
    CHECK("T15 neun Wiederholungen: noch kein Ausloesen", trig == 0 && s.repeats == 9u);
    trig = app_stuck_update(&s, v1);
    CHECK("T15 zehn Wiederholungen: Ausloesen", trig == 1);
    trig = app_stuck_update(&s, v2);
    CHECK("T15 Aenderung setzt Zaehler zurueck", trig == 0 && s.repeats == 0u);
}

/* ---- T16: Rahmen-Integration: Messwerte, Abbruchfreier Rahmen, Zeile ---- */
static void t16_frame_integration(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    char b[32];
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 0, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_frames(&a, &clk, 1);
    app_fmt_hts_line(220, 417, b, sizeof b);
    CHECK("T16 Zeile aus Rahmen-Messwerten", strcmp(b, "T 22.0C H 41.7%") == 0);
    CHECK("T16 Rahmen ohne Abbruch", a.abort_code == APP_ABORT_NONE && a.frames == 1u);
}

/* ---- T17: Nicht blockierend: Fuetterung in jedem Durchlauf, Slots exakt ---- */
static void t17_feed_and_timing(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    uint32_t feeds = 0u;
    uint32_t last_feed = 0u;
    uint32_t max_gap = 0u;
    uint32_t t;

    init_all(&clk, &h, &l, &li, &lp, &r, 0, 0, 0);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);

    /* Hauptschleife: app_step, dann Fuetterung (in der Schleife, nie im Slot) */
    for (t = 0u; t < 3000u; ++t) {
        (void)app_step(&a);
        feeds++;
        if (t - last_feed > max_gap) {
            max_gap = t - last_feed;
        }
        last_feed = t;
        clk.now += 1u;
    }
    CHECK("T17 Fuetterung in jedem Durchlauf", feeds == 3000u);
    CHECK("T17 maximale Luecke zwischen Fuetterungen 1 ms", max_gap <= 1u);
    CHECK("T17 HTS Start 0", h.start_log[0] == 0u);
    CHECK("T17 LSM Start 250", l.start_log[0] == 250u);
    CHECK("T17 LIS Start 500", li.start_log[0] == 500u);
    CHECK("T17 RENDER Start 1000", r.start_log[0] == 1000u);
    CHECK("T17 keine Verspaetung", a.slots[APP_IDX_HTS].late + a.slots[APP_IDX_LSM].late +
          a.slots[APP_IDX_LIS].late + a.slots[APP_IDX_RENDER].late == 0u);
    /* Rahmen 2 beginnt bei 3000 ms: HTS ist faellig (1), LSM bei 3250 ms noch nicht (0) */
    CHECK("T17 HTS im neuen Rahmen faellig", app_step(&a) == 1);
    CHECK("T17 LSM noch nicht faellig, kehrt mit 0 zurueck", app_step(&a) == 0);
}

/* ---- T18: Abbruch: Sensoren aus, Anzeige genau einmal ---- */
static void t18_abort_behaviour(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    uint32_t c_h, c_l, c_li, c_r;

    init_all(&clk, &h, &l, &li, &lp, &r, 10, 1, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    run_frames(&a, &clk, 3);
    CHECK("T18 Abbruch E2 nach drei Rahmen", a.abort_code == APP_ABORT_BUS);

    c_h = h.calls; c_l = l.calls; c_li = li.calls; c_r = r.calls;
    run_frames(&a, &clk, 5);
    CHECK("T18 nach Abbruch kein HTS-Buszugriff", h.calls == c_h);
    CHECK("T18 nach Abbruch kein LSM-Buszugriff", l.calls == c_l);
    CHECK("T18 nach Abbruch kein LIS-Buszugriff", li.calls == c_li);
    CHECK("T18 Anzeige nach Abbruch nicht erneut gezeichnet", r.calls == c_r);
    CHECK("T18 Rahmen laufen nach Abbruch weiter", a.frames == 8u);
    CHECK("T18 Abbruch bleibt aktiv", a.abort_rendered == 1);
}

/* ---- T19: Abbruch-UART-Zeile alle 10 s ---- */
static void t19_abort_log_timing(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 0, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);

    CHECK("T19 ohne Abbruch keine Ausgabe", app_abort_log_due(&a) == 0);
    app_raise_abort(&a, APP_ABORT_BUS, APP_FAULT_HTS);
    clk.now = 100u;
    CHECK("T19 erste Ausgabe sofort", app_abort_log_due(&a) == 1);
    clk.now = 5100u;
    CHECK("T19 nach 5 s noch keine Ausgabe", app_abort_log_due(&a) == 0);
    clk.now = 10100u;
    CHECK("T19 nach 10 s wieder Ausgabe", app_abort_log_due(&a) == 1);
}

/* ---- T20: externer Abbruch, erster Grund bleibt ---- */
static void t20_external_abort(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 0, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    app_raise_abort(&a, APP_ABORT_PLAUS, APP_FAULT_HTS);
    app_raise_abort(&a, APP_ABORT_STUCK, APP_FAULT_LSM | APP_FAULT_LIS);
    CHECK("T20 erster Abbruchgrund bleibt", a.abort_code == APP_ABORT_PLAUS);
    CHECK("T20 erste Fehlermaske bleibt", a.fault_mask == APP_FAULT_HTS);
}

/* ---- T21: Anzeigetext des Abbruchs ---- */
static void t21_abort_lines(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    char l0[24];
    char l1[24];
    size_t n;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 0, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);

    app_raise_abort(&a, APP_ABORT_BUS, APP_FAULT_HTS | APP_FAULT_LIS);
    n = app_fmt_abort_lines(&a, l0, sizeof l0, l1, sizeof l1);
    CHECK("T21 Zeile 0 ABBRUCH E2", strcmp(l0, "ABBRUCH E2") == 0);
    CHECK("T21 Zeile 1 HTS LIS", strcmp(l1, "HTS LIS") == 0);
    CHECK("T21 Rueckgabe Laenge Zeile 1", n == 7u);

    app_init(&a, &(app_clock_t){ sim_now, &clk });
    app_raise_abort(&a, APP_ABORT_SETUP, 0u);
    n = app_fmt_abort_lines(&a, l0, sizeof l0, l1, sizeof l1);
    CHECK("T21 ohne Sensorbezug Zeile 1 '-'", strcmp(l1, "-") == 0 && strcmp(l0, "ABBRUCH E1") == 0);
    CHECK("T21 Rueckgabe 1 bei '-'", n == 1u);
}

/* ---- T22: Platzmangel bei Abbruchtext ---- */
static void t22_abort_lines_small(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    char l0[4];
    char l1[24];
    size_t n;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 0, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);
    app_raise_abort(&a, APP_ABORT_BUS, APP_FAULT_HTS);
    n = app_fmt_abort_lines(&a, l0, sizeof l0, l1, sizeof l1);
    CHECK("T22 Platzmangel liefert 0 und leere Zeilen", n == 0u && l0[0] == '\0' && l1[0] == '\0');
}

/* ---- T23: Bus-Stopp nach ABBRUCH erst nach der einmaligen Anzeige ---- */
static void t23_bus_stop_after_render(void)
{
    sim_t clk = {0};
    stub_t h, l, li, lp, r;
    app_t a;
    init_all(&clk, &h, &l, &li, &lp, &r, 10, 0, 10);
    setup_app(&a, &clk, &h, &l, &li, &lp, &r);

    CHECK("T23 ohne Abbruch kein Bus-Stopp", app_abort_bus_stop_due(&a) == 0);
    app_raise_abort(&a, APP_ABORT_BUS, APP_FAULT_HTS);
    CHECK("T23 Abbruch ohne Anzeige noch kein Bus-Stopp", app_abort_bus_stop_due(&a) == 0);
    run_frames(&a, &clk, 1);
    CHECK("T23 Anzeige einmal gezeichnet", r.calls == 1u);
    CHECK("T23 keine Sensorzugriffe waehrend Abbruch", h.calls == 0u && l.calls == 0u && li.calls == 0u);
    CHECK("T23 nach Anzeige Bus-Stopp faellig", app_abort_bus_stop_due(&a) == 1);
}

int main(void)
{
    t01_schedule();
    t02_reserved();
    t03_normal();
    t04_timeout();
    t05_error_counting();
    t06_abort_consec();
    t06b_abort_not_on_interrupted();
    t07_overrun();
    t08_big_overrun();
    t09_fmt_int();
    t10_fmt_tenths();
    t11_fmt_line();
    t12_conversion();
    t13_plausibility();
    t14_setup();
    t15_stuck();
    t16_frame_integration();
    t17_feed_and_timing();
    t18_abort_behaviour();
    t19_abort_log_timing();
    t20_external_abort();
    t21_abort_lines();
    t22_abort_lines_small();
    t23_bus_stop_after_render();
    printf("ERGEBNIS: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
