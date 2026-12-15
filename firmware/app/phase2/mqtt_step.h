/*
 * mqtt_step.h - Nicht blockierender MQTT-Zustandsautomat (C99).
 *
 * Status: Zustandsmaschine und Port-Schnittstelle. KEIN MQTT-Client, KEIN Netzwerk.
 * Der herstellerabhaengige Transport (Socket/TLS ueber den WLAN-Port) ist nicht
 * enthalten. Er liegt nach ADR-08 Regel 5 ausserhalb des Repos (siehe 2.55 D).
 *
 * Grundsaetze:
 *  - Jeder mqtt_step()-Aufruf macht hoechstens EINEN Port-Aufruf und kehrt sofort zurueck.
 *  - Keine Warteschleife. Die Hauptschleife bedient den Watchdog (2 000 ms) weiter.
 *  - Die Zeit wird von aussen uebergeben (now_ms). Netzstatus kommt als Parameter.
 *  - Es gibt genau einen Nachrichtenplatz. Eine neue Nachricht ersetzt eine noch
 *    nicht gesendete (neueste gewinnt). Gezaehlt wird jeder Ersatz.
 *  - Broker-Daten kommen nur zur Laufzeit ueber mqtt_set_broker(). Keine Werte im Code.
 *    Benutzer und Kennwort fuer den Broker sind in dieser Stufe nicht vorgesehen.
 */
#ifndef MQTT_STEP_H
#define MQTT_STEP_H

#include <stdint.h>

#define MQTT_HOST_MAX         63u     /* ohne Abschluss-Nullbyte */
#define MQTT_TOPIC_MAX        64u     /* ohne Abschluss-Nullbyte */
#define MQTT_PAYLOAD_MAX      128u    /* Bytes je Nachricht */
#define MQTT_CONNECT_TIMEOUT_MS 10000u
#define MQTT_LINK_CHECK_MS    1000u   /* Mindestabstand zwischen zwei is_connected()-Abfragen */
#define MQTT_BACKOFF_MIN_MS   1000u
#define MQTT_BACKOFF_MAX_MS   60000u

/* Rueckgaben von connect_poll() */
#define MQTT_CONN_OK       0
#define MQTT_CONN_PENDING  1
#define MQTT_CONN_FAIL    (-1)

typedef enum {
    MQTT_ST_OFF = 0,     /* aus; mqtt_step() tut nichts */
    MQTT_ST_NO_PORT,     /* eingeschaltet, Port unvollstaendig */
    MQTT_ST_WAIT_NET,    /* wartet auf Netz (WLAN verbunden) */
    MQTT_ST_CONNECTING,  /* Verbindungsaufbau laeuft */
    MQTT_ST_CONNECTED,   /* verbunden, Nachrichten werden gesendet */
    MQTT_ST_BACKOFF      /* Wartezeit vor dem naechsten Versuch */
} mqtt_state_t;

typedef struct {
    char     host[MQTT_HOST_MAX + 1u];
    char     topic[MQTT_TOPIC_MAX + 1u];
    uint16_t port;
} mqtt_broker_t;

/* Port-Schnittstelle. Jede Funktion kehrt sofort zurueck. Alle Zeiger muessen gesetzt sein. */
typedef struct {
    void *ctx;
    int  (*connect_start)(void *ctx, const mqtt_broker_t *b);            /* 0 = angestossen */
    int  (*connect_poll)(void *ctx);                                     /* MQTT_CONN_* */
    int  (*is_connected)(void *ctx);                                     /* 1 = verbunden */
    int  (*publish)(void *ctx, const char *topic,
                    const uint8_t *payload, uint32_t len);               /* 0 = angenommen */
    void (*close)(void *ctx);                                            /* Verbindung trennen */
} mqtt_port_t;

typedef struct {
    mqtt_state_t state;
    mqtt_broker_t broker;
    uint8_t  has_broker;
    uint8_t  pending;             /* 1 = eine Nachricht wartet auf Versand */
    uint8_t  need_close;          /* 1 = close() steht noch aus (Eintritt in BACKOFF) */
    uint8_t  payload[MQTT_PAYLOAD_MAX];
    uint32_t payload_len;
    uint32_t t_mark;              /* Beginn des Verbindungsaufbaus oder Backoffs */
    uint32_t t_check;             /* letzte is_connected()-Abfrage */
    uint32_t backoff_ms;          /* letzte Wartezeit, 0 = keine */
    uint32_t errors;              /* Fehlschlaege seit dem letzten Verbinden */
    uint32_t published;           /* vom Port angenommene Nachrichten */
    uint32_t dropped;             /* durch neuere Nachrichten ersetzte Nachrichten */
} mqtt_t;

void mqtt_init(mqtt_t *m);

/* 0 = uebernommen. -1 = ungueltig (Laenge, Port 0, NULL) oder nicht im Zustand OFF. */
int mqtt_set_broker(mqtt_t *m, const char *host, uint16_t port, const char *topic);

/* 0 = eingeschaltet (WAIT_NET). -1 = kein Broker gesetzt oder bereits eingeschaltet. Ruft keinen Port auf. */
int mqtt_enable(mqtt_t *m);

/* Schaltet aus. Ruft close() nur, wenn eine Verbindung oder ein Abbau noch offen ist. */
void mqtt_disable(mqtt_t *m, const mqtt_port_t *p);

/* 0 = Nachricht gemerkt. -1 = ungueltig (NULL, Laenge 0 oder groesser als MQTT_PAYLOAD_MAX). */
int mqtt_queue(mqtt_t *m, const uint8_t *payload, uint32_t len);

/* Ein Schritt. Hoechstens ein Port-Aufruf. Liefert den neuen Zustand. */
mqtt_state_t mqtt_step(mqtt_t *m, uint32_t now_ms, int net_up, const mqtt_port_t *p);

mqtt_state_t mqtt_state(const mqtt_t *m);
uint32_t     mqtt_published(const mqtt_t *m);
uint32_t     mqtt_dropped(const mqtt_t *m);

#endif /* MQTT_STEP_H */
