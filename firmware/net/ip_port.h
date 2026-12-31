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
#define IP_CMD_MAX       64u        /* laengster Inhalt eines MQTT-Befehls */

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

typedef enum {
    IP_SUB_NONE = 0,                /* keine Verbindung oder kein Abo verlangt */
    IP_SUB_WAIT,                    /* gesendet, noch nicht bestaetigt */
    IP_SUB_OK,
    IP_SUB_REFUSED                  /* Broker lehnt ab oder antwortet nicht. Messwerte laufen weiter. */
} ip_sub_t;

/* Befehl ueber MQTT. topic gilt nur waehrend des Aufrufs. 0 = ausgefuehrt, sonst ungueltig (wird nur gezaehlt). */
typedef int (*ip_cmd_t)(void *ctx, const char *topic, const uint8_t *data, uint32_t len);

typedef struct {
    uint32_t rx, rx_dropped, tx, tx_dropped, tx_queued;
    ip_mqtt_err_t mqtt_err;         /* warum der letzte Aufbau scheiterte oder die Verbindung endete */
    ip_sub_t sub, sub2, sub3;       /* erstes bis drittes Abo */
    uint32_t cmd_ok, cmd_bad;       /* ausgefuehrte und ignorierte Befehle */
    uint32_t acked;                 /* vom Broker bestaetigte Nachrichten (PUBACK) */
} ip_stats_t;

/* Gemeinsame Puffer von lwIP seit dem Einschalten: Hoechststaende und fehlgeschlagene Anforderungen */
typedef struct {
    uint32_t heap_max, heap_size, heap_err, rx_max, rx_size, rx_err, seg_err, pcb_err;
} ip_buffers_t;

/* Uebernimmt Adressen und Broker-Anmeldung aus c. client_id muss gueltig bleiben. Nach ip_port_stop() erneut erlaubt. */
void ip_port_start(const edge_config_t *c, const char *client_id, ip_send_t send, void *ctx);

/* Abonniert filter und, wenn nicht NULL, filter2 und filter3 nach jedem Verbinden (QoS 1). Nach ip_port_start() rufen, gilt bis
 * ip_port_stop(). Filter und ctx muessen so lange gueltig bleiben. Beim Broker gespeicherte Befehle (retained) werden ignoriert: Sie wuerden nach jedem Verbinden
 * einen alten Stand wiederherstellen. */
void ip_port_commands(const char *filter, const char *filter2, const char *filter3, ip_cmd_t cb, void *ctx);

/* Empfangener Rahmen. Wird nur kopiert, die Verarbeitung folgt in ip_port_step(). */
void ip_port_rx(const uint8_t *eth, uint16_t len);

/* In jedem Durchlauf der Hauptschleife. up = WLAN verbunden, mac gilt dann. */
void ip_port_step(uint32_t now_ms, int up, const uint8_t mac[6]);

/* IPv6-Adresse i (0 = fe80::, dann die Praefixe des Routers) als Text. IP6_NONE: keine, out leer. */
#define IP6_ADDRS 4u
#define IP6_TEXT  40u
typedef enum { IP6_NONE = 0, IP6_CHECKING, IP6_VALID, IP6_DUPLICATE } ip6_state_t;
ip6_state_t ip_port_addr6(uint32_t i, char out[IP6_TEXT]);

int  ip_port_has_addr(void);
void ip_port_addr(uint8_t out[4]);
/* Je 4 Byte: Adresse, Subnetzmaske, Gateway, erster DNS-Server. 0.0.0.0 = nicht gesetzt */
void ip_port_info(uint8_t out[16]);
const ip_stats_t *ip_port_stats(void);
void ip_port_buffers(ip_buffers_t *b);

/* Trennt alles und loescht die Anmeldung. */
void ip_port_stop(void);

extern const mqtt_port_t ip_port_mqtt;

#endif
