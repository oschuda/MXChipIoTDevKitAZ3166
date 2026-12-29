/*
 * app_logic.h - Phase-2 Anwendungslogik, reines C, ohne HAL, ohne printf, ohne malloc.
 *
 * Nicht blockierendes Ablaufmodell (2.33 B): app_step() wird aus der Hauptschleife
 * aufgerufen, kehrt sofort zurueck und bearbeitet hoechstens einen faelligen Slot.
 * Die Watchdog-Fuetterung liegt in der Hauptschleife, nie in einem Slot.
 */
#ifndef APP_LOGIC_H
#define APP_LOGIC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define APP_FRAME_MS          3000u  /* Rahmenlaenge */
#define APP_SLOT_BUDGET_MS     200u  /* Zeitbudget je Lesevorgang (Startwert) */
#define APP_ABORT_CONSEC         3u  /* Abbruch: rc-Fehler in drei Rahmen in Folge */
#define APP_STUCK_REPEATS       10u  /* Abbruch: 10 Wiederholungen gleicher Werte */
#define APP_ABORT_LOG_MS     10000u  /* UART-Abbruchzeile alle 10 s */
#define APP_SLOT_COUNT           5u

/* Slot-Reihenfolge (Zeitraster 2.18/2.22). Offsets aufsteigend. */
#define APP_IDX_HTS     0u   /*   0 ms */
#define APP_IDX_LSM     1u   /* 250 ms */
#define APP_IDX_LIS     2u   /* 500 ms */
#define APP_IDX_LPS     3u   /* 750 ms, reserviert, kein Buszugriff */
#define APP_IDX_RENDER  4u   /* 1000 ms */

/* Abbruchcodes (2.19 E, Zuordnung in 2.33 3 A) */
#define APP_ABORT_NONE   0u
#define APP_ABORT_SETUP  1u  /* E1: Setup-Bits ungleich 0 */
#define APP_ABORT_BUS    2u  /* E2: rc-Fehler in drei Rahmen in Folge */
#define APP_ABORT_PLAUS  6u  /* E6: Werte ausserhalb des Plausibilitaetsbands */
#define APP_ABORT_STUCK  7u  /* E7: Achsen unveraendert ueber 10 Wiederholungen */

/* Fehlermaske: Bit je Sensorslot */
#define APP_FAULT_HTS   (1u << APP_IDX_HTS)
#define APP_FAULT_LSM   (1u << APP_IDX_LSM)
#define APP_FAULT_LIS   (1u << APP_IDX_LIS)

typedef int (*app_run_fn)(void *ctx);   /* 0 = OK, sonst Fehler */

typedef struct {
    uint32_t    offset_ms;   /* Startzeit im Rahmen */
    uint32_t    budget_ms;   /* Zeitbudget (nachtraeglich geprueft) */
    int         reserved;    /* 1 = nie ausfuehren, kein Buszugriff */
    app_run_fn  run;
    void       *ctx;
    uint32_t    ok;
    uint32_t    err;
    uint32_t    timeout;
    uint32_t    skipped;
    uint32_t    late;        /* Start nach dem geplanten Zeitpunkt */
    uint32_t    consec_err;
} app_slot_t;

/* Zeitquelle. Auf dem Ziel: edge_millis_c() (SysTick). Im Host-Test: simuliert. */
typedef struct {
    uint32_t (*now_ms)(void *clk);
    void     *clk;
} app_clock_t;

typedef struct {
    app_slot_t  slots[APP_SLOT_COUNT];
    app_clock_t clock;
    uint32_t    frame_start_ms;   /* Beginn des aktuellen Rahmens */
    unsigned    next_idx;         /* naechster Slot im Rahmen */
    uint32_t    frames;           /* abgeschlossene Rahmen */
    uint32_t    abort_code;       /* 0 = kein Abbruch, sonst APP_ABORT_* */
    uint32_t    fault_mask;       /* Sensorbits, die den Abbruch ausgeloest haben */
    int         abort_rendered;   /* 1 = Abbruchanzeige bereits gezeichnet */
    int         log_armed;
    uint32_t    last_log_ms;
} app_t;

/* Stuck-Erkennung (Abbruchkriterium 7): sechs Werte (3 ACC + 3 MAG) */
typedef struct {
    int32_t  last[6];
    uint32_t repeats;
    int      primed;
} app_stuck_t;

void app_init(app_t *a, const app_clock_t *clk);
void app_set_slot(app_t *a, unsigned idx, uint32_t offset_ms, uint32_t budget_ms,
                  int reserved, app_run_fn run, void *ctx);

/* Bearbeitet hoechstens einen faelligen Slot. Rueckgabe 1, wenn ein Slot bearbeitet
 * oder uebersprungen wurde, sonst 0. Kehrt ohne Warten zurueck. */
int app_step(app_t *a);

/* Externer Abbruch (E1, E6, E7). Wirkt nur, wenn noch kein Abbruch aktiv ist. */
void app_raise_abort(app_t *a, uint32_t code, uint32_t fault_mask);

/* 1, wenn die Abbruch-UART-Zeile jetzt faellig ist (erste Ausgabe sofort, danach alle 10 s). */
int app_abort_log_due(app_t *a);

/* 1, wenn der Abbruch aktiv ist UND die Abbruchanzeige gezeichnet wurde. Ab dann
 * darf der Bus stillgelegt werden (Aufruf i2c1_poll_disable() in der Hauptschleife, einmal). */
int app_abort_bus_stop_due(const app_t *a);

/* Zwei Anzeigezeilen fuer den Abbruch: "ABBRUCH E<code>" und "HTS LSM LIS" bzw. "-". */
size_t app_fmt_abort_lines(const app_t *a, char *l0, size_t n0, char *l1, size_t n1);

/* Messumrechnung (ganzzahlig) */
int32_t app_accel_mg(int16_t raw);   /* (raw * 61) / 1000, bei +-2 g */
int32_t app_mag_mG(int16_t raw);     /* (raw * 3) / 2 */

/* Plausibilitaet (Abbruchkriterium 6) */
int app_plaus_temp_ok(int32_t tenths_c);   /* 0.0 .. 50.0 C */
int app_plaus_hum_ok(int32_t tenths_rh);   /* 5.0 .. 95.0 %RH */

/* Setup-Pruefung (Abbruchkriterium 1) */
int app_setup_ok(uint32_t bits);

/* Stuck-Erkennung (Abbruchkriterium 7). Rueckgabe 1, wenn ausgeloest. */
void app_stuck_init(app_stuck_t *s);
int  app_stuck_update(app_stuck_t *s, const int32_t v[6]);

/* Formatierung ohne printf. Rueckgabe Laenge ohne NUL, 0 bei Platzmangel (buf[0] = 0). */
size_t app_fmt_int(int32_t v, char *buf, size_t n);
size_t app_fmt_tenths(int32_t v, char *buf, size_t n);
size_t app_fmt_hts_line(int32_t tenths_c, int32_t tenths_rh, char *buf, size_t n);
/* Setzt tag rechtsbuendig in die Zeile (n - 1 Zeichen breit). Nur wenn davor ein Leerzeichen bleibt, sonst bleibt die Zeile
 * unveraendert: Text wird nie ueberschrieben. Rueckgabe 1 = gesetzt. */
int    app_fmt_tag(char *line, size_t n, const char *tag);

#ifdef __cplusplus
}
#endif

#endif /* APP_LOGIC_H */
