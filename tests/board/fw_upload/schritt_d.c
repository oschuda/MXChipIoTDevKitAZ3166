/*
 * schritt_d.c - Schritt D aus PLAN.md: erster Lauf des Treibers bcm_drv.c, nur Kontrollabfragen.
 *
 * GESPERRT bis zur ausdruecklichen Freigabe fuer Lizenz und SWD. Laeuft nur im RAM des STM32F412.
 * Firmware und NVRAM sind hier NICHT enthalten. Beide werden getrennt geladen. Enthalten sind nur Laenge und SHA-256.
 * Der Treiber laeuft unveraendert aus firmware/drivers/bcm43362, im Abfragemodus (cfg.probe): Start, dann drei
 * Lesebefehle (Version, MAC-Adresse, "Funk an?"). Kein Funk, kein Join, keine Zugangsdaten.
 * Zweite Sperre, unabhaengig vom Treiber: query_ok() laesst nur diese drei Lesebefehle auf den Bus.
 * Ein Start je Lauf, keine Wiederholung. Danach PA9 low.
 * Auf dem Host laeuft derselbe Ablauf mit Zufallsbytes gegen den simulierten Chip (tests/host/test_schritt_d.c).
 */
#define BUFW      512u           /* 2048 Byte */
#define FW_LEN    213732u
#define NV_LEN    1066u
#ifdef SCHRITT_D_HOST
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
#include "fw_start.h"

#include "../../../firmware/drivers/bcm43362/bcm_frame.c"
#define BCM_HOST_WPA2 0          /* Anmeldung im Chip, wie damals am Board geprueft */
#include "../../../firmware/drivers/bcm43362/bcm_drv.c"

#ifndef SCHRITT_D_HOST           /* Abbild ohne C-Bibliothek */
void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t       *a = d;
    const uint8_t *b = s;

    while (n-- != 0u) *a++ = *b++;
    return d;
}
void *memset(void *d, int c, size_t n)
{
    uint8_t *a = d;

    while (n-- != 0u) *a++ = (uint8_t)c;
    return d;
}
int memcmp(const void *x, const void *y, size_t n)
{
    const uint8_t *a = x, *b = y;

    for (; n != 0u; n--, a++, b++) if (*a != *b) return *a < *b ? -1 : 1;
    return 0;
}
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
#endif

#define QUERY_MAX 6u             /* drei Abfragen, jede hoechstens einmal wiederholt */

static bcm_drv_t g_d;
static uint32_t  g_ups;          /* Einschaltvorgaenge */
static uint32_t  g_bus_errs;     /* gescheiterte Buszugriffe */
static uint32_t  g_queries;      /* auf den Bus gelassene Abfragen */
static uint32_t  g_blocked;      /* von query_ok() abgewiesene Rahmen */
static uint32_t  g_ms, g_last;

static uint32_t now_ms(void)     /* laeuft ueber den Ueberlauf von CYCCNT hinweg */
{
    uint32_t n = (CYCCNT - g_last) / 16000u;

    g_ms += n;
    g_last += n * 16000u;
    return g_ms;
}

/* --- Bus fuer den Treiber --- */

static int str_is(const uint8_t *p, uint32_t room, const char *s)
{
    uint32_t i;

    for (i = 0; i < room; i++) {
        if (p[i] != (uint8_t)s[i]) return 0;
        if (s[i] == '\0') return 1;
    }
    return 0;
}
/* Prueft einen Rahmen fuer Funktion 2: Steuerkanal, Lesebefehl und einer der drei erlaubten. Liest nur buf. */
static int query_ok(const uint8_t *f, uint32_t len)
{
    uint32_t n, off, cmd_no, room;

    if (len < 28u) return 0;
    n = (uint32_t)f[0] | (uint32_t)f[1] << 8;
    off = f[7];
    if (n > len || off != 12u || n < off + 16u || (f[5] & 15u) != 0u) return 0;
    if (f[off + 8u] & 2u) return 0;             /* Schreibbefehl */
    cmd_no = (uint32_t)f[off] | (uint32_t)f[off + 1u] << 8 | (uint32_t)f[off + 2u] << 16 | (uint32_t)f[off + 3u] << 24;
    room = n - off - 16u;
    if (cmd_no == 162u) return 1;
    return cmd_no == 262u && (str_is(f + off + 16u, room, "ver") || str_is(f + off + 16u, room, "cur_etheraddr"));
}

