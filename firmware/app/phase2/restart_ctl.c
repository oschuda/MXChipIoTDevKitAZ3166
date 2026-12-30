/* restart_ctl.c - siehe restart_ctl.h */
#include <string.h>
#include "restart_ctl.h"

static restart_rc_t take(restart_ctl_t *r, uint32_t uptime_s, int valid, restart_src_t src)
{
    restart_rc_t rc = !r->on || r->src != RS_NONE || !valid ? RS_BAD : uptime_s < RS_LOCK_S ? RS_LOCKED : RS_OK;

    if (rc == RS_OK) {
        r->src = (uint8_t)src;
    } else {
        r->rejected++;
    }
    return rc;
}

uint32_t restart_code(const restart_ctl_t *r) { return r->on && r->src == RS_NONE ? r->code : 0u; }

restart_rc_t restart_modbus(restart_ctl_t *r, uint32_t uptime_s, uint32_t code)
{
    return take(r, uptime_s, code != 0u && code == r->code, RS_MODBUS);
}

restart_rc_t restart_mqtt(restart_ctl_t *r, uint32_t uptime_s, const uint8_t *data, uint32_t len)
{
    return take(r, uptime_s, len == 5u && memcmp(data, "RESET", 5u) == 0, RS_MQTT);
}

void restart_local(restart_ctl_t *r)
{
    if (r->src == RS_NONE) {
        r->src = RS_CONSOLE;
    }
}

const char *restart_src_name(uint32_t src)
{
    return src == RS_CONSOLE ? "Konsole" : src == RS_MQTT ? "MQTT" : src == RS_MODBUS ? "Modbus" : "?";
}

int restart_power_on(uint32_t flags, uint32_t marker)
{
    return (flags & 1u << 27) != 0u || ((flags & 0xFE000000u) == 1u << 26 && marker == (RS_MARK | RS_POWER));
}

const char *restart_cause(uint32_t flags, uint32_t marker)
{
    if (restart_power_on(flags, marker)) {
        return "Einschalten";
    }
    if ((flags & 1u << 25) != 0u) {
        return "Unterspannung";
    }
    if ((flags & (1u << 29 | 1u << 30)) != 0u) {
        return "Watchdog";
    }
    if ((flags & 1u << 31) != 0u) {
        return "Stromsparfehler";
    }
    if ((flags & 1u << 28) != 0u) {
        return marker == (RS_MARK | RS_CONSOLE) ? "Neustart ueber Konsole" : marker == (RS_MARK | RS_MQTT) ? "Neustart ueber MQTT" :
               marker == (RS_MARK | RS_MODBUS) ? "Neustart ueber Modbus" : "Software-Reset (z. B. nach dem Flashen)";
    }
    return (flags & 1u << 26) != 0u ? "Reset-Taste" : "unbekannt";
}
