/*
 * MESS-STUB, KEIN PRODUKTIONSCODE. Port-Funktionen für den SSD1306-Treiber ohne Hardware.
 * Keine Pins, keine Bus-Annahmen. Die echte Port-Schicht (oled_port.h) bleibt offen,
 * bis der Schaltplan vorliegt.
 */
#include "oled_port.h"

void oled_port_start(void) {}
void oled_port_command(uint8_t byte) { (void)byte; }
void oled_port_data(const uint8_t *data, size_t len) { (void)data; (void)len; }
void oled_port_delay_ms(uint32_t ms) { (void)ms; }
