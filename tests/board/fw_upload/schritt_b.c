/*
 * schritt_b.c - Schritt B aus PLAN.md: Chip-Firmware einmal ins RAM des BCM43362 laden, zweimal zuruecklesen.
 *
 * GESPERRT bis zur ausdruecklichen Freigabe fuer Lizenz und SWD. Laeuft nur im RAM des STM32F412.
 * Die Firmware ist hier NICHT enthalten. Sie wird getrennt nach __blob geladen. Enthalten ist nur ihr SHA-256.
 * Ausgegeben werden Adressen, Anzahlen und Pruefsummen, nie der Inhalt der Firmware.
 * Der ARM-Kern des Chips bleibt im Reset. Der erste Fehler beendet den Test, keine Wiederholung.
 * Auf dem Host laeuft derselbe Ablauf mit Zufallsbytes gegen den simulierten Chip (tests/host/test_schritt_b.c).
 */
#define BUFW      512u           /* 2048 Byte */
#define FW_LEN    213732u
#ifdef SCHRITT_B_HOST
#include "schritt_a_host.h"
static uint32_t g_blob[FW_LEN / 4u];
static uint8_t  g_want[32];
#else
#include "../common/sdio_hw.h"
extern uint32_t __blob[];
#define g_blob __blob
static const uint8_t g_want[32] = {
    0xbd, 0xda, 0x2a, 0xd3, 0x34, 0x08, 0x1d, 0x53, 0x94, 0xbb, 0x7a, 0x3c, 0x8b, 0x73, 0x1e, 0xb7,
    0xcf, 0xad, 0x73, 0xa0, 0xf5, 0xc8, 0x9c, 0xd4, 0xf4, 0x63, 0xff, 0xd9, 0x50, 0x22, 0xb5, 0x1f
};
#endif
#include "../common/sdio_card.h"
#include "ablauf.h"
#include "fw_ram.h"

/* --- Ablauf --- */

static void run(void)
{
    uint32_t rc, id = 0, stage = 0, us = 0, v = 0;
    sha_t    s;
    int      ok;

    g_uploads = 0u;
#ifndef SCHRITT_B_HOST
    uint32_t *p, sum = 0;

    for (p = __image_start; p < __image_end; p++) sum += *p;
    ps("\r\n=== Schritt B AZ3166, RAM-Programm, Firmware-Upload ohne Start\r\n");
    kx("  Abbildsumme=", sum, 8); kv(" Byte=", (uint32_t)((char *)__image_end - (char *)__image_start)); nl();
#endif
    ps("[1] Firmware im RAM des STM32\r\n");
    sha_begin(&s);
    sha_add(&s, (const uint8_t *)g_blob, FW_LEN);
    ok = sha_is(&s, g_want);
    check("213732 Byte, Pruefsumme wie erwartet", ok);
    if (!ok) return;                            /* der Chip bleibt im Reset */

    ps("[2] Anlauf\r\n");
    sdio_pins(1);
    host_on();
    rc = bring_up(1, &id, &stage, &us);
    kx("  rc=", rc, 8); kv(" Schritt ", stage); kx(" Kennung=", id, 8); nl();
    ok = rc == 0u && (id & 0xFFFFu) == 43362u;
    check("Chip antwortet, Kennung 43362", ok);
    if (!ok) return;
    rc = cmd52(0, 0u, 7u, 0, &v);
    if (!rc) rc = cmd52(1, 0u, 7u, (v & ~3u) | 2u, 0);
    clk(0u, 1);
    if (!rc) rc = sb_rd(0x18000000u, &v);
    ok = rc == 0u && v == id;
    check("8 MHz, 4 Bit", ok);
    if (!ok) return;

    ps("[3] Kerne (IOCTL/RESET)\r\n");
    ok = cores_are("nach Reset", 0u, 1u, 0u, 1u);
    check("beide Kerne im Reset", ok);
    if (!ok) return;
    rc = core_stop(ARM_CORE);
    if (!rc) rc = core_start(RAM_CORE);
    ok = cores_are("vor Upload", 3u, 1u, 1u, 0u) && rc == 0u;
    check("ARM angehalten, RAM-Kern laeuft", ok);
    if (!ok) return;

    ps("[4] Takt und Vorbelegung\r\n");         /* Variante 1: ab hier ohne Taktanforderung, wie im Treiber */
    rc = alp_off();
    wait_us(10000);
    v = rd1(1u, CSR);
    kx("  Anforderung zurueckgenommen: rc=", rc, 8); kx(" CSR=", v, 8); nl();
    ok = rc == 0u && v == 0x40u && prefill();
    check("Testmuster im ganzen Chip-RAM", ok);
    if (!ok) return;

    ps("[5] Upload\r\n");
    ok = upload();
    check("106 Uebertragungen ohne Busfehler", ok);
    if (!ok) return;

    ps("[6] Erstes Zuruecklesen\r\n");
    ok = verify();
    check("alle Byte und Pruefsumme richtig", ok);
    if (!ok) return;
    wait_us(1000000);
    ps("[7] Zweites Zuruecklesen nach 1 s\r\n");
    ok = verify();
    check("alle Byte und Pruefsumme richtig", ok);
    if (!ok) return;

    ps("[8] Abschluss\r\n");
    check("Chip-RAM hinter der Firmware unveraendert", tail_ok());
    check("ARM nie gestartet, RAM-Kern laeuft", cores_are("am Ende", 3u, 1u, 1u, 0u));
}

#ifndef SCHRITT_B_HOST
#include "../common/sdio_start.h"
#endif
