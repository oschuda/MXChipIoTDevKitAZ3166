/* Hardware-Schnittstelle des SSD1306-Treibers (Bare-Metal, ohne STM32-HAL).
 * Die Funktionen werden vom Projekt implementiert. */
#ifndef SSD1306_PORT_H
#define SSD1306_PORT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void ssd1306_port_reset(void);                              /* Reset-Leitung inkl. Wartezeiten */
void ssd1306_port_write_command(uint8_t byte);              /* ein Kommandobyte */
void ssd1306_port_write_data(const uint8_t *buffer, size_t size); /* Datenblock (Framebuffer) */
void ssd1306_port_delay_ms(uint32_t ms);                    /* Wartezeit */

#ifdef __cplusplus
}
#endif

#endif
