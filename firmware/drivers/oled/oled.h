/*
 * oled.h - Text auf dem Display des Boards (SSD1306, 128 x 64 Pixel), eigene Fassung.
 *
 * Die Anzeige besteht aus 8 Zeilen zu 21 Zeichen. Geschrieben wird in einen Bildpuffer, erst oled_show() uebertraegt ihn.
 * Die Verbindung zum Display liegt in oled_port.h.
 */
#ifndef OLED_H
#define OLED_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OLED_WIDTH  128u
#define OLED_ROWS   8u
#define OLED_COLS   21u                         /* Zeichen je Zeile, 6 Pixel breit */

void oled_init(void);                           /* Display einrichten, leeren und einschalten */
void oled_clear(void);
void oled_text(uint8_t row, const char *s);     /* ab dem linken Rand; ab Zeichen 22 oder einem Zeichen ausserhalb von ASCII 32..126 ist Schluss */
void oled_show(void);
void oled_power(int on);                        /* Anzeige aus oder ein, der Inhalt bleibt. Ohne Aenderung kein Buszugriff */

#ifdef __cplusplus
}
#endif

#endif
