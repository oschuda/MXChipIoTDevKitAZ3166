/*
 * sys_netapp.h - Zusammenschaltung fuer phase2.elf: Konsole -> Konfiguration -> Netz, C99, ohne Hardwarezugriff.
 *
 * Alle Anschluesse kommen als Funktionen herein (Flash, Bus, Blob-Bereich, Zufall, Konsolenausgabe, LED, OLED), damit der
 * ganze Ablauf auf dem Host gegen simulierte Teile laeuft. Die Hardwareverdrahtung steht in phase2_main.cpp.
 *
 * Ablauf: Start -> Konfiguration laden -> nur wenn Konfiguration gueltig UND Blob geprueft UND Zufallsquelle ok: Netz starten.
 * Sonst bleibt der Chip aus (fail-closed). "speichern" beendet das Netz VOR dem Schreiben (Flash-Loeschen haelt den
 * Prozessor an) und startet es danach mit der neuen Konfiguration. Faellt die Zufallsquelle aus, wird das Netz beendet.
 *
 * Sensorabbruch (sys_netapp_halt): "offline" an den Broker, MQTT schliessen, vom WLAN abmelden, dann Strom aus (PA9). In
 * kleinen Schritten in sys_netapp_step, spaetestens nach SYS_HALT_MAX_MS. Bis zum Neustart startet das Netz nicht wieder,
 * die Konsole bleibt bedienbar. Alle LEDs gehen dabei aus: Der Prozessor laeuft weiter, sie blieben sonst stehen.
 *
 * Neustart auf Anforderung (Konsole, MQTT, Modbus): SYS_RESTART_MS Zeit fuer die Antwort, dann derselbe Abschaltpfad, dann
 * ports.reset. Kommt spaetestens nach SYS_RESTART_MS + SYS_HALT_MAX_MS, auch wenn Netz oder Chip nicht mehr antworten.
 *
 * Der LED-Zustand und die Messwerte fuer Modbus liegen hier, nicht im Netzteil: Sie ueberleben WLAN-Abbruch und Speichern.
 */
#ifndef SYS_NETAPP_H
#define SYS_NETAPP_H

#include "config_console.h"
#include "edge_net.h"
#include "sys_blob.h"
#include "sys_lock_view.h"
#include "sys_rng.h"

#define SYS_HALT_MAX_MS    3000u              /* danach Strom aus, gleich wie weit */
#define SYS_HALT_SEND_MS    500u              /* nach dem Senden von "offline" auf den Draht warten */
#define SYS_RESTART_MS      500u              /* Antwort an MQTT, Modbus und Konsole noch hinauslassen */
#define SYS_MODE_MS        5000u              /* so lange zeigt die RGB-LED nach dem Start des Netzes das Protokoll */
#define SYS_MODE_SWAP_MS    500u              /* beide Protokolle: so schnell wechseln Blau und Orange */
#define SYS_LAMP_PERIOD_MS 2000u              /* Statusanzeige "wartet": ein Blitz je Periode. Die Sperre blitzt zwei- oder dreimal */
#define SYS_LAMP_FLASH_MS   100u
#define SYS_HALT_LEAVE_MS  1000u              /* hoechstens so lange auf die Abmeldung warten */

