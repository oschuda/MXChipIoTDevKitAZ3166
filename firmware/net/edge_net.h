/*
 * edge_net.h - Netzbetrieb in einem Stueck: Konfiguration, WLAN-Treiber, IP, MQTT, Discovery, Modbus, LED-Befehle (C99).
 *
 * Verbindet die vorhandenen Teile, ohne eigene Zustaende: edge_config -> bcm_drv -> ip_port (lwIP) -> net_step -> discovery,
 * daneben ip_port -> modbus_tcp. Welche Protokolle laufen, bestimmen CFG_OPT_MQTT_OFF und CFG_OPT_MODBUS.
 * Noch NICHT im Standardabbild (phase2.elf). Nur auf dem Host geprueft, gegen einen simulierten Chip und ein simuliertes Netz.
 * Anwendung: edge_net_start() mit gueltiger Konfiguration, edge_net_step() in jedem Durchlauf der Hauptschleife.
 */
#ifndef EDGE_NET_H
#define EDGE_NET_H

#include "bcm_drv.h"
#include "discovery.h"
#include "edge_config.h"
#include "ip_port.h"
#include "led_ctl.h"
#include "modbus_tcp.h"
#include "net_step.h"
#include "restart_ctl.h"
#include "txp_ctl.h"

/* Firmware und NVRAM des WLAN-Chips kommen immer von aussen (ADR-08 Regel 5, Gate G-B). */
typedef struct {
    const uint8_t *fw;
    uint32_t       fw_len;
    const uint8_t *nvram;
    uint32_t       nvram_len;
} edge_blob_t;

/* Gehoert der Anwendung und ueberlebt einen Neustart des Netzes */
typedef struct {
    led_ctl_t   led;                /* schreiben MQTT und Modbus */
    mb_values_t values;             /* liest Modbus */
    restart_ctl_t restart;          /* Neustart anfordern: MQTT und Modbus. Ausfuehren muss ihn die Anwendung */
    txp_ctl_t   txp;                /* Obergrenze der Sendeleistung aendern: MQTT und Modbus. Beginnt mit jedem Start des Netzes neu */
} edge_shared_t;

typedef struct {
    uint8_t     running;
    bcm_drv_t   drv;
    net_t       net;
    wifi_port_t wifi;
    uint32_t    announced;
    discovery_t disc;               /* Topics und Discovery-Configs aus der Knotenkennung der Konfiguration */
    edge_shared_t *shared;
    led_ctl_t   led_sent;           /* zuletzt fuer MQTT eingereihter Stand */
    uint32_t    led_due;            /* Bit je led_item_t: Zustand noch einreihen */
    uint32_t    led_seen;           /* Verbindungszaehler, zu dem alle Zustaende eingereiht sind */
    char        led_filter[MQTT_TOPIC_MAX + 1u];
    char        restart_topic[MQTT_TOPIC_MAX + 1u];     /* leer = Fernneustart aus, dann auch kein Abo */
    char        txp_topic[MQTT_TOPIC_MAX + 1u];         /* ".../sys/txpower/set", leer = ueber MQTT nicht verstellbar */
    uint32_t    txp_rev, txp_seen, t_txp;               /* zuletzt gemeldeter Stand, Verbindungszaehler dazu, Zeitpunkt */
    uint8_t     mqtt_on;
} edge_net_t;

/* Zufall fuer die WPA2-Anmeldung, stellt die Anwendung. 0 = ok. Anders als edge_rand() ohne Ersatz: Ist die Quelle gesperrt,
 * kommt -1, und es gibt keine Verbindung. */
int  edge_random(uint8_t *out, uint32_t len);

#define EDGE_NET_CONFIG (-1)        /* Konfiguration fehlt oder ist ungueltig: Der Chip bleibt aus */
#define EDGE_NET_DRIVER (-2)        /* Treiber lehnt ab (Bus unvollstaendig, Land, Leistung) */

/* n muss beim ersten Aufruf genullt sein. Laeuft schon etwas, wird es zuerst beendet (neue Konfiguration).
 * Hebt dabei eine Sperre des Treibers auf: nur auf Auftrag des Nutzers erneut aufrufen.
 * shared muss gueltig bleiben, bis das Netz beendet ist. 0 = gestartet. */
int  edge_net_start(edge_net_t *n, const bcm_bus_t *bus, const edge_blob_t *blob, const edge_config_t *c, edge_shared_t *shared);

void edge_net_step(edge_net_t *n, uint32_t now_ms);

/* Messwerte als JSON. Der neueste Stand gewinnt. 0 = gemerkt, -1 = ungueltig. */
int  edge_net_state(edge_net_t *n, const uint8_t *json, uint32_t len);

/* Nachricht unter "homesphere/edge/<knoten>/<name>", nicht gespeichert (retained). Entfaellt ohne Verbindung, und solange weniger
 * als room Plaetze der FIFO frei sind. 0 = eingereiht. */
int  edge_net_say(edge_net_t *n, const char *name, const uint8_t *data, uint32_t len, uint32_t room);

/* Trennt alles, schaltet den Chip aus und loescht die Zugangsdaten aus dem Speicher. */
void edge_net_stop(edge_net_t *n);

/* Hebt die Sperre nach zu vielen Ausfaellen auf (BCM_ST_LOCKED). Nur auf Auftrag des Nutzers. */
void edge_net_unlock(edge_net_t *n);

#endif
