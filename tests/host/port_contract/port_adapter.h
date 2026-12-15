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

/* Zustand des WLAN-Adapters, vom Aufrufer bereitgestellt. Lebensdauer wie der Shim. */
typedef struct {
    const wlan_shim_t *shim;
    uint8_t            link_lost;   /* 1 = is_up() lieferte 0; beim naechsten join_start() wird vorher leave() aufgerufen */
} wifi_adapter_t;

/* Fuellt out und a. shim muss bis zum Ende der Nutzung gueltig bleiben.
 * Abbruch-Aufraeumen: Liefert is_up() 0, setzt der Adapter link_lost. Der Automat ruft in
 * diesem Fall kein leave() auf (WLAN CONNECTED -> BACKOFF). Vor dem naechsten join_start()
 * ruft der Adapter deshalb leave() des Shim genau einmal auf. */
void adapter_wifi_port(wifi_port_t *out, wifi_adapter_t *a, const wlan_shim_t *shim);
void adapter_mqtt_port(mqtt_port_t *out, const wlan_shim_t *shim);

#endif /* PORT_ADAPTER_H */
