/* test_restart_ctl.c - Neustart auf Anforderung (firmware/app/phase2/restart_ctl.c): Annahme und Startgrund. Kein Board. */
#include <stdio.h>
#include <string.h>
#include "restart_ctl.h"

static int g_fail, g_pass;
#define CHECK(c) do { if (c) g_pass++; else { if (g_fail++ < 40) printf("FAIL %s (Zeile %d)\n", #c, __LINE__); } } while (0)
#define RESET (const uint8_t *)"RESET"

static restart_ctl_t fresh(void) { restart_ctl_t r = { 1u, RS_NONE, 0x1234u, 0u }; return r; }

int main(void)
{
    static const struct { uint32_t flags, marker; const char *text; } c[] = {
        { 1u << 28 | 1u << 26, RS_MARK | RS_MQTT, "Neustart ueber MQTT" }, { 1u << 28 | 1u << 26, RS_MARK | RS_MODBUS, "Neustart ueber Modbus" },
        { 1u << 28, RS_MARK | RS_CONSOLE, "Neustart ueber Konsole" }, { 1u << 28, 0u, "Software-Reset (z. B. nach dem Flashen)" },
        { 1u << 28, RS_MARK, "Software-Reset (z. B. nach dem Flashen)" }, { 1u << 28, RS_MARK | 4u, "Software-Reset (z. B. nach dem Flashen)" },
        { 1u << 28, RS_MQTT, "Software-Reset (z. B. nach dem Flashen)" },
        /* veraltete Kennung: Der andere Grund gilt */
        { 1u << 25 | 1u << 26 | 1u << 27, RS_MARK | RS_MQTT, "Einschalten" }, { 1u << 27 | 1u << 28, RS_MARK | RS_MQTT, "Einschalten" },
        { 1u << 25 | 1u << 28, RS_MARK | RS_MQTT, "Unterspannung" }, { 1u << 29 | 1u << 28 | 1u << 26, RS_MARK | RS_MQTT, "Watchdog" },
        { 1u << 30 | 1u << 28, RS_MARK | RS_MQTT, "Watchdog" }, { 1u << 31 | 1u << 28, RS_MARK | RS_MQTT, "Stromsparfehler" },
        { 1u << 26, RS_MARK | RS_MQTT, "Reset-Taste" }, { 1u << 26, 0u, "Reset-Taste" }, { 1u << 26, RS_POWER, "Reset-Taste" },
        /* Reset ueber die Leitung kurz nach dem Einschalten (Programmieradapter) */
        { 1u << 26, RS_MARK | RS_POWER, "Einschalten" }, { 1u << 25 | 1u << 26, RS_MARK | RS_POWER, "Unterspannung" },
        { 1u << 29 | 1u << 26, RS_MARK | RS_POWER, "Watchdog" }, { 1u << 28 | 1u << 26, RS_MARK | RS_POWER, "Software-Reset (z. B. nach dem Flashen)" }, { 0u, RS_MARK | RS_MQTT, "unbekannt" }
    };
    restart_ctl_t r;
    uint32_t      i;

    for (i = 0; i < sizeof c / sizeof c[0]; i++) CHECK(strcmp(restart_cause(c[i].flags, c[i].marker), c[i].text) == 0);

    CHECK(restart_power_on(1u << 27, 0u) && restart_power_on(1u << 26, RS_MARK | RS_POWER) && !restart_power_on(1u << 26, 0u) && !restart_power_on(1u << 28 | 1u << 26, RS_MARK | RS_POWER));

    r = fresh(); r.on = 0u;                                    /* ausgeschaltet: nichts aus der Ferne, lokal schon */
    CHECK(restart_code(&r) == 0u && restart_modbus(&r, 100u, 0x1234u) == RS_BAD && restart_mqtt(&r, 100u, RESET, 5u) == RS_BAD && r.src == RS_NONE && r.rejected == 2u);
    restart_local(&r);
    CHECK(r.src == RS_CONSOLE);

    r = fresh();                                               /* Modbus: Fehlversuche aendern den Code nicht */
    CHECK(restart_code(&r) == 0x1234u);
    CHECK(restart_modbus(&r, 100u, 0u) == RS_BAD && restart_modbus(&r, 100u, 0x1235u) == RS_BAD && restart_modbus(&r, 100u, 0x3412u) == RS_BAD && r.rejected == 3u);
    CHECK(restart_code(&r) == 0x1234u && r.src == RS_NONE);
    CHECK(restart_modbus(&r, RS_LOCK_S - 1u, 0x1234u) == RS_LOCKED && restart_modbus(&r, 0u, 1u) == RS_BAD && r.src == RS_NONE && r.rejected == 5u);
    CHECK(restart_modbus(&r, RS_LOCK_S, 0x1234u) == RS_OK && r.src == RS_MODBUS && r.rejected == 5u);
    CHECK(restart_code(&r) == 0u && restart_modbus(&r, 100u, 0x1234u) == RS_BAD && restart_modbus(&r, 100u, 0u) == RS_BAD);     /* verbraucht */
    CHECK(restart_mqtt(&r, 100u, RESET, 5u) == RS_BAD && r.src == RS_MODBUS);                                                  /* die erste gewinnt */
    restart_local(&r);
    CHECK(r.src == RS_MODBUS);

    r = fresh(); r.code = 0u;                                  /* noch kein Code: 0 passt nie */
    CHECK(restart_modbus(&r, 100u, 0u) == RS_BAD && r.src == RS_NONE);

    r = fresh();                                               /* MQTT: genau RESET */
    CHECK(restart_mqtt(&r, 100u, (const uint8_t *)"reset", 5u) == RS_BAD && restart_mqtt(&r, 100u, (const uint8_t *)"RESET ", 6u) == RS_BAD &&
          restart_mqtt(&r, 100u, RESET, 4u) == RS_BAD && restart_mqtt(&r, 100u, RESET, 0u) == RS_BAD && r.rejected == 4u);
    CHECK(restart_mqtt(&r, RS_LOCK_S - 1u, RESET, 5u) == RS_LOCKED && r.src == RS_NONE);
    CHECK(restart_mqtt(&r, RS_LOCK_S, RESET, 5u) == RS_OK && r.src == RS_MQTT && restart_code(&r) == 0u);
    CHECK(strcmp(restart_src_name(RS_CONSOLE), "Konsole") == 0 && strcmp(restart_src_name(RS_MQTT), "MQTT") == 0 && strcmp(restart_src_name(RS_MODBUS), "Modbus") == 0);
    printf("test_restart_ctl: %d Pruefungen, %d Fehler\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
