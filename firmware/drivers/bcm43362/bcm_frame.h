/*
 * bcm_frame.h - Rahmenformat zwischen Host und WLAN-Chip (BCM43362): SDPCM, CDC, BDC.
 *
 * Eigener Code (C99). Reiner Codec: kein SDIO, keine Wartezeit, kein Speicher auf dem Heap.
 * Formatfakten aus Apache NuttX, Commit baa5099495546c2a960ce028f02ab3277ed99ca7,
 * drivers/wireless/ieee80211/bcm43xxx (nur gelesen, kein Quelltext uebernommen, ADR-08 Regel 4).
 * Nicht Teil eines Firmware-Builds. Kein Nachweis am Chip.
 *
 * Schichten (alle Felder little-endian, ausser Ereignisfelder: big-endian):
 *   SDPCM 12 Byte  -> Kanal 0: CDC 16 Byte + optionaler Name mit NUL + Daten
 *                  -> Kanal 1: BDC 4 Byte + Ethernet 14 + Broadcom 10 + Ereignis 48 + Daten
 *                  -> Kanal 2: 2 Byte Fuellung (nur Senden) + BDC 4 Byte + Ethernet-Rahmen
 */
#ifndef BCM_FRAME_H
#define BCM_FRAME_H

#include <stddef.h>
#include <stdint.h>

#define BCM_SDPCM_HDR     12u
#define BCM_CDC_HDR       16u
#define BCM_BDC_HDR       4u
#define BCM_DATA_OFFSET   14u   /* SDPCM-Kopf + 2 Byte Fuellung bei Datenrahmen */
#define BCM_EVENT_HDR     72u   /* Ethernet 14 + Broadcom 10 + Ereignis 48 */
#define BCM_EVENT_COUNT   129u  /* Ereignisnummern 0..128 */
#define BCM_EVENT_MASK_LEN 17u  /* (129 + 7) / 8 */

#define BCM_CMD_GET_VAR   262u
#define BCM_CMD_SET_VAR   263u

/* Fehler (negativ) */
#define BCM_E_ARG        (-1)   /* ungueltiges Argument */
#define BCM_E_SPACE      (-2)   /* Puffer zu klein bzw. Rahmen zu lang */
#define BCM_E_HEADER     (-3)   /* Laenge oder Pruefwert falsch */
#define BCM_E_OFFSET     (-4)   /* Datenbeginn liegt ausserhalb des Rahmens */
#define BCM_E_SHORT      (-5)   /* Inhalt kuerzer als sein Kopf */
#define BCM_E_CHANNEL    (-6)   /* unbekannter Kanal */
#define BCM_E_UNEXPECTED (-7)   /* Antwort ohne passende Anfrage */
#define BCM_E_EVENT      (-8)   /* kein Broadcom-Ereignis oder Nummer zu gross */
#define BCM_E_CREDIT     (-9)   /* Chip erlaubt gerade keinen Senderahmen */

/* Art eines empfangenen Rahmens (>= 0) */
typedef enum {
    BCM_RX_NONE = 0,            /* Laenge 0: nichts abzuholen */
    BCM_RX_CREDIT,              /* nur Kopf, aktualisiert das Sendefenster */
    BCM_RX_CONTROL,             /* Antwort auf die laufende Anfrage */
    BCM_RX_EVENT,
    BCM_RX_EMPTY,               /* Ereigniskanal ohne Inhalt, ignorieren */
    BCM_RX_DATA
} bcm_rx_kind_t;

/* Zustand der Verbindung zum Chip. Mit {0} beginnen. */
typedef struct {
    uint8_t  tx_seq;            /* Nummer des naechsten Senderahmens */
    uint8_t  tx_max;            /* vom Chip gemeldete Grenze; tx_seq == tx_max sperrt */
    uint16_t reqid;             /* Nummer der letzten Anfrage */
    uint8_t  pending;           /* 1 = Antwort steht aus */
} bcm_link_t;

typedef struct {
    uint32_t       cmd;
    uint8_t        ifidx;       /* 0..15 */
    uint8_t        set;         /* 1 = SET, 0 = GET */
    const char    *name;        /* Variablenname oder NULL */
    const uint8_t *data;        /* Daten oder NULL; bei GET bestimmt data_len die Antwortgroesse */
    uint32_t       data_len;
} bcm_request_t;

typedef struct {
    bcm_rx_kind_t  kind;
    const uint8_t *data;        /* zeigt in den uebergebenen Rahmen */
    uint16_t       data_len;
    /* CONTROL */
    uint32_t       cmd;
    uint32_t       status;      /* 0 = ok */
    /* EVENT */
    uint32_t       event;
    uint32_t       event_status;
    uint32_t       event_reason;
    uint16_t       event_flags;
    uint32_t       event_len;   /* Angabe des Chips; nicht pruefbar, data_len gilt */
    uint8_t        addr[6];
} bcm_rx_t;

/* Baut eine Steueranfrage und setzt reqid/pending. Rueckgabe: Rahmenlaenge oder Fehler. */
int bcm_build_control(bcm_link_t *l, const bcm_request_t *r, uint8_t *out, size_t cap);

/* Baut einen Datenrahmen um einen Ethernet-Rahmen. Rueckgabe: Rahmenlaenge oder Fehler. */
int bcm_build_data(bcm_link_t *l, const uint8_t *eth, uint16_t len, uint8_t *out, size_t cap);

/* Wertet die ersten 4 Byte aus. Rueckgabe: 0 = nichts da, > 0 = Rahmenlaenge, < 0 = Fehler. */
int bcm_rx_length(const uint8_t first4[4], size_t cap);

/* Zerlegt einen vollstaendigen Rahmen (len aus bcm_rx_length). Rueckgabe: bcm_rx_kind_t oder Fehler. */
int bcm_rx_parse(bcm_link_t *l, const uint8_t *f, size_t len, bcm_rx_t *out);

/* Setzt ein Ereignis in der Maske fuer die Variable "event_msgs". 0 oder BCM_E_ARG. */
int bcm_event_mask_set(uint8_t mask[BCM_EVENT_MASK_LEN], uint32_t event);

#endif
