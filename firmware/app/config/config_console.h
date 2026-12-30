/*
 * config_console.h - Eingabe der Konfiguration ueber eine lokale Konsole (Laborweg, docs/phase2-vorbereitung.md 2.58), C99.
 *
 * Nur die Auswertung. Den Empfang auf dem Board gibt es noch nicht. Es gibt kein Echo. Ausgaben nennen Felder und
 * Zustaende, nie Netzname, Kennwort, Broker oder Benutzer. Jede Zeile wird nach der Auswertung geloescht.
 *
 *   land DE               leistung 10           ssid <Netzname>       kennwort <Kennwort>
 *   broker <Name> <Port>  benutzer [Name]       brokerkennwort [Kennwort]
 *   ip dhcp               ip <Adresse> <Maske> <Gateway> <DNS>        (Gateway oder DNS ohne Wert: 0.0.0.0)
 *   gassensor ein|aus     (SGP30 zuschalten, Vorgabe aus)     multigas ein|aus   (Grove Multichannel Gas Sensor V2, Vorgabe aus)
 *   modbus ein|aus        mqtt ein|aus         fernneustart ein|aus   (Neustart ueber MQTT und Modbus erlauben, Vorgabe aus)
 *   neustart              (sofort, unabhaengig vom Schalter; ein nicht gespeicherter Entwurf geht verloren)
 *   zeigen   speichern    verwerfen             loeschen ja           entsperren   status   version
 */
#ifndef CONFIG_CONSOLE_H
#define CONFIG_CONSOLE_H

#include "config_store.h"

#define CON_LINE_MAX 127u

typedef struct {
    const cfg_flash_t *flash;
    void (*puts)(void *ctx, const char *s);
    void (*saved)(void *ctx);              /* nach speichern oder loeschen: Netz neu starten. NULL erlaubt */
    void (*unlock)(void *ctx);             /* hebt die Sperre des WLAN-Treibers auf. NULL erlaubt */
    void (*before)(void *ctx);             /* vor jedem Schreiben oder Loeschen im Flash: Netz beenden. NULL erlaubt */
    void (*status)(void *ctx);             /* Befehl "status": Zustand ohne Geheimnisse ausgeben. NULL erlaubt */
    void (*restart)(void *ctx);            /* Befehl "neustart". NULL erlaubt */
    void          *ctx;
    edge_config_t  edit;                   /* Entwurf, gilt erst nach "speichern" */
    char           line[CON_LINE_MAX + 1u];
    uint32_t       n;
    uint8_t        skip;                   /* zu lange Zeile: bis zum Ende verwerfen */
} cfg_console_t;

void cfg_console_init(cfg_console_t *k, const cfg_flash_t *flash, void (*puts)(void *, const char *), void *ctx);

/* Ein empfangenes Zeichen. */
void cfg_console_char(cfg_console_t *k, char c);

#endif
