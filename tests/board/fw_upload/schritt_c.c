/*
 * schritt_c.c - Schritt C aus PLAN.md: Firmware des BCM43362 starten, bis sie sich bereit meldet.
 *
 * GESPERRT bis zur ausdruecklichen Freigabe fuer Lizenz und SWD. Laeuft nur im RAM des STM32F412.
 * Firmware und NVRAM sind hier NICHT enthalten. Beide werden getrennt geladen. Enthalten sind nur Laenge und SHA-256.
 * Ende bei der Bereitschaft: keine Anfrage an die Firmware, kein Schreiben auf Funktion 2, kein Funk eingeschaltet,
 * kein Join, keine Zugangsdaten. Der erste Fehler beendet den Test, keine Wiederholung. Danach PA9 low.
 * Reihenfolge, Registerwerte und Fristen wie k_boot in firmware/drivers/bcm43362/bcm_drv.c.
 * Auf dem Host laeuft derselbe Ablauf mit Zufallsbytes gegen den simulierten Chip (tests/host/test_schritt_c.c).
 */
#define BUFW      512u           /* 2048 Byte */
#define FW_LEN    213732u
#define NV_LEN    1066u
#ifdef SCHRITT_C_HOST
#include "schritt_a_host.h"
static uint32_t g_blob[FW_LEN / 4u];
static uint32_t g_nv[(NV_LEN + 3u) / 4u];
static uint8_t  g_want[32], g_want_nv[32];
#else
#define FAULT_CHIP_OFF
#include "../common/sdio_hw.h"
extern uint32_t __blob[], __nvram[];
#define g_blob __blob
#define g_nv   __nvram
static const uint8_t g_want[32] = {
    0xbd, 0xda, 0x2a, 0xd3, 0x34, 0x08, 0x1d, 0x53, 0x94, 0xbb, 0x7a, 0x3c, 0x8b, 0x73, 0x1e, 0xb7,
    0xcf, 0xad, 0x73, 0xa0, 0xf5, 0xc8, 0x9c, 0xd4, 0xf4, 0x63, 0xff, 0xd9, 0x50, 0x22, 0xb5, 0x1f
};
static const uint8_t g_want_nv[32] = {
    0xe2, 0xfc, 0xa9, 0xd5, 0x49, 0x00, 0xc3, 0x50, 0x42, 0x01, 0x03, 0x64, 0xd9, 0x87, 0x99, 0x1f,
    0xbb, 0x37, 0x79, 0x4c, 0xe6, 0x8d, 0xc6, 0x93, 0x48, 0xf2, 0x94, 0x6f, 0x27, 0xd8, 0x4f, 0xe4
};
#endif
#include "../common/sdio_card.h"
#include "ablauf.h"
#include "fw_ram.h"

#define NV_SIZE   ((NV_LEN + 63u) & ~63u)
#define NV_ADDR   (CHIP_RAM - 4u - NV_SIZE)
#define NV_TOKEN  (~(NV_SIZE / 4u) << 16 | NV_SIZE / 4u)
#define FRAME_MAX 1534u
#define INTSTATUS 0x18002020u

/* --- NVRAM --- */

static uint32_t nv_word(uint32_t i)             /* Wort i des NVRAM, hinter dem Ende Nullen */
{
    const uint8_t *p = (const uint8_t *)g_nv;
    uint32_t       v = 0, k;

    for (k = 0; k < 4u; k++) if (4u * i + k < NV_LEN) v |= (uint32_t)p[4u * i + k] << (8u * k);
    return v;
}
static int nvram(void)
{
    uint32_t o, n, i, v, w, rc, bad = 0;

    for (w = 1; w < 2u; w--) {                  /* erst schreiben (1), dann zuruecklesen (0) */
        for (o = 0; o < NV_SIZE; o += n) {
            n = piece(NV_SIZE - o, 1024u);
            for (i = 0; i < n / 4u; i++) { v = nv_word(o / 4u + i); if (w) g_a[i] = v; else g_b[i] = ~v; }
            rc = window(NV_ADDR + o);
            if (!rc) rc = cmd53((int)w, 1u, (NV_ADDR + o) & 0x7FFFu, w ? g_a : g_b, n, 1, 0);
            if (rc) return report(w ? "NVRAM schreiben" : "NVRAM lesen", NV_ADDR + o, o / 1024u + 1u, rc);
            for (i = 0; !w && i < n / 4u; i++) bad += g_b[i] != nv_word(o / 4u + i);
        }
    }
    rc = sb_wr(CHIP_RAM - 4u, NV_TOKEN);
    if (!rc) rc = sb_rd(CHIP_RAM - 4u, &v);
    if (rc) return report("Laengenwort", CHIP_RAM - 4u, 0u, rc);
    kx("  NVRAM ab ", NV_ADDR, 5); kv(", Byte ", NV_SIZE); kv(", falsche Worte ", bad); kx(", Laengenwort ", v, 8); nl();
    return bad == 0u && v == NV_TOKEN;
}

