/*
 * modbus_tcp.h - Modbus-TCP-Server auf Port 502 ueber lwIP (C99). Protokoll: app/phase2/modbus_pdu.h, Doku: docs/modbus.md.
 *
 * Gibt es nur einmal, wie ip_port. Nur aus der Hauptschleife, nach ip_port_start() starten und vor ip_port_stop() beenden.
 * Ohne Anmeldung und ohne Verschluesselung (ADR-09): Wer das Board erreicht, liest Messwerte und schaltet die LEDs.
 * Ueber IPv6 antwortet er deshalb nur fe80::/64 und dem eigenen ULA-Netz (fc00::/7, dieselben ersten 64 Bit wie eine eigene Adresse).
 */
#ifndef MODBUS_TCP_H
#define MODBUS_TCP_H

#include <stdint.h>
#include "modbus_pdu.h"

#define MB_TCP_PORT       502u
#define MB_TCP_CONNS      2u
#define MB_TCP_ADU_MAX    260u
#define MB_TCP_EVICT_MS   10000u              /* ab dieser Stille darf eine neue Gegenstelle verdraengen */
#define MB_TCP_IDLE_MS    120000u
#define MB_TCP_PARTIAL_MS 5000u
#define MB_TCP_RETRY_MS   1000u               /* Abstand der Versuche, den Port zu oeffnen */
#define MB_TCP_UNACKED    600u                /* so viele Byte darf eine Gegenstelle hoechstens unbestaetigt lassen */
#define MB_TCP_QUEUE      6u                  /* und so viele Antworten */

typedef struct {
    uint8_t  listening;
    uint8_t  conns;                           /* offene Verbindungen */
    uint32_t accepted, refused;               /* refused: beide Plaetze belegt und in Benutzung */
    uint32_t requests, exceptions;
    uint32_t acked;                           /* so oft hat eine Gegenstelle Antworten auf TCP-Ebene bestaetigt */
    uint32_t dropped;                         /* vom Board getrennt: Stille, Kopf ungueltig, nimmt nichts ab, verdraengt */
    uint32_t blocked;                         /* TCP-Segmente ueber IPv6 von ausserhalb der Nachbarschaft, still verworfen */
} modbus_tcp_stats_t;

/* v, led, restart und txp muessen gueltig bleiben, bis modbus_tcp_stop() gerufen wird. */
void modbus_tcp_start(const mb_values_t *v, led_ctl_t *led, restart_ctl_t *restart, txp_ctl_t *txp);
void modbus_tcp_step(uint32_t now_ms);
void modbus_tcp_stop(void);                   /* schliesst Port und Verbindungen, ohne Wirkung, wenn nicht gestartet */
const modbus_tcp_stats_t *modbus_tcp_stats(void);

#endif
