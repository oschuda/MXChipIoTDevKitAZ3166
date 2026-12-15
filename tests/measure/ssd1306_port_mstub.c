/*
 * MESS-STUB, KEIN PRODUKTIONSCODE. Port-Funktionen für den SSD1306-Treiber ohne Hardware.
 * Keine Pins, keine Bus-Annahmen. Die echte Port-Schicht (ssd1306_port.h) bleibt offen,
 * bis der Schaltplan vorliegt.
 */
#include "ssd1306_port.h"

void ssd1306_port_reset(void) {}
void ssd1306_port_write_command(uint8_t byte) { (void)byte; }
void ssd1306_port_write_data(const uint8_t *buffer, size_t size) { (void)buffer; (void)size; }
void ssd1306_port_delay_ms(uint32_t ms) { (void)ms; }