/* --- Start --- */

/* Wie OP_CORE_UP im Treiber: nur Takt- und Resetbit zaehlen, weitere Bits darf die Firmware setzen. */
static int arm_runs(const char *n)
{
    uint32_t v[3] = { 0, 0, 0 }, rc;

    rc = sb_rd(ARM_CORE + 0x408u, &v[0]);
    if (!rc) rc = sb_rd(ARM_CORE + 0x800u, &v[1]);
    if (!rc) rc = sb_rd(RAM_CORE + 0x800u, &v[2]);
    ps("  Kerne "); ps(n); kx(": rc=", rc, 8); kx(" ARM IOCTL=", v[0], 8); kx(" RESET=", v[1], 8); kx(" RAM RESET=", v[2], 8); nl();
    return rc == 0u && (v[0] & 3u) == 1u && !(v[1] & 1u) && !(v[2] & 1u);
}

/* Wartet auf ein Bit. Anders als bei wait_bit() ist schon ein einzelner Busfehler ein Fehler. */
static int wait_flag(const char *n, uint32_t fn, uint32_t addr, uint32_t mask, uint32_t limit_us)
{
    uint32_t t = CYCCNT, v = 0, rc, us;

    do {
        rc = cmd52(0, fn, addr, 0, &v);
        us = us_since(t);
        if (rc == 0u && !(v & mask)) wait_us(100);
    } while (rc == 0u && !(v & mask) && us < limit_us);
    ps("  "); ps(n); kx(": rc=", rc, 8); kx(" Wert=", v, 2); kv(" us=", us); nl();
    return rc == 0u && (v & mask) != 0u;
}

/* Nur Anzeige: Die Firmware ersetzt das Laengenwort am RAM-Ende durch eine Adresse. Dort stehen Statusbits. */
static void show_state(void)
{
    uint32_t a = 0, f = 0, st = 0, rc;

    rc = sb_rd(CHIP_RAM - 4u, &a);
    if (!rc) rc = sb_rd(INTSTATUS, &st);
    kx("  Zustand: rc=", rc, 8); kx(" RAM-Ende=", a, 8); kx(" INTSTATUS=", st, 8); nl();
    if (rc || a == NV_TOKEN || a == 0u || (a & 3u) || a >= CHIP_RAM - 4u) { ps("  HINWEIS keine Statusadresse der Firmware\r\n"); return; }
    rc = sb_rd(a, &f);
    kx("  HINWEIS Firmware-Status: rc=", rc, 8); kx(" Wert=", f, 8);
    ps(!rc && (f & 0x600u) ? " ABSTURZ GEMELDET" : " kein Absturz gemeldet"); nl();
}

/* Wartet hoechstens 1 s auf den ersten Rahmen. Nur Kopfdaten ausgeben. 0 = Busfehler oder ungueltiger Rahmen. */
static int first_frame(void)
{
    const uint8_t *h = (const uint8_t *)g_b;
    uint32_t       t = CYCCNT, st, mail, rc, n, m, len;

    do {
        rc = sb_rd(INTSTATUS, &st);
        if (!rc && st) rc = sb_wr(INTSTATUS, st);
        if (!rc && (st & 0x80u)) {
            rc = sb_rd(0x1800204Cu, &mail);
            if (!rc) rc = sb_wr(0x18002040u, 2u);
            kx("  MELDUNG der Firmware: INTSTATUS=", st, 8); kx(" Daten=", mail, 8); nl();
        }
        if (rc) return report("Lesen der Meldung", INTSTATUS & 0xFFFFFu, 0u, rc);
        rc = cmd53(0, 2u, 0u, g_b, 4u, 0, 0);
        if (rc) return report("Lesen von Funktion 2", 0u, 1u, rc);
        n = (uint32_t)h[0] | (uint32_t)h[1] << 8;
        m = (uint32_t)h[2] | (uint32_t)h[3] << 8;
        if (n | m) {
            if ((n ^ m) != 0xFFFFu || n < 12u || n > FRAME_MAX) { kx("  Rahmenkopf ungueltig: ", n, 4); kx(" / ", m, 4); nl(); return 0; }
            for (len = 4u; len < n - 4u && len < 64u; len <<= 1) { }
            if (n - 4u > 64u) len = (n - 4u + 63u) & ~63u;
            rc = cmd53(0, 2u, 0u, g_b + 1, len, len >= 64u, 0);
            if (rc) return report("Lesen von Funktion 2", 0u, 2u, rc);
            kv("  ERSTER RAHMEN: us=", us_since(t)); kv(" Laenge=", n); kv(" Nummer=", h[4]); kv(" Kanal=", h[5] & 15u);
            kv(" Guthaben bis ", h[9]); nl();
            return 1;
        }
        wait_us(10000);
    } while (us_since(t) < 1000000u);
    ps("  KEIN RAHMEN innerhalb von 1 s\r\n");
    return 1;
}

