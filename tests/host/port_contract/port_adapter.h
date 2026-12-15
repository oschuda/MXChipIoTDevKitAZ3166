/*
 * port_adapter.h - Adapter von wlan_shim_t auf wifi_port_t und mqtt_port_t (C99).
 *
 * Der Adapter enthaelt keine Logik, nur Umsetzung der Signaturen und die
 * Pruefung auf fehlende Shim-Funktionen. Fehlt eine Shim-Funktion, melden die
 * Wrapper einen Fehler (wifi: WIFI_JOIN_FAIL, mqtt: MQTT_CONN_FAIL bzw. -1).
 * Die Zustandsautomaten bleiben unveraendert.
 */
#ifndef PORT_ADAPTER_H
#define PORT_ADAPTER_H

#include "wlan_shim.h"
#include "wifi_step.h"
#include "mqtt_step.h"

/* Fuellt out mit Zeigern, die ueber shim arbeiten. shim muss bis zum Ende der Nutzung gueltig bleiben. */
void adapter_wifi_port(wifi_port_t *out, const wlan_shim_t *shim);
void adapter_mqtt_port(mqtt_port_t *out, const wlan_shim_t *shim);

#endif /* PORT_ADAPTER_H */
