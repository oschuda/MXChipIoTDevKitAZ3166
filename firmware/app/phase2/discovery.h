/*
 * discovery.h - Home-Assistant-Discovery: kompakte Configs, zur Laufzeit aus der Knotenkennung gebaut (C99).
 * Siehe Doku 2.59 und docs/mqtt-homeassistant.md.
 *
 * Zwei Entitaeten: Temperatur und Luftfeuchte des HTS221. Mit zugeschaltetem Gassensor SGP30 kommen zwei dazu (eCO2, TVOC),
 * mit dem Multichannel-Gassensor vier (NO2, Ethanol, VOC, CO als Rohwerte). Am Ende stehen immer zwei Lichter: Benutzer-LED
 * und RGB-LED (mit Farbe). Kein Heap, kein printf.
 * Die Knotenkennung kommt aus der Konfiguration (edge_config.h, Feld node), nicht aus dem Quelltext.
 * Topic-Schema (PROJEKTPLAN.md 8.1/8.2):
 *   homesphere/edge/<node>/telemetry     Messwerte als JSON {"v":1,"t":..,"h":..} (mit Gassensor zusaetzlich "c":ppm,"o":ppb), QoS 0, nicht retained
 *   homesphere/edge/<node>/availability  online / offline (Last Will), QoS 1, retained
 *   homesphere/edge/<node>/led/<user|rgb|farbe>       Zustand, QoS 1, retained
 *   homesphere/edge/<node>/led/<user|rgb|farbe>/set   Befehl an das Board (docs/leds.md)
 *   homeassistant/<sensor|light>/<node>/<entity>/config   Discovery, QoS 1, retained
 */
#ifndef DISCOVERY_H
#define DISCOVERY_H

#include <stdint.h>
#include "net_step.h"

#define DISCOVERY_NODE_MAX 16u   /* gleich CFG_NODE_MAX (edge_config.h); edge_net.c prueft das beim Uebersetzen */
#define DISCOVERY_BASE     2u    /* HTS221: Temperatur, Luftfeuchte */
#define DISCOVERY_SGP30    2u    /* zusaetzlich mit SGP30: eCO2, TVOC */
#define DISCOVERY_MGAS     4u    /* zusaetzlich mit Multichannel-Gassensor: NO2, Ethanol, VOC, CO */
#define DISCOVERY_LED      2u    /* immer, als letzte: Benutzer-LED, RGB-LED */
#define DISCOVERY_COUNT    (DISCOVERY_BASE + DISCOVERY_SGP30 + DISCOVERY_MGAS + DISCOVERY_LED)   /* Obergrenze, passt mit "online" in die FIFO (MQTT_OUTBOX_N = 12) */

/* Optionsmaske fuer discovery_build_ex: gleiche Werte wie CFG_OPT_GAS und CFG_OPT_MGAS (edge_config.h, geprueft in edge_net.c) */
#define DISC_OPT_SGP30     0x01u
#define DISC_OPT_MGAS      0x02u

typedef struct {
    char      node[DISCOVERY_NODE_MAX + 1u];
    char      state_topic[MQTT_TOPIC_MAX + 1u];
    char      avail_topic[MQTT_TOPIC_MAX + 1u];
    char      led_base[MQTT_TOPIC_MAX + 1u];      /* "homesphere/edge/<node>/led/" */
    char      cfg_topic[DISCOVERY_COUNT][MQTT_TOPIC_MAX + 1u];
    uint8_t   cfg_json[DISCOVERY_COUNT][MQTT_PAYLOAD_MAX];
    net_msg_t msgs[DISCOVERY_COUNT];
    uint32_t  count;         /* gueltige Eintraege: DISCOVERY_BASE und DISCOVERY_LED, dazu je Option die Zahl der Entitaeten */
} discovery_t;

/* Baut Topics und Configs fuer node (1 bis DISCOVERY_NODE_MAX Zeichen aus a-z, 0-9, '-', '_').
 * 0 = fertig, -1 = ungueltige Kennung oder etwas passt nicht in die Grenzen (dann ist d genullt). */
int discovery_build(discovery_t *d, const char *node);

/* Wie discovery_build, mit options (DISC_OPT_*) zusaetzlich die Entitaeten der Gassensoren: SGP30 eCO2 und TVOC (Schluessel
 * "c" und "o" in der Telemetrie), Multichannel NO2, Ethanol, VOC und CO (Schluessel "no2", "eth", "voc", "co", Rohwerte). */
int discovery_build_ex(discovery_t *d, const char *node, unsigned options);

/* Configs (retained), d->count Eintraege. Gueltig, solange d unveraendert bleibt. */
const net_msg_t *discovery_messages(const discovery_t *d);

#endif /* DISCOVERY_H */