static int bus_rc(uint32_t rc, int wr, uint32_t fn, uint32_t addr, uint32_t len)
{
    if (rc == 0u) return 0;
    if (g_bus_errs++ == 0u) {
        ps(wr ? "  Busfehler beim Schreiben: Funktion " : "  Busfehler beim Lesen: Funktion "); pd(fn);
        kx(" Adresse=", addr, 5); kv(" Byte ", len); kx(" rc=", rc, 8); nl();
    }
    return -1;
}
static int b_power(void *ctx, int on)
{
    (void)ctx;
    if (on) {
        if (g_ups != 0u) { ps("  zweiter Start abgelehnt\r\n"); return -1; }
        g_ups++;
        clk(DIV_400K, 0);
    } else if (g_d.uploads != 0u) {
        show_state();                           /* vor dem Abschalten, auch nach einem Fehler */
    }
    chip_reset(!on);
    return 0;
}
static int b_enumerate(void *ctx)               /* wartet, anders als im spaeteren Betrieb */
{
    uint32_t ms = 0, tries = 0, v = 0, rc;

    (void)ctx;
    rc = enumerate(1000u, &ms, &tries);
    kx("  Kartensuche rc=", rc, 8); kv(" ms=", ms); nl();
    if (!rc) rc = cmd52(0, 0u, 7u, 0, &v);
    if (!rc) rc = cmd52(1, 0u, 7u, (v & ~3u) | 2u, 0);
    if (!rc) clk(0u, 1);
    return bus_rc(rc, 0, 0u, 7u, 1u);
}
static int b_write(void *ctx, uint8_t fn, uint32_t addr, const uint8_t *buf, uint32_t len)
{
    (void)ctx;
    if (fn == 2u) {
        if (g_queries >= QUERY_MAX || !query_ok(buf, len)) {
            g_blocked++;
            ps("  GESPERRT: Rahmen ist keine erlaubte Abfrage\r\n");
            return -1;
        }
        g_queries++;
    }
    if (len == 1u) return bus_rc(cmd52(1, fn, addr, buf[0], 0), 1, fn, addr, 1u);
    if (len > sizeof g_a || (len & 3u)) return -1;
    memcpy(g_a, buf, len);                      /* der Treiber garantiert keine Ausrichtung auf 4 Byte */
    return bus_rc(cmd53(1, fn, addr, g_a, len, len >= 64u, 0), 1, fn, addr, len);
}
static int b_read(void *ctx, uint8_t fn, uint32_t addr, uint8_t *buf, uint32_t len)
{
    uint32_t v = 0;
    int      rc;

    (void)ctx;
    if (len == 1u) {
        rc = bus_rc(cmd52(0, fn, addr, 0, &v), 0, fn, addr, 1u);
        buf[0] = (uint8_t)v;
        return rc;
    }
    if (len > sizeof g_b || (len & 3u)) return -1;
    rc = bus_rc(cmd53(0, fn, addr, g_b, len, len >= 64u, 0), 0, fn, addr, len);
    if (rc == 0) memcpy(buf, g_b, len);
    return rc;
}
static int b_irq(void *ctx) { (void)ctx; return 0; }     /* keine Interrupts: der Treiber sieht alle 100 ms nach */

/* --- Ergebnisse --- */

static int show_version(void)
{
    uint32_t i;

    ps("  Version: ");
    for (i = 0; i + 1u < sizeof g_d.version && g_d.version[i] >= ' ' && g_d.version[i] <= '~'; i++) putch(g_d.version[i]);
    nl();
    return i >= 4u;
}
static uint32_t hex_of(uint8_t c)
{
    if (c >= '0' && c <= '9') return c - (uint32_t)'0';
    c |= 0x20u;
    return c >= 'a' && c <= 'f' ? c - (uint32_t)'a' + 10u : 99u;
}
/* 1 = MAC-Adresse gleich dem Eintrag im NVRAM, 0 = andere, -1 = kein Eintrag gefunden */
static int mac_is_nvram(void)
{
    const uint8_t *p = (const uint8_t *)g_nv;
    uint32_t       i, k;

    for (i = 0; i + 25u < NV_LEN; i++) {
        if ((i != 0u && p[i - 1u] != 0u) || memcmp(p + i, "macaddr=", 8u) != 0) continue;
        for (k = 0; k < 6u; k++) {
            if ((hex_of(p[i + 8u + 3u * k]) << 4 | hex_of(p[i + 9u + 3u * k])) != g_d.mac[k]) return 0;
        }
        return 1;
    }
    return -1;
}
/* Nur der Herstellerteil erscheint: Die volle Adresse waere eine Geraetekennung. */
static int show_mac(void)
{
    uint32_t i, any = 0;
    int      n = mac_is_nvram();

    ps("  MAC-Adresse: ");
    for (i = 0; i < 6u; i++) {
        any |= g_d.mac[i];
        if (i < 3u) px(g_d.mac[i], 2); else ps("**");
        if (i < 5u) putch(':');
    }
    ps(n > 0 ? ", gleich dem NVRAM-Eintrag" : (n == 0 ? ", anders als im NVRAM" : ", kein NVRAM-Eintrag")); nl();
    return any != 0u && (g_d.mac[0] & 1u) == 0u;
}

