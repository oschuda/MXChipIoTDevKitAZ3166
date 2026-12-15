/*
 * wlan_shim.h - Schmale, eigene Schnittstelle zum WLAN-/Netzwerk-Treiber (C99).
 *
 * Diese Datei ist NICHT aus einem Fremdrepo uebernommen. Sie beschreibt nur, was
 * der Adapter braucht. Eine Implementierung auf dem Board waere ein Herstellertreiber
 * und unterliegt ADR-08 Regel 5 (Einzelfreigabe). Hier gibt es nur die Testimplementierung.
 *
 * Alle Funktionen kehren sofort zurueck. Rueckgaben: 0 = ok, sonst Fehler,
 * sofern unten nicht anders angegeben.
 */
#ifndef WLAN_SHIM_H
#define WLAN_SHIM_H

#include <stdint.h>

typedef struct {
    int  (*init)(void);
    int  (*join_start)(const char *ssid, const char *psk);   /* 0 = angestossen */
    int  (*join_poll)(void);                                 /* 0 = verbunden, 1 = laeuft, -1 = fehlgeschlagen */
    int  (*is_up)(void);                                     /* 1 = Verbindung steht */
    void (*leave)(void);

    int  (*mq_connect_start)(const char *host, uint16_t port, const char *will_topic, const char *will_payload);
    int  (*mq_connect_poll)(void);                           /* 0 = verbunden, 1 = laeuft, -1 = fehlgeschlagen */
    int  (*mq_is_connected)(void);                           /* 1 = verbunden */
    int  (*mq_publish)(const char *topic, const uint8_t *payload, uint32_t len, int retain);
    void (*mq_close)(void);
} wlan_shim_t;

#endif /* WLAN_SHIM_H */
