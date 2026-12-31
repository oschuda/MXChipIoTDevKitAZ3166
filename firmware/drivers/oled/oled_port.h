/* oled_port.h - Verbindung zum Display, vom Projekt umgesetzt (platform/stm32f412rg/oled_port_i2c1.c). */
#ifndef OLED_PORT_H
#define OLED_PORT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void oled_port_start(void);                                 /* Bus in Betrieb nehmen */
void oled_port_command(uint8_t byte);                       /* ein Befehlsbyte */
void oled_port_data(const uint8_t *data, size_t len);       /* Bildpunkte */
void oled_port_delay_ms(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif
