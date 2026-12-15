#include "core/log.h"

namespace core {
namespace log {

namespace {

SinkFn g_sink = nullptr;
uint32_t g_dropped = 0;

void put(char c)
{
    if (g_sink == nullptr || !g_sink(c)) {
        ++g_dropped;
    }
}

}  // namespace

void init(SinkFn sink)
{
    g_sink = sink;
}

void write(const char *text)
{
    if (text == nullptr) {
        return;
    }
    while (*text != '\0') {
        put(*text);
        ++text;
    }
}

void write_uint(uint32_t value)
{
    /* Höchstens 10 Ziffern für uint32_t */
    char buffer[10];
    uint32_t count = 0;
    do {
        buffer[count] = static_cast<char>('0' + (value % 10u));
        value /= 10u;
        ++count;
    } while (value != 0u);

    while (count > 0u) {
        --count;
        put(buffer[count]);
    }
}

void write_hex32(uint32_t value)
{
    static const char kDigits[] = "0123456789ABCDEF";
    for (int shift = 28; shift >= 0; shift -= 4) {
        put(kDigits[(value >> shift) & 0xFu]);
    }
}

void line(const char *text)
{
    write(text);
    put('\r');
    put('\n');
}

uint32_t dropped_chars()
{
    return g_dropped;
}

}  // namespace log
}  // namespace core