/* --- Ablauf --- */

static int hash_ok(const uint32_t *p, uint32_t len, const uint8_t *want)
{
    sha_t s;

    sha_begin(&s);
    sha_add(&s, (const uint8_t *)p, len);
    return sha_is(&s, want);
}

/* Treiber laufen lassen, solange er im Zustand st ist. Die Fristen setzt der Treiber, limit_ms ist nur das Netz. */
static void drive(bcm_state_t st, uint32_t limit_ms)
{
    uint32_t t = now_ms();

    while (g_d.state == st && now_ms() - t <= limit_ms) {
        bcm_drv_step(&g_d, now_ms());
        wait_us(100);
    }
    kv("  Treiber: Zustand ", (uint32_t)g_d.state); kv(" Fehler ", (uint32_t)g_d.err); kv(" Startschritt ", g_d.pc);
    kv(" nach ms ", now_ms() - t); nl();
}

static void run(void)
{
    static const bcm_bus_t k_bus = { NULL, b_power, b_enumerate, b_write, b_read, b_irq };
    bcm_config_t c;
    int          ok;

    g_uploads = g_ups = g_bus_errs = g_queries = g_blocked = g_ms = 0u;
    g_last = CYCCNT;
    memset(&g_d, 0, sizeof g_d);
#ifndef SCHRITT_D_HOST
    uint32_t *p, sum = 0;

    for (p = __image_start; p < __image_end; p++) sum += *p;
    ps("\r\n=== Schritt D AZ3166, RAM-Programm, bcm_drv.c mit Kontrollabfragen ohne Funk\r\n");
    kx("  Abbildsumme=", sum, 8); kv(" Byte=", (uint32_t)((char *)__image_end - (char *)__image_start)); nl();
#endif
    ps("[1] Firmware und NVRAM im RAM des STM32\r\n");
    ok = hash_ok(g_blob, FW_LEN, g_want);
    check("Firmware, Pruefsumme wie erwartet", ok);
    if (!ok) return;                            /* der Chip bleibt im Reset */
    ok = hash_ok(g_nv, NV_LEN, g_want_nv);
    check("NVRAM, Pruefsumme wie erwartet", ok);
    if (!ok) return;

    ps("[2] Treiber startet den Chip\r\n");
    sdio_pins(1);
    host_on();
    memset(&c, 0, sizeof c);
    c.fw = (const uint8_t *)g_blob;
    c.fw_len = FW_LEN;
    c.nvram = (const uint8_t *)g_nv;
    c.nvram_len = NV_LEN;
    c.verify = 1u;
    c.probe = 1u;
    ok = bcm_drv_init(&g_d, &k_bus, &c) == 0;
    if (ok) drive(BCM_ST_BOOT, 15000u);
    ok = ok && g_d.state == BCM_ST_CONFIG;
    check("Firmware geladen, geprueft und bereit", ok);

    if (ok) {
        ps("[3] Kontrollabfragen\r\n");
        drive(BCM_ST_CONFIG, 12000u);
        ok = g_d.state == BCM_ST_READY;
        check("drei Abfragen beantwortet", ok);
    }
    if (ok) {
        check("Version lesbar", show_version());
        check("MAC-Adresse gueltig", show_mac());
        kv("  Funk an: ", g_d.radio_up); nl();
        check("Funk ist aus", g_d.radio_up == 0u);
        check("ARM- und RAM-Kern laufen", arm_runs("am Ende"));
    }

    ps("[4] Abschluss\r\n");
    if (g_d.state < BCM_ST_FAILED) bcm_drv_off(&g_d);
    chip_reset(1);
    kv("  Starts ", g_d.starts); kv(", Uploads ", g_d.uploads); kv(", Abfragen ", g_queries); kv(", davon wiederholt ", g_d.resends);
    kv(", gesperrt ", g_blocked); kv(", Busfehler ", g_bus_errs); kv(", unlesbare Rahmen ", g_d.rx_bad); nl();
    check("ein Start, ein Upload, keine Sperre", g_d.starts == 1u && g_d.uploads == 1u && g_d.lock == BCM_LOCK_NONE);
    check("nur erlaubte Abfragen, kein Busfehler", g_blocked == 0u && g_bus_errs == 0u && g_d.rx_bad == 0u);
}

#ifndef SCHRITT_D_HOST
#include "../common/sdio_start.h"
#endif
