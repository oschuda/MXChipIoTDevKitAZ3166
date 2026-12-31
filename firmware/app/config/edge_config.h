/*
 * edge_config.h - Pflichtkonfiguration und Zugangsdaten: Pruefung und Datensatz (C99).
 *
 * Ein Datensatz fuer alle Wege: Konsole, Flash (config_store.h) und Testprogramm Schritt F benutzen ihn.
 * Es gibt KEINE Vorgaben. Fehlt etwas oder ist es ungueltig, gibt es keine Konfiguration, und der Funk bleibt aus.
 * Werte stehen nie im Quelltext, im Abbild oder im Protokoll. Meldungen nennen nur das Feld, nie den Inhalt.
 */
#ifndef EDGE_CONFIG_H
#define EDGE_CONFIG_H

#include <stdint.h>

#define CFG_SSID_MAX   32u
#define CFG_PSK_MIN    8u
#define CFG_PSK_MAX    63u
#define CFG_HOST_MAX   63u
#define CFG_USER_MAX   32u
#define CFG_PASS_MAX   64u
#define CFG_NODE_MAX   16u           /* Knotenkennung: a-z, 0-9, '-' und '_' (Topic- und Entitaetsname) */
#define CFG_FORMAT     2u            /* Fassung des Datensatzes ohne MAC-Adresse (Byte 4), Laenge CFG_RECORD_V2_LEN */
#define CFG_FORMAT_MAC 3u            /* Fassung mit MAC-Adresse: Byte 316 bis 321 MAC, 322 und 323 null, Laenge CFG_RECORD_V3_LEN */
#define CFG_RECORD_V2_LEN 316u       /* Laenge der Fassung 2 in Byte, durch 4 teilbar */
#define CFG_RECORD_V3_LEN 324u       /* Laenge der Fassung 3 in Byte, durch 4 teilbar */
#define CFG_RECORD_LEN CFG_RECORD_V3_LEN   /* Puffergroesse fuer jeden Datensatz; die tatsaechliche Laenge gibt cfg_record_len() */

typedef struct {
    char     node[CFG_NODE_MAX + 1u];     /* Knotenkennung fuer Topics und Discovery, keine Vorgabe */
    char     country[3];                  /* zwei Grossbuchstaben */
    int8_t   tx_dbm;                      /* Wunsch in dBm, ab 1. Der Treiber kuerzt: hoechstens 13,5 (EU) oder 10 (andere) */
    char     ssid[CFG_SSID_MAX + 1u];
    char     psk[CFG_PSK_MAX + 1u];
    char     host[CFG_HOST_MAX + 1u];     /* Broker: Name oder IPv4-Adresse. Leer nur bei CFG_OPT_MQTT_OFF */
    uint16_t port;
    char     user[CFG_USER_MAX + 1u];     /* leer = ohne Anmeldung am Broker */
    char     pass[CFG_PASS_MAX + 1u];
    uint8_t  ip_mode;                     /* CFG_IP_*; 0 = nicht eingestellt */
    uint8_t  ip[4], mask[4], gw[4], dns[4];       /* nur bei CFG_IP_STATIC */
    uint8_t  options;                     /* CFG_OPT_*; 0 = keine Option (Vorgabe, auch bei aelteren Datensaetzen) */
    uint8_t  mac[6];                      /* MAC-Adresse des WLAN-Chips; alles 0 = nicht gesetzt (der Chip behaelt seine eigene) */
} edge_config_t;

/* Optionen (Byte 22 des Datensatzes, bis Fassung 2 immer 0). Unbekannte Bits machen den Datensatz ungueltig. */
#define CFG_OPT_GAS  0x01u           /* Gassensor SGP30 an I2C1 zuschalten */
#define CFG_OPT_MGAS 0x02u           /* Grove Multichannel Gas Sensor V2 (Adresse 0x08) an I2C1 zuschalten */
#define CFG_OPT_MODBUS   0x04u       /* Modbus TCP auf Port 502 anbieten */
#define CFG_OPT_MQTT_OFF 0x08u       /* MQTT aus. Als "aus" kodiert, damit aeltere Datensaetze unveraendert MQTT bedeuten */
#define CFG_OPT_RESTART  0x10u       /* Neustart ueber MQTT und Modbus erlauben */
#define CFG_OPT_TXP_MQTT   0x20u     /* Sendeleistung ueber MQTT verstellen, hoechstens bis tx_dbm. Nur im RAM */
#define CFG_OPT_TXP_MODBUS 0x40u     /* dasselbe ueber Modbus */
#define CFG_OPT_IPV6 0x80u           /* IPv6 zusaetzlich zu IPv4, Adressen automatisch */
#define CFG_OPT_ALL  (CFG_OPT_IPV6 | CFG_OPT_GAS | CFG_OPT_MGAS | CFG_OPT_MODBUS | CFG_OPT_MQTT_OFF | CFG_OPT_RESTART | CFG_OPT_TXP_MQTT | CFG_OPT_TXP_MODBUS)

#define CFG_IP_DHCP   1u
#define CFG_IP_STATIC 2u

typedef enum {
    CFG_OK = 0,
    CFG_E_RECORD,                         /* kein Datensatz, falsche Fassung, Laenge oder Pruefsumme */
    CFG_E_COUNTRY,
    CFG_E_POWER,
    CFG_E_SSID,
    CFG_E_PSK,
    CFG_E_HOST,
    CFG_E_PORT,
    CFG_E_LOGIN,                          /* Broker-Anmeldung: Kennwort ohne Benutzer oder unzulaessige Zeichen */
    CFG_E_IP,
    CFG_E_NODE,                           /* Knotenkennung fehlt oder enthaelt unzulaessige Zeichen */
    CFG_E_OPTION,                         /* unbekanntes Optionsbit, oder MQTT und Modbus sind beide aus */
    CFG_E_MAC                             /* MAC-Adresse mit Gruppenbit (erstes Byte ungerade) */
} cfg_err_t;

/* Prueft alle Felder. CFG_OK oder der erste Mangel. */
cfg_err_t cfg_check(const edge_config_t *c);

/* Feldname zum Fehler, ohne Inhalt. Nie NULL. */
const char *cfg_err_name(cfg_err_t e);

/* 1 = Text ist eine IPv4-Adresse, out gefuellt. */
int cfg_parse_ip(const char *s, uint8_t out[4]);

/* Laenge des Datensatzes zu dieser Konfiguration: CFG_RECORD_V2_LEN ohne MAC-Adresse (byteweise wie bisher, auch fuer aeltere
 * Firmware lesbar), CFG_RECORD_V3_LEN mit MAC-Adresse. */
uint32_t cfg_record_len(const edge_config_t *c);

/* Schreibt einen geprueften Datensatz. seq zaehlt die Speicherungen. CFG_OK oder der Mangel; dann ist out genullt. */
cfg_err_t cfg_encode(const edge_config_t *c, uint32_t seq, uint8_t out[CFG_RECORD_LEN]);

/* Liest und prueft einen Datensatz. Bei jedem Fehler ist c genullt. seq darf NULL sein. */
cfg_err_t cfg_decode(const uint8_t in[CFG_RECORD_LEN], edge_config_t *c, uint32_t *seq);

/* Loescht so, dass der Uebersetzer es nicht wegoptimiert. */
void cfg_wipe(void *p, uint32_t len);

#endif
