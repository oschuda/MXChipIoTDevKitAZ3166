/*
 * txp_ctl.h - Obergrenze der Sendeleistung aus der Ferne absenken: Annahme, Prueffenster, Rueckfall (C99, ohne Hardware).
 *
 * Regeln (docs/sendeleistung.md):
 *   - Nur mit eingeschaltetem Schalter (je einer fuer MQTT und Modbus), fruehestens TXP_LOCK_S nach dem Start.
 *   - Nie ueber die gespeicherte Grenze (cap). Alles steht nur im RAM: Nach einem Neustart gilt die gespeicherte.
 *   - Ein neuer Wert gilt zuerst auf Probe. Ohne Quittungen der Gegenstellen geht es zurueck auf den letzten bestaetigten (lkg).
 *   - Jede Anforderung traegt eine Nummer. Gescheiterte und abgeloeste Nummern sind gesperrt, sonst setzte eine zyklisch
 *     schreibende Steuerung einen alten Wert immer wieder durch.
 * Einheit: Viertel-dBm. Die Werte sind Grenzen, keine gemessene Leistung.
 */
#ifndef TXP_CTL_H
#define TXP_CTL_H

#include <stdint.h>

#define TXP_LOCK_S       60u
#define TXP_MIN_QDBM     4                    /* 1 dBm, wie in der Konfiguration */
#define TXP_WINDOW_MS    120000u              /* laenger als Ausfallerkennung (45 s) und Wiederverbinden (37 s gemessen) */
#define TXP_SILENCE_MS   45000u               /* im Fenster so lange ohne Quittung: zurueck */
#define TXP_ACKS         3u                   /* so viele Quittungen braucht die Bestaetigung */
#define TXP_FALLBACK_MS  300000u              /* so lange nach dem Fenster ohne Verbindung: zurueck auf die gespeicherte Grenze */
#define TXP_BEAT_MS      15000u               /* Abstand der Meldungen im Fenster, auf deren Quittung es ankommt */
#define TXP_BLOCKED      8u
#define TXP_TEXT_MAX     300u

typedef enum { TXP_IDLE = 0, TXP_PROBING, TXP_COMMITTED, TXP_RECOVERING } txp_state_t;

/* Warum die letzte Anforderung abgelehnt oder zurueckgenommen wurde */
typedef enum {
    TXP_OK = 0,
    TXP_BAD,                                  /* Aufbau, Nummer 0 oder dieselbe Nummer mit anderem Wert */
    TXP_RANGE,                                /* unter TXP_MIN_QDBM oder ueber der gespeicherten Grenze */
    TXP_BUSY,                                 /* Prueffenster oder Rueckfall laeuft */
    TXP_BLOCKED_ID,                           /* Nummer gescheitert oder abgeloest */
    TXP_LOCKED,                               /* Sperrzeit nach dem Start */
    TXP_NO_ACK,                               /* zurueckgenommen: Quittungen blieben aus */
    TXP_LINK,                                 /* zurueckgenommen: WLAN-Verbindung verloren */
    TXP_DRIVER,                               /* zurueckgenommen: Chip hat den Wert nicht uebernommen */
    TXP_OUTAGE                                /* zurueckgenommen: nach dem Fenster zu lange ohne Verbindung */
} txp_rc_t;

typedef struct {
    uint8_t  mqtt, modbus;                    /* Schalter der Konfiguration */
    uint8_t  state, reason;                   /* txp_state_t, txp_rc_t */
    uint8_t  cap;                             /* gespeicherte Grenze nach dem Kuerzen fuer Land und Modul */
    uint8_t  target;                          /* soll jetzt gelten */
    uint8_t  lkg;                             /* zuletzt bestaetigt */
    uint8_t  read;                            /* vom Chip zurueckgemeldete Grenze, 0 = unbekannt */
    uint8_t  requested;                       /* zuletzt angenommene Anforderung, 0 = keine */
    uint8_t  fresh, next;
    uint32_t id;                              /* ihre Nummer, 0 = keine */
    uint32_t blocked[TXP_BLOCKED];
    uint32_t rejected, rollbacks, rev;        /* rev zaehlt sichtbare Aenderungen */
    uint32_t t0, t_ack, t_ok, seen, n;
} txp_ctl_t;

/* Was der Betrieb in diesem Schritt meldet */
typedef struct {
    uint8_t  link;                            /* 1 = WLAN verbunden */
    uint8_t  ok;                              /* 1 = WLAN und, falls eingeschaltet, Broker verbunden */
    int8_t   drv;                             /* Chip: 0 uebernommen, 1 laeuft, -1 abgelehnt */
    uint8_t  read;                            /* zurueckgemeldete Grenze, 0 = unbekannt */
    uint32_t acks;                            /* Zaehler der Quittungen (MQTT PUBACK, bestaetigte Modbus-Antworten) */
} txp_in_t;

/* Beginnt neu mit der gespeicherten Grenze. Mit jedem Start des Netzes. */
void     txp_begin(txp_ctl_t *t, uint8_t cap, int mqtt, int modbus);

txp_rc_t txp_request(txp_ctl_t *t, uint32_t uptime_s, uint32_t id, int32_t qdbm);

/* {"request_id":17,"target_qdbm":40}: genau diese beiden Felder, Reihenfolge und Leerzeichen egal */
txp_rc_t txp_mqtt(txp_ctl_t *t, uint32_t uptime_s, const uint8_t *data, uint32_t len);

/* Ein Schritt. Liefert die Grenze, die der Chip jetzt bekommen soll. */
uint8_t  txp_step(txp_ctl_t *t, uint32_t now_ms, const txp_in_t *in);

const char *txp_state_name(uint32_t s);
const char *txp_reason_name(uint32_t r);

/* Zustand als JSON. Liefert die Laenge ohne Nullbyte. */
uint32_t txp_text(const txp_ctl_t *t, char out[TXP_TEXT_MAX]);

#endif
