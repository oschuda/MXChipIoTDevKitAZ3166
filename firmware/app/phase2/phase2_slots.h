/*
 * phase2_slots.h - Adapter zwischen app_logic (Ablauf) und den Sensortreibern / OLED (Ziel).
 * Nur bei EDGE_PHASE2=ON gebaut. Kein printf, kein malloc, keine Ausgabe in diesem Modul
 * (Logging liegt in phase2_main.cpp, damit die Slots ohne Zeichenkettenpuffer der Konsole auskommen).
 */
#ifndef PHASE2_SLOTS_H
#define PHASE2_SLOTS_H

#include <stdint.h>

#include "app_logic.h"
#include "lis2mdl_reg.h"

#ifndef EDGE_NET_ENABLE
#define EDGE_NET_ENABLE 0
#endif
#if EDGE_NET_ENABLE
#include "net_step.h"
#endif
#if EDGE_NET_PORT
#include "lps22.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    app_t        app;             /* Ablaufzustand (app_step) */
    stmdev_ctx_t lis_ctx;         /* LIS2MDL-Treiberkontext */
    app_stuck_t  stuck;           /* Abbruchkriterium 7 */
    uint32_t     plaus_run;       /* Abbruchkriterium 6: Folge unplausibler Rahmen */
#if EDGE_NET_ENABLE
    net_t        net;             /* Verbindungsschicht (2.57), nur bei EDGE_NET_ENABLE=ON */
    uint32_t     disc_seen;       /* Verbindungszaehler der letzten Discovery-Einreihung */
#if EDGE_NET_PORT
    net_t       *view;            /* angezeigte Verbindungsschicht, NULL = net */
    const char  *overlay[3];      /* ersetzen die Zeilen 0 bis 2, solange overlay[0] Text enthaelt (WLAN-Sperre) */
    const char  *tag;             /* Zeile 0, letzte zwei Stellen: eingeschaltete Protokolle (MQ, MB, BI, --), NULL = keines */
    const char  *link;            /* Zeile 1, letzte zwei Stellen: verbundene Protokolle (MQ, MB, BI, --), NULL = keines */
#endif
#endif

#if EDGE_NET_PORT
    uint8_t      page;            /* 0 = Display aus, 1 Sensorwerte, 2 und 3 liefert page_text. Warnungen gehen vor */
    void       (*page_text)(void *ctx, uint32_t page, char lines[4][22]);
    void        *page_ctx;
    lps22_t      lps;             /* Luftdruck. Vor phase2_start mit lps22_init einrichten */
#endif

    /* Messwerte des laufenden Rahmens */
    int          hts_ok;
    int          lsm_ok;
    int          lis_ok;
    int16_t      temp_tenth_c;    /* HTS221: 0,1 C */
    uint16_t     hum_tenth_pct;   /* HTS221: 0,1 %RH */
    int32_t      acc_mg[3];       /* LSM6DSL: mg */
    int32_t      mag_mG[3];       /* LIS2MDL: mG */
    int          gyr_ok;          /* Drehrate gueltig. Ein Ausfall fuehrt nicht zum Sensorabbruch */
    int32_t      gyr_tenth_dps[3];        /* LSM6DSL: 0,1 Grad je Sekunde */
} phase2_t;

/* Konfiguriert HTS221, LSM6DSL und LIS2MDL. Rueckgabe: Setup-Bits (0 = alles gelungen). */
uint32_t phase2_configure_sensors(stmdev_ctx_t *lis);

/* Ablauf initialisieren (Rahmenstart = jetzt) und die fuenf Slots anlegen. */
void phase2_start(phase2_t *p, const app_clock_t *clk);

#if EDGE_NET_PORT
/* Anzeige sofort neu zeichnen, zum Beispiel nach einem Tastendruck. Nicht nach einem Abbruch rufen: Dann kann der Bus aus sein. */
void phase2_draw(phase2_t *p);
#endif

/* Zeitquelle auf dem Ziel (app_clock_port.c). */
void app_clock_port_init(app_clock_t *clk);

#ifdef __cplusplus
}
#endif

#endif /* PHASE2_SLOTS_H */
