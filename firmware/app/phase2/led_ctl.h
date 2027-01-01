/*
 * led_ctl.h - gemeinsamer Zustand der schaltbaren LEDs fuer MQTT und Modbus (C99, ohne Hardware).
 *
 * Es gibt genau einen Zustand, der letzte Befehl gilt, gleich woher er kommt. Ein/aus und Farbe sind getrennt: Eine neue
 * Farbe schaltet nicht ein, Ausschalten vergisst die Farbe nicht. Wann welche Farbe leuchtet, entscheidet die Gegenstelle.
 */
#ifndef LED_CTL_H
#define LED_CTL_H

#include <stdint.h>

typedef struct {
    uint8_t user;                             /* Benutzer-LED (gelb), 0 oder 1 */
    uint8_t rgb;                              /* RGB-LED, 0 oder 1 */
    uint8_t color[3];                         /* Rot, Gruen, Blau */
    uint8_t taken;                            /* 1 = gelbe LED wurde geschaltet: Sie zeigt bis zum Neustart nicht mehr Modbus an */
} led_ctl_t;

typedef enum { LED_IT_USER = 0, LED_IT_RGB, LED_IT_COLOR, LED_ITEMS } led_item_t;

#define LED_TEXT_MAX 12u                      /* "255,255,255" samt Nullbyte */

/* Beide aus, Farbe Weiss, gelbe LED noch nicht geschaltet */
void led_ctl_init(led_ctl_t *l);

/* Beide aus, die Farbe bleibt */
void led_ctl_off(led_ctl_t *l);

/* Bitmaske der Unterschiede (Bit = led_item_t) */
uint32_t led_ctl_diff(const led_ctl_t *a, const led_ctl_t *b);

/* Name in den MQTT-Topics: "user", "rgb", "farbe" */
const char *led_ctl_name(led_item_t it);

/* Befehl "ON", "OFF" oder "R,G,B" (je 0 bis 255, ohne Leerzeichen und fuehrende Nullen).
 * 0 = ausgefuehrt, -1 = Name oder Inhalt ungueltig, dann bleibt alles unveraendert. */
int led_ctl_command(led_ctl_t *l, const char *name, uint32_t name_len, const uint8_t *p, uint32_t len);

/* Zustand als Text wie im Befehl. Liefert die Laenge ohne Nullbyte. */
uint32_t led_ctl_text(const led_ctl_t *l, led_item_t it, char out[LED_TEXT_MAX]);

#endif
