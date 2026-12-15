/*
 * WHO_AM_I- und ACK-Testabbild (nur Lesen). NICHT PRODUKTION, NICHT IM RELEASE-PFAD.
 *
 * Zweck: Prüfen, ob OLED (0x3C) und Sensoren (HTS221 0x5F, LSM6DSL 0x6A, LIS2MDL 0x1E) auf I2C1 antworten,
 * und deren WHO_AM_I-Werte per Konsole (USART6, 115200 Bd) ausgeben.
 *
 * Es wird nur gelesen: Adressproben ohne Datenbyte und WHO_AM_I-Register lesen.
 * Keine Schreibzugriffe auf OLED oder Sensoren. LPS22HB, NAU88C10 und STSAFE-A100 werden nicht angesprochen.
 * Bus: I2C1 auf PB8/PB9, 100 kHz.
 *
 * Nicht in CMake. Nicht geflasht. Nur statisch gebaut.
 */

#include <stdint.h>

#include "board.h"
#include "core/log.h"

extern "C" {
#include "i2c1_poll.h"
#include "sensor_port_i2c1.h"
}

namespace {

void write_signed(int value)
{
    if (value < 0) {
        core::log::write("-");
        core::log::write_uint(static_cast<uint32_t>(-value));
    } else {
        core::log::write_uint(static_cast<uint32_t>(value));
    }
}

/* ACK-Probe einer Adresse ausgeben */
void report_probe(const char *name, uint8_t addr7)
{
    const int rc = i2c1_poll_probe(addr7);
    core::log::write("ACK ");
    core::log::write(name);
    core::log::write(" addr=0x");
    core::log::write_hex32(addr7);
    core::log::write(" rc=");
    write_signed(rc);
    core::log::line(rc == I2C1_POLL_OK ? " (ACK)" : " (kein ACK)");
}

/* WHO_AM_I-Ergebnis eines Sensors ausgeben */
void report_who(const char *name, uint8_t addr7, int rc, uint8_t id, uint8_t expected)
{
    core::log::write("WHO ");
    core::log::write(name);
    core::log::write(" addr=0x");
    core::log::write_hex32(addr7);
    core::log::write(" rc=");
    write_signed(rc);
    core::log::write(" id=0x");
    core::log::write_hex32(id);
    core::log::write(" erwartet=0x");
    core::log::write_hex32(expected);
    core::log::line(rc == I2C1_POLL_OK && id == expected ? " OK" : " ABWEICHUNG");
}

}  // namespace

int main()
{
    board::clock_init();
    board::uart_init();
    core::log::init(board::uart_putc);

    core::log::line("WHOAMI-TEST start (nur lesen, I2C1 100 kHz, PB8/PB9)");

    const int rc_init = sensor_port_i2c1_init();
    core::log::write("INIT rc=");
    write_signed(rc_init);
    core::log::line("");

    /* 1. ACK-Proben: OLED und Sensoren, Adresse ohne Datenbyte */
    report_probe("OLED", 0x3Cu);
    report_probe("HTS221", 0x5Fu);
    report_probe("LSM6DSL", 0x6Au);
    report_probe("LIS2MDL", 0x1Eu);

    /* 2. WHO_AM_I-Register lesen (über den Sensor-Port) */
    sensor_port_whoami_t who = {};
    const int who_ok = sensor_port_i2c1_whoami(&who);
    report_who("HTS221", 0x5Fu, who.rc_hts221, who.id_hts221, 0xBCu);
    report_who("LSM6DSL", 0x6Au, who.rc_lsm6dsl, who.id_lsm6dsl, 0x6Au);
    report_who("LIS2MDL", 0x1Eu, who.rc_lis2mdl, who.id_lis2mdl, 0x40u);

    core::log::write("SUMMARY whoami=");
    write_signed(who_ok);
    core::log::line(" (0 = alle drei IDs stimmen)");
    core::log::line("WHOAMI-TEST ende, Schleife");

    while (true) {
        /* Testende: keine weiteren Zugriffe */
    }
}
