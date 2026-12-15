/*
 * wifi_step.h - Nicht blockierender WLAN-Zustandsautomat (C99).
 *
 * Status: Zustandsmaschine und Port-Schnittstelle. KEIN WLAN-Treiber.
 * Der herstellerabhaengige Port (WICED, EMW3166) ist nicht enthalten, weil die
 * WLAN-Binaerdateien nach ADR-08 Regel 5 nicht in den Build uebernommen werden
 * duerfen. Solange kein Port eingebunden ist, bleibt EDGE_WLAN_ENABLE=OFF.
 *
 * Grundsaetze:
 *  - Jeder wifi_step()-Aufruf macht hoechstens EINEN Port-Aufruf und kehrt sofort zurueck.
 *    Keine Warteschleife, kein Sleep. Die Hauptschleife bedient den Watchdog weiter.
 *  - Die Zeit wird von aussen uebergeben (now_ms). Damit ist der Automat ohne Board testbar.
 *  - Zugangsdaten kommen nur zur Laufzeit ueber wifi_set_credentials(). Sie stehen
 *    nie im Quelltext. Der Automat gibt keine Werte aus und protokolliert nichts.
 */
#ifndef WIFI_STEP_H
#define WIFI_STEP_H

#include <stdint.h>

#define WIFI_SSID_MAX       32u   /* ohne Abschluss-Nullbyte */
#define WIFI_PSK_MIN        8u    /* WPA2-Passphrase */
#define WIFI_PSK_MAX        63u   /* ohne Abschluss-Nullbyte */
#define WIFI_JOIN_TIMEOUT_MS 15000u
#define WIFI_BACKOFF_MIN_MS  1000u
#define WIFI_BACKOFF_MAX_MS  60000u

typedef enum {
    WIFI_ST_DISABLED = 0,  /* aus; wifi_step() tut nichts */
    WIFI_ST_NO_CRED,       /* eingeschaltet, aber keine gueltigen Zugangsdaten */
    WIFI_ST_NO_PORT,       /* eingeschaltet, aber Port unvollstaendig */
    WIFI_ST_INIT,          /* Port initialisieren */
    WIFI_ST_START,         /* Verbindungsaufbau anstossen */
    WIFI_ST_JOINING,       /* Verbindungsaufbau laeuft, Ergebnis wird abgefragt */
    WIFI_ST_CONNECTED,     /* verbunden */
    WIFI_ST_BACKOFF        /* Wartezeit vor dem naechsten Versuch */
} wifi_state_t;

/* Rueckgaben von join_poll() */
#define WIFI_JOIN_OK       0
#define WIFI_JOIN_PENDING  1
#define WIFI_JOIN_FAIL    (-1)

typedef struct {
    char ssid[WIFI_SSID_MAX + 1u];
    char psk[WIFI_PSK_MAX + 1u];
} wifi_cred_t;

/* Port-Schnittstelle. Jede Funktion kehrt sofort zurueck. Alle Zeiger muessen gesetzt sein. */
typedef struct {
    void *ctx;
    int  (*init)(void *ctx);                                  /* 0 = ok */
    int  (*join_start)(void *ctx, const wifi_cred_t *cred);   /* 0 = angestossen */
    int  (*join_poll)(void *ctx);                             /* WIFI_JOIN_* */
    int  (*is_up)(void *ctx);                                 /* 1 = Verbindung steht */
    void (*leave)(void *ctx);                                 /* Verbindung trennen / Versuch abbrechen */
} wifi_port_t;

typedef struct {
    wifi_state_t state;
    wifi_cred_t  cred;
    uint8_t      has_cred;
    uint32_t     t_mark;      /* Beginn des aktuellen Joins oder Backoffs */
    uint32_t     backoff_ms;  /* letzte Wartezeit des Backoffs, 0 = keine (nach Erfolg oder disable) */
    uint32_t     errors;      /* Anzahl Fehlschlaege seit dem letzten Verbinden */
} wifi_t;

void wifi_init(wifi_t *w);

/* 0 = gueltig und uebernommen. -1 = ungueltig (Laenge oder NULL). Bei Fehler bleibt der alte Stand. */
int wifi_set_credentials(wifi_t *w, const char *ssid, const char *psk);

/* Schaltet ein. Nur aus DISABLED heraus. Ruft keinen Port auf. */
void wifi_enable(wifi_t *w);

/* Schaltet aus. Ruft leave() nur, wenn eine Verbindung oder ein Versuch laeuft. */
void wifi_disable(wifi_t *w, const wifi_port_t *p);

/* Ein Schritt. Hoechstens ein Port-Aufruf. Liefert den neuen Zustand. */
wifi_state_t wifi_step(wifi_t *w, uint32_t now_ms, const wifi_port_t *p);

wifi_state_t wifi_state(const wifi_t *w);

#endif /* WIFI_STEP_H */