typedef struct {
    void              *ctx;
    const cfg_flash_t *flash;
    sys_rng_t         *rng;
    const bcm_bus_t   *bus;
    void     (*puts)(void *ctx, const char *s);                                     /* Konsole */
    int      (*blob)(void *ctx, const uint8_t **fw, uint32_t *fw_len, const uint8_t **nv, uint32_t *nv_len);  /* sys_blob_err_t */
    void     (*led)(void *ctx, int on);                                             /* Benutzer-LED, NULL erlaubt */
    void     (*net_led)(void *ctx, int wifi, int mqtt);                             /* Wi-Fi-LED gruen, Azure-LED blau, NULL erlaubt */
    void     (*rgb)(void *ctx, int on, const uint8_t color[3]);                     /* RGB-LED, NULL erlaubt */
    void     (*oled)(void *ctx, const char lines[3][SYS_LV_LINE]);                  /* NULL erlaubt */
    void     (*bus_status)(void *ctx, void (*puts)(void *, const char *), void *pctx);     /* letzter Busfehler, NULL erlaubt */
    void     (*extra_status)(void *ctx, void (*puts)(void *, const char *), void *pctx);   /* Flashzeiten usw., NULL erlaubt */
    void     (*reset)(void *ctx, uint32_t marker);                                  /* Prozessor zuruecksetzen, Kennung aufheben */
    const char *start;                                                              /* Startgrund (restart_cause), NULL erlaubt */
} sys_netapp_ports_t;

typedef enum {
    NA_OFF_NOCONFIG = 0,                      /* Konfiguration fehlt oder ungueltig */
    NA_OFF_NOBLOB,                            /* Chipfirmware nicht im Bereich oder falsche Pruefsumme */
    NA_OFF_NORNG,                             /* Zufallsquelle gesperrt */
    NA_OFF_DRIVER,                            /* Treiber lehnt den Start ab */
    NA_ON,
    NA_SAVING,                                /* zwischen "vor dem Schreiben" und "gespeichert" */
    NA_HALTING,                               /* Sensorabbruch oder Neustart: Netz wird beendet */
    NA_HALTED                                 /* Netz aus bis zum Neustart */
} sys_na_state_t;

typedef struct {
    sys_netapp_ports_t p;
    edge_net_t         net;
    edge_shared_t      shared;                /* LED-Zustand, Messwerte fuer Modbus, Neustart-Anforderung */
    uint8_t            mode;                  /* Protokollanzeige: 0 aus, 1 angefordert, 2 laeuft */
    uint32_t           t_mode;
    led_ctl_t          mode_led;              /* LED-Zustand zu Beginn der Anzeige: Eine Aenderung beendet sie */
    uint32_t           t_sec;                 /* Beginn der laufenden Sekunde */
    uint8_t            has_sec;
    cfg_console_t      con;
    sys_lock_view_t    lv;
    sys_na_state_t     st;
    sys_blob_err_t     blob_err;
    uint32_t           chip_fw_len;           /* Laenge der geprueften Chip-Firmware, 0: keine */
    uint8_t            nv_factory;            /* 1: Kalibrierdaten aus dem Werksbestand statt aus dem Chip-Bereich */
    uint32_t           starts;
    uint8_t            oled_dirty;
    uint8_t            halt;                  /* 1 = Sensorabbruch, 2 = Neustart verlangt: Abschalten, gilt bis zum Neustart */
    uint8_t            restart;               /* 0 nichts, 1 Antwortfrist, 2 schaltet ab, 3 letzte Zeichen der Konsole, 4 Reset gerufen */
    uint32_t           t_restart;
    uint8_t            halt_phase;
    uint8_t            halt_sent;
    uint32_t           seen_rec;              /* schon gemeldete Erholungen des Busses und gescheiterte Empfaenge */
    uint32_t           seen_fail, seen_lost;  /* schon gemeldete Ausfaelle und Abmeldungen */
    uint8_t            options;               /* CFG_OPT_* der gueltigen Konfiguration, sonst 0 */
    uint32_t           t_halt, t_phase;
    char               oled_last[3][SYS_LV_LINE];
} sys_netapp_t;

