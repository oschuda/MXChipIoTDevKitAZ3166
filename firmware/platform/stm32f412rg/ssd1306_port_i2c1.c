/*
 * SSD1306-Port über I2C1 (PB8/PB9), reines C auf Registerebene, ohne HAL, ohne Interrupts.
 *
 * Status: NICHT IM RELEASE-PFAD. Nicht in CMake eingebunden. Nicht hardwaregeprüft.
 *
 * Belege (Bildprüfung und Datenblatt, siehe docs/hardware.md, Abschnitt 7):
 * - Schaltplan EVK3166MS Blatt 2: D0 an PB8/I2C1_SCL, D1 an PB9/I2C1_SDA, RESET am MCU-Reset.
 * - SSD1306 Rev 1.1, Tabelle 7-1: BS0=0, BS1=1, BS2=0 ist der I2C-Modus.
 * - SSD1306 Abschnitt 8.1.5: 7-Bit-Adresse 0111100 (0x3C) bei SA0 = 0 (SA0 = D/C# an GND).
 *
 * Protokoll: Jede Übertragung beginnt mit einem Steuerbyte. 0x00 für Kommando, 0x40 für Daten.
 */
#include "ssd1306_port.h"
#include "i2c1_poll.h"

#define SSD1306_I2C_ADDR7   0x3Cu
#define SSD1306_CTRL_CMD    0x00u
#define SSD1306_CTRL_DATA   0x40u

/* SysTick-Statusregister (ARMv7-M). COUNTFLAG wird bei jedem Lesen gelöscht. */
#define SYST_CSR            (*(volatile uint32_t *)0xE000E010UL)
#define SYST_CSR_COUNTFLAG  (1UL << 16)
#define SSD1306_MS_POLL_MAX 200000u

/* Letzter Rückgabewert des Busses (0 = OK). Zur Diagnose, ohne Ausgabe. */
static volatile int g_ssd1306_i2c_last_rc = 0;

void ssd1306_port_reset(void)
{
    /* Kein eigener RST-GPIO: RES# liegt am MCU-Reset (Schaltplan Blatt 2).
     * Diese Funktion bringt nur den Bus in Betrieb. */
    g_ssd1306_i2c_last_rc = i2c1_poll_init(I2C1_POLL_SPEED_100K);
}

void ssd1306_port_write_command(uint8_t byte)
{
    uint8_t ctrl = SSD1306_CTRL_CMD;
    g_ssd1306_i2c_last_rc = i2c1_poll_write(SSD1306_I2C_ADDR7, &ctrl, 1u, &byte, 1u);
}

void ssd1306_port_write_data(const uint8_t *buffer, size_t size)
{
    uint8_t ctrl = SSD1306_CTRL_DATA;
    if (size == 0u) {
        return;
    }
    g_ssd1306_i2c_last_rc = i2c1_poll_write(SSD1306_I2C_ADDR7, &ctrl, 1u, buffer, size);
}

void ssd1306_port_delay_ms(uint32_t ms)
{
    /* Setzt voraus, dass SysTick läuft (clock_init im Start). Jeder Durchlauf wartet auf einen
     * Überlauf-Flag von 1 ms. Die Schleife ist begrenzt, damit sie bei fehlendem SysTick nicht hängt. */
    while (ms > 0u) {
        uint32_t n = 0u;
        while ((SYST_CSR & SYST_CSR_COUNTFLAG) == 0u) {
            if (++n > SSD1306_MS_POLL_MAX) {
                return;
            }
        }
        --ms;
    }
}
