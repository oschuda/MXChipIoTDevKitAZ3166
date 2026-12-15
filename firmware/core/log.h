/*
 * Logging-Schnittstelle (Core, plattformunabhängig).
 *
 * Eigene Umsetzung. Kein Heap, keine Formatierung mit printf, feste Puffer.
 * Zeichen, die der Sink nicht annimmt, werden gezählt (kein stiller Verlust).
 */

#pragma once

#include <stdint.h>

namespace core {
namespace log {

/* Sink: gibt true zurück, wenn das Zeichen angenommen wurde. */
using SinkFn = bool (*)(char c);

void init(SinkFn sink);

/* Text ohne Zeilenumbruch */
void write(const char *text);

/* Dezimale Ausgabe einer 32-Bit-Zahl */
void write_uint(uint32_t value);

/* Hexadezimale Ausgabe einer 32-Bit-Zahl, achtstellig mit führenden Nullen, ohne Präfix */
void write_hex32(uint32_t value);

/* Text mit CRLF-Zeilenende */
void line(const char *text);

/* Anzahl der Zeichen, die nicht ausgegeben werden konnten */
uint32_t dropped_chars();

}  // namespace log
}  // namespace core
