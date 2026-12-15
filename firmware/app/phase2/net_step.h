/*
 * net_step.h - Verbindungsschicht fuer die Hauptschleife (C99).
 *
 * Buendelt wifi_step() und mqtt_step() zu einer Stelle, die die Hauptschleife in
 * jedem Durchlauf aufrufen kann. Kein Hardwarezugriff, kein Herstellercode.
 *
 * Grundsaetze:
 *  - net_tick() laeuft nur alle NET_TICK_MS (100 ms). Dazwischen tut er nichts.
 *  - Pro Aufruf von net_tick() hoechstens EIN Port-Aufruf: abwechselnd wifi_step()
 *    und mqtt_step(). So bleibt die Dauer je Hauptschleifendurchlauf begrenzt.
 *  - mqtt_step() erhaelt den WLAN-Zustand als net_up. Ohne WLAN passiert auf MQTT-Seite nichts.
 */
#ifndef NET_STEP_H
#define NET_STEP_H

#include <stdint.h>
#include "wifi_step.h"
#include "mqtt_step.h"

#define NET_TICK_MS 100u

typedef struct {
    wifi_t   wifi;
    mqtt_t   mqtt;
    uint32_t t_last;   /* Zeitpunkt des letzten ausgefuehrten Ticks */
    uint32_t tick;     /* laufende Nummer, bestimmt wer dran ist */
    uint8_t  has_t;    /* 1 = t_last ist gueltig */
} net_t;

void net_init(net_t *n);

/* Delegiert an wifi_set_credentials(). 0 = ok, -1 = ungueltig. */
int net_set_wifi_credentials(net_t *n, const char *ssid, const char *psk);

/* Delegiert an mqtt_set_broker(). 0 = ok, -1 = ungueltig. */
int net_set_mqtt_broker(net_t *n, const char *host, uint16_t port, const char *avail_topic);

/* Schaltet WLAN ein. MQTT wird nur eingeschaltet, wenn ein Broker gesetzt ist. */
void net_enable(net_t *n);

/* Schaltet beides aus. Ruft die Port-Funktionen nur bei offenen Verbindungen. */
void net_disable(net_t *n, const wifi_port_t *wp, const mqtt_port_t *mp);

/* Delegiert an mqtt_queue() (State-Platz, neueste gewinnt). 0 = gemerkt, -1 = ungueltig. */
int net_queue(net_t *n, const char *topic, const uint8_t *payload, uint32_t len);

/* Delegiert an mqtt_enqueue() (FIFO, fuer Discovery und Availability). 0 = eingereiht, -1 = voll oder ungueltig. */
int net_enqueue(net_t *n, const char *topic, const uint8_t *payload, uint32_t len, int retain);

/* Eine Nachricht fuer net_announce_pending(). Die Zeiger muessen bis zum Einreihen gueltig bleiben. */
typedef struct {
    const char    *topic;
    const uint8_t *payload;
    uint32_t       len;
    int            retain;
} net_msg_t;

/* Reiht msgs (count Nachrichten) je MQTT-Verbindungsaufbau genau einmal in die FIFO ein.
 * *seen merkt sich den Verbindungszaehler, bei dem zuletzt eingereiht wurde (Anfang: 0).
 * Rueckgabe:
 *   0  = nichts zu tun (kein neuer Aufbau) oder alles eingereiht; *seen wird nachgezogen.
 *  -1  = FIFO hat nicht genug Platz; es wurde nichts eingereiht, *seen bleibt. Naechster Aufruf versucht es erneut.
 *  -2  = ungueltige Argumente (NULL, count > 0 ohne msgs) oder eine Nachricht wurde abgelehnt. *seen bleibt. */
int net_announce_pending(net_t *n, uint32_t *seen, const net_msg_t *msgs, uint32_t count);

/* Zaehler der MQTT-Verbindungsaufbauten. Die Anwendung reiht Discovery neu ein, wenn er steigt. */
uint32_t net_mqtt_connects(const net_t *n);

/* Ein Tick. Ohne Wirkung, wenn seit dem letzten Tick weniger als NET_TICK_MS vergangen sind. */
void net_tick(net_t *n, uint32_t now_ms, const wifi_port_t *wp, const mqtt_port_t *mp);

wifi_state_t net_wifi_state(const net_t *n);
mqtt_state_t net_mqtt_state(const net_t *n);

/* Ein Anzeigezeichen je Zustand fuer die OLED-Zeile (2.57 D):
 * WLAN: A aus, K kein Kennwort, P kein Port, S suche, V verbunden, B Backoff.
 * MQTT: A aus, P kein Port, W wartet auf Netz, S verbindet, V verbunden, B Backoff. */
char net_wifi_code(wifi_state_t s);
char net_mqtt_code(mqtt_state_t s);

#endif /* NET_STEP_H */
