/*
 * discovery.h - Home-Assistant-Discovery: kompakte Configs, zur Laufzeit aus der Knotenkennung gebaut (C99).
 * Siehe Doku 2.59 und docs/mqtt-homeassistant.md.
 *
 * Zwei Entitaeten: Temperatur und Luftfeuchte des HTS221. Mit zugeschaltetem Gassensor (SGP30) kommen zwei dazu:
 * eCO2 und TVOC. Kein Heap, kein printf.
 * Die Knotenkennung kommt aus der Konfiguration (edge_config.h, Feld node), nicht aus dem Quelltext.
 * Topic-Schema (PROJEKTPLAN.md 8.1/8.2):
 *   homesphere/edge/<node>/telemetry     Messwerte als JSON {"v":1,"t":..,"h":..} (mit Gassensor zusaetzlich "c":ppm,"o":ppb), QoS 0, nicht retained
 *   homesphere/edge/<node>/availability  online / offline (Last Will), QoS 1, retained
 *   homeassistant/sensor/<node>/<entity>/config   Discovery, QoS 1, retained
 */
#ifndef DISCOVERY_H
#define DISCOVERY_H

#include <stdint.h>
#include "net_step.h"

#define DISCOVERY_NODE_MAX 16u   /* gleich CFG_NODE_MAX (edge_config.h); edge_net.c prueft das beim Uebersetzen */
#define DISCOVERY_BASE     2u    /* HTS221: Temperatur, Luftfeuchte */
#define DISCOVERY_COUNT    4u    /* Obergrenze mit Gassensor, passt mit "online" in die FIFO (MQTT_OUTBOX_N = 6) */

typedef struct {
    char      node[DISCOVERY_NODE_MAX + 1u];
    char      state_topic[MQTT_TOPIC_MAX + 1u];
    char      avail_topic[MQTT_TOPIC_MAX + 1u];
    char      cfg_topic[DISCOVERY_COUNT][MQTT_TOPIC_MAX + 1u];
    uint8_t   cfg_json[DISCOVERY_COUNT][MQTT_PAYLOAD_MAX];
    net_msg_t msgs[DISCOVERY_COUNT];
    uint32_t  count;         /* gueltige Eintraege: DISCOVERY_BASE, mit Gassensor DISCOVERY_COUNT */
} discovery_t;

/* Baut Topics und Configs fuer node (1 bis DISCOVERY_NODE_MAX Zeichen aus a-z, 0-9, '-', '_').
 * 0 = fertig, -1 = ungueltige Kennung oder etwas passt nicht in die Grenzen (dann ist d genullt). */
int discovery_build(discovery_t *d, const char *node);

/* Wie discovery_build, mit gas != 0 zusaetzlich eCO2 und TVOC (Schluessel "c" und "o" in der Telemetrie). */
int discovery_build_ex(discovery_t *d, const char *node, int gas);

/* Configs (retained), d->count Eintraege. Gueltig, solange d unveraendert bleibt. */
const net_msg_t *discovery_messages(const discovery_t *d);

#endif /* DISCOVERY_H */
