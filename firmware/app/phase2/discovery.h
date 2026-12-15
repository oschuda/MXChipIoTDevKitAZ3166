/*
 * discovery.h - Home-Assistant-Discovery: feste, kompakte Configs (C99). Siehe Doku 2.59.
 *
 * Zwei Entitaeten: Temperatur und Luftfeuchte des HTS221. Kein Heap, kein printf.
 * Die Knotenkennung ist ein neutraler Platzhalter und enthaelt keine Standort- oder Geraetedaten.
 */
#ifndef DISCOVERY_H
#define DISCOVERY_H

#include <stdint.h>
#include "net_step.h"

#define DISCOVERY_NODE        "edge1"
#define DISCOVERY_STATE_TOPIC "edge/" DISCOVERY_NODE "/state"
/* Muss als avail_topic an net_set_mqtt_broker() gehen, sonst bleiben die Entitaeten "nicht verfuegbar". */
#define DISCOVERY_AVAIL_TOPIC "edge/" DISCOVERY_NODE "/availability"

#define DISCOVERY_COUNT 2u    /* passt mit "online" in die FIFO (MQTT_OUTBOX_N = 4) */

/* Configs (retained). Die Liste hat DISCOVERY_COUNT Eintraege und ist dauerhaft gueltig. */
const net_msg_t *discovery_messages(void);

#endif /* DISCOVERY_H */