void sys_netapp_init(sys_netapp_t *a, const sys_netapp_ports_t *p);   /* a genullt oder frisch, laedt und startet */
void sys_netapp_char(sys_netapp_t *a, char c);                        /* ein Zeichen der Konsole */
void sys_netapp_step(sys_netapp_t *a, uint32_t now_ms);               /* in jedem Durchlauf */
/* Messwerte fuer Home Assistant ({"t":21.5,"h":45.0}), in Zehnteln. 0 = gemerkt, -1 = Netz ist aus. */
int  sys_netapp_measure(sys_netapp_t *a, int32_t temp_tenth_c, uint32_t hum_tenth_pct);
/* Messwerte der Gassensoren. has_* = 1: Felder gueltig und in der Telemetrie. */
typedef struct {
    uint8_t  has_sgp30;
    uint16_t eco2_ppm, tvoc_ppb;
    uint8_t  has_mgas;
    uint32_t no2, eth, voc, co;                /* Rohwerte des Wandlers (ADC) */
} sys_gas_t;

/* Wie sys_netapp_measure, mit den Gaswerten: {"v":1,"t":21.5,"h":45.0,"c":612,"o":35,"no2":310,"eth":420,"voc":388,"co":251}.
 * Was nicht gueltig ist, fehlt. g darf NULL sein. */
int  sys_netapp_measure_gases(sys_netapp_t *a, int32_t temp_tenth_c, uint32_t hum_tenth_pct, const sys_gas_t *g);
/* Alle Werte eines Messrahmens fuer Modbus. *_ok = 0: Der Sensor hat in diesem Rahmen nichts Gueltiges geliefert. */
typedef struct {
    int       hts_ok, lsm_ok, lis_ok;
    int32_t   temp_tenth_c;
    uint32_t  hum_tenth_pct;
    int32_t   acc_mg[3], mag_mG[3];
    sys_gas_t gas;
    int       gyr_ok, press_ok;
    int32_t   gyr_tenth_dps[3];
    uint32_t  press_tenth_hpa;
} sys_sample_t;

/* In jedem Rahmen rufen, auch wenn Sensoren ausfallen. Wirkt unabhaengig davon, ob das Netz laeuft.
 * Sendet Beschleunigung, Drehrate und Magnetfeld als ".../motion". Vor sys_netapp_measure_gases rufen: Luftdruck ("p") und
 * Empfangspegel ("rssi") kommen von hier in die Telemetrie. */
void sys_netapp_sample(sys_netapp_t *a, const sys_sample_t *s);
/* Taste gedrueckt: 0 = A, 1 = B. Zaehlt fuer Modbus und meldet ".../button/a" bzw. "b" */
void sys_netapp_key(sys_netapp_t *a, uint32_t key);
/* Displayseite 2 (Netzwerk), 3 (Geraet) oder 4 (IPv6), je Zeile hoechstens 21 Zeichen. ctx ist sys_netapp_t* */
void sys_netapp_page(void *ctx, uint32_t page, char lines[4][22]);

/* CFG_OPT_*-Bits der gespeicherten, gueltigen Konfiguration (auch bei ausgeschaltetem Netz), sonst 0. */
unsigned sys_netapp_options(const sys_netapp_t *a);
/* Zwei Zeichen fuer das Display: "MQ" nur MQTT, "MB" nur Modbus, "BI" beide, "--" Netz laeuft nicht. Dieselbe Quelle wie die
 * Farbe der RGB-LED nach dem Start. */
const char *sys_netapp_mode_tag(const sys_netapp_t *a);
/* Dieselben Kuerzel fuer das, was tatsaechlich verbunden ist: "MQ" Broker, "MB" mindestens eine Gegenstelle, "BI" beides,
 * "--" nichts. */
const char *sys_netapp_link_tag(const sys_netapp_t *a);
const char *sys_netapp_state_name(sys_na_state_t s);

/* Netz geordnet beenden und WLAN-Chip ausschalten. Darf in jedem Durchlauf gerufen werden. */
void sys_netapp_halt(sys_netapp_t *a);
/* 1 = kein Netz und kein Funk mehr, was zu beenden waere */
int  sys_netapp_quiet(const sys_netapp_t *a);

/* Von aussen: lwIP verlangt Zufall und eine nicht zurueckkehrende Assert-Funktion (Anschluss in sys_netapp.c) */
void sys_netapp_bind_rng(sys_rng_t *g);

#endif