/* --- Ablauf --- */

static int hash_ok(const uint32_t *p, uint32_t len, const uint8_t *want)
{
    sha_t s;

    sha_begin(&s);
    sha_add(&s, (const uint8_t *)p, len);
    return sha_is(&s, want);
}

static void run(void)
{
    static const uint16_t k_f0[][2] = { { 0x010, 64 }, { 0x011, 0 }, { 0x210, 64 }, { 0x211, 0 }, { 0x004, 7 } };
    uint32_t rc, id = 0, stage = 0, us = 0, v = 0, i;
    int      ok;

    g_uploads = 0u;
#ifndef SCHRITT_C_HOST
    uint32_t *p, sum = 0;

    for (p = __image_start; p < __image_end; p++) sum += *p;
    ps("\r\n=== Schritt C AZ3166, RAM-Programm, Start der Chip-Firmware ohne Join\r\n");
    kx("  Abbildsumme=", sum, 8); kv(" Byte=", (uint32_t)((char *)__image_end - (char *)__image_start)); nl();
#endif
    ps("[1] Firmware und NVRAM im RAM des STM32\r\n");
    ok = hash_ok(g_blob, FW_LEN, g_want);
    check("Firmware, Pruefsumme wie erwartet", ok);
    if (!ok) return;                            /* der Chip bleibt im Reset */
    ok = hash_ok(g_nv, NV_LEN, g_want_nv);
    check("NVRAM, Pruefsumme wie erwartet", ok);
    if (!ok) return;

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
    for (i = 0; !rc && i < sizeof k_f0 / sizeof k_f0[0]; i++) rc = cmd52(1, 0u, k_f0[i][0], k_f0[i][1], 0);
    if (!rc) rc = alp_off();
    if (!rc) rc = cmd52(1, 1u, 0x1000Fu, 0u, 0);
    if (!rc) rc = sb_rd(0x18000000u, &v);
    ok = rc == 0u && v == id;
    check("8 MHz, 4 Bit, Grundeinstellung", ok);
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

    ps("[4] Upload\r\n");
    ok = upload() && verify();
    check("Firmware geladen und zurueckgelesen", ok);
    if (!ok) return;
    ok = nvram();
    check("NVRAM und Laengenwort geladen und zurueckgelesen", ok);
    if (!ok) return;
    wait_us(10000);

    ps("[5] Start des ARM-Kerns\r\n");
    rc = core_start(ARM_CORE);
    ok = arm_runs("nach Start") && rc == 0u;
    check("ARM-Kern laeuft", ok);
    if (!ok) return;

    ps("[6] Bereitschaft\r\n");
    ok = cmd52(1, 0u, 2u, 6u, 0) == 0u && wait_flag("Funktion 2", 0u, 3u, 4u, 3000000u);
    check("Funktion 2 bereit", ok);
    if (!ok) { show_state(); return; }
    ok = cmd52(1, 1u, CSR, 0x12u, 0) == 0u && wait_flag("schneller Takt", 1u, CSR, 0x80u, 2000000u);
    check("schneller Takt bereit", ok);
    if (!ok) { show_state(); return; }
    rc = sb_wr(0x18002024u, 0xF0u);
    if (!rc) rc = window(0x18002034u);
    if (!rc) rc = cmd52(1, 1u, 0x2034u, 2u, 0);
    if (!rc) rc = cmd52(1, 1u, 0x10008u, 8u, 0);
    ok = rc == 0u && first_frame();
    check("Funktion 2 lesbar", ok);
    show_state();
    if (!ok) return;

    ps("[7] Abschluss\r\n");
    check("ARM- und RAM-Kern laufen", arm_runs("am Ende"));
    ps("  Anfragen an die Firmware: 0, kein Join, Chip wird abgeschaltet\r\n");
}

#ifndef SCHRITT_C_HOST
#include "../common/sdio_start.h"
#endif
