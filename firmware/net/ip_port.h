/*
 * ip_port.h - IP und MQTT ueber lwIP: Adresse (DHCP oder fest), Namensaufloesung, MQTT-Client als mqtt_port_t (C99).
 *
 * Gibt es nur einmal, weil lwIP globale Zustaende hat. Nur aus der Hauptschleife benutzen.
 * Kein TLS: Benutzer und Kennwort des Brokers gehen im Klartext durch das Netz (ADR-03).
 */
#ifndef IP_PORT_H
#define IP_PORT_H

#include <stdint.h>
#include "edge_config.h"
#include "mqtt_step.h"

#define IP_RX_QUEUE      8u
#define IP_TX_QUEUE      6u
#define IP_FRAME_MAX     1514u
#define IP_MQTT_KEEPALIVE_S 30u    /* nach dem 1,5-Fachen ohne Antwort gilt der Broker als weg */

/* Sendet einen Ethernet-Rahmen. 0 = gesendet, 1 = spaeter erneut, -1 = verworfen */
typedef int (*ip_send_t)(void *ctx, const uint8_t *eth, uint16_t len);

typedef enum {
    IP_MQTT_NONE = 0,
    IP_MQTT_NO_ADDR,                /* keine IP-Adresse */
    IP_MQTT_DNS,                    /* Name des Brokers nicht aufgeloest */
    IP_MQTT_TCP,                    /* Broker nicht erreichbar oder Verbindung vor der Antwort beendet */
    IP_MQTT_LOGIN,                  /* Broker lehnt die Anmeldung ab */
    IP_MQTT_REFUSED,                /* Broker lehnt aus anderem Grund ab */
    IP_MQTT_LOST                    /* Verbindung stand und ging verloren */
} ip_mqtt_err_t;

typedef struct {
    uint32_t rx, rx_dropped, tx, tx_dropped, tx_queued;
    ip_mqtt_err_t mqtt_err;         /* warum der letzte Aufbau scheiterte oder die Verbindung endete */
} ip_stats_t;

/* Uebernimmt Adressen und Broker-Anmeldung aus c. client_id muss gueltig bleiben. Nach ip_port_stop() erneut erlaubt. */
void ip_port_start(const edge_config_t *c, const char *client_id, ip_send_t send, void *ctx);

/* Empfangener Rahmen. Wird nur kopiert, die Verarbeitung folgt in ip_port_step(). */
void ip_port_rx(const uint8_t *eth, uint16_t len);

/* In jedem Durchlauf der Hauptschleife. up = WLAN verbunden, mac gilt dann. */
void ip_port_step(uint32_t now_ms, int up, const uint8_t mac[6]);

int  ip_port_has_addr(void);
void ip_port_addr(uint8_t out[4]);
const ip_stats_t *ip_port_stats(void);

/* Trennt alles und loescht die Anmeldung. */
void ip_port_stop(void);

extern const mqtt_port_t ip_port_mqtt;

#endif
