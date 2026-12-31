/*
 * oled.c - siehe oled.h. Befehle nach dem Datenblatt SSD1306 Rev 1.1, Tabelle 9-1.
 */
#include "oled.h"

#include <string.h>

#include "oled_port.h"

static const uint8_t FONT[95][5] = {
#include "oled_font.inc"
};

static uint8_t g_off;                           /* 1 = mit oled_power ausgeschaltet */
static uint8_t g_px[OLED_ROWS][OLED_WIDTH];     /* ein Byte sind 8 Pixel untereinander, Bit 0 oben: Aufbau wie im Display */

void oled_clear(void)
{
    memset(g_px, 0, sizeof g_px);
}

void oled_text(uint8_t row, const char *s)
{
    uint32_t i;

    if (row >= OLED_ROWS) {
        return;
    }
    for (i = 0u; i < OLED_COLS && s[i] >= ' ' && s[i] <= '~'; i++) {
        memcpy(&g_px[row][6u * i], FONT[s[i] - ' '], 5u);
        g_px[row][6u * i + 5u] = 0u;
    }
}

void oled_show(void)
{
    uint8_t row;

    for (row = 0u; row < OLED_ROWS; row++) {
        oled_port_command((uint8_t)(0xB0u + row));      /* Zeile, danach Spalte 0: ein verlorenes Byte verschiebt so nur eine Zeile */
        oled_port_command(0x00u);
        oled_port_command(0x10u);
        oled_port_data(g_px[row], OLED_WIDTH);
    }
}

void oled_power(int on)
{
    if (g_off == (on == 0)) {
        return;
    }
    g_off = on == 0;
    oled_port_command(on ? 0xAFu : 0xAEu);
}

void oled_init(void)
{
    static const uint8_t setup[] = {
        0xAE,                                   /* aus */
        0x20, 0x02,                             /* zeilenweise adressieren */
        0xA1, 0xC8,                             /* Einbaulage: links und rechts sowie oben und unten getauscht */
        0x40, 0xD3, 0x00,                       /* Bild beginnt oben, kein Versatz */
        0xA8, 0x3F, 0xDA, 0x12,                 /* 64 Zeilen und ihre Verdrahtung */
        0xA4, 0xA6,                             /* Bildpuffer zeigen, 1 = hell */
        0x81, 0xFF,                             /* Kontrast */
        0xD5, 0xF0, 0xD9, 0x22, 0xDB, 0x20,     /* Bildtakt, Vorladung, Sperrspannung */
        0x8D, 0x14,                             /* Spannungswandler ein */
    };
    uint32_t i;

    oled_port_start();
    oled_port_delay_ms(100u);
    for (i = 0u; i < sizeof setup; i++) {
        oled_port_command(setup[i]);
    }
    oled_clear();
    oled_show();                                /* erst leeren, dann einschalten: kein Flimmern */
    oled_port_command(0xAFu);
    g_off = 0u;
}
