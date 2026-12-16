/*
 * sys_netapp.h - Zusammenschaltung fuer phase2.elf: Konsole -> Konfiguration -> Netz, C99, ohne Hardwarezugriff.
 *
 * Alle Anschluesse kommen als Funktionen herein (Flash, Bus, Blob-Bereich, Zufall, Konsolenausgabe, LED, OLED), damit der
 * ganze Ablauf auf dem Host gegen simulierte Teile laeuft. Die Hardwareverdrahtung steht in phase2_main.cpp.
 *
 * Ablauf: Start -> Konfiguration laden -> nur wenn Konfiguration gueltig UND Blob geprueft UND Zufallsquelle ok: Netz starten.
 * Sonst bleibt der Chip aus (fail-closed). "speichern" beendet das Netz VOR dem Schreiben (Flash-Loeschen haelt den
 * Prozessor an) und startet es danach mit der neuen Konfiguration. Faellt die Zufallsquelle aus, wird das Netz beendet.
 */
#ifndef SYS_NETAPP_H
#define SYS_NETAPP_H

#include "config_console.h"
#include "edge_net.h"
#include "sys_blob.h"
#include "sys_lock_view.h"
#include "sys_rng.h"

typedef struct {
    void              *ctx;
    const cfg_flash_t *flash;
    sys_rng_t         *rng;
    const bcm_bus_t   *bus;
    void     (*puts)(void *ctx, const char *s);                                     /* Konsole */
    int      (*blob)(void *ctx, const uint8_t **fw, uint32_t *fw_len, const uint8_t **nv, uint32_t *nv_len);  /* sys_blob_err_t */
    void     (*led)(void *ctx, int on);                                             /* Benutzer-LED, NULL erlaubt */
    void     (*oled)(void *ctx, const char lines[3][SYS_LV_LINE]);                  /* NULL erlaubt */
    void     (*extra_status)(void *ctx, void (*puts)(void *, const char *), void *pctx);   /* Flashzeiten usw., NULL erlaubt */
} sys_netapp_ports_t;

typedef enum {
    NA_OFF_NOCONFIG = 0,                      /* Konfiguration fehlt oder ungueltig */
    NA_OFF_NOBLOB,                            /* Chipfirmware nicht im Bereich oder falsche Pruefsumme */
    NA_OFF_NORNG,                             /* Zufallsquelle gesperrt */
    NA_OFF_DRIVER,                            /* Treiber lehnt den Start ab */
    NA_ON,
    NA_SAVING                                 /* zwischen "vor dem Schreiben" und "gespeichert" */
} sys_na_state_t;

typedef struct {
    sys_netapp_ports_t p;
    edge_net_t         net;
    cfg_console_t      con;
    sys_lock_view_t    lv;
    sys_na_state_t     st;
    sys_blob_err_t     blob_err;
    uint32_t           starts;
    uint8_t            oled_dirty;
    char               oled_last[3][SYS_LV_LINE];
} sys_netapp_t;

void sys_netapp_init(sys_netapp_t *a, const sys_netapp_ports_t *p);   /* a genullt oder frisch, laedt und startet */
void sys_netapp_char(sys_netapp_t *a, char c);                        /* ein Zeichen der Konsole */
void sys_netapp_step(sys_netapp_t *a, uint32_t now_ms);               /* in jedem Durchlauf */
/* Messwerte fuer Home Assistant ({"t":21.5,"h":45.0}), in Zehnteln. 0 = gemerkt, -1 = Netz ist aus. */
int  sys_netapp_measure(sys_netapp_t *a, int32_t temp_tenth_c, uint32_t hum_tenth_pct);
const char *sys_netapp_state_name(sys_na_state_t s);

/* Von aussen: lwIP verlangt Zufall und eine nicht zurueckkehrende Assert-Funktion (Anschluss in sys_netapp.c) */
void sys_netapp_bind_rng(sys_rng_t *g);

#endif
