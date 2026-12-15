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

#define CHIP_RAM  0x3C000u
#define UP_BLOCK  2048u          /* wie BCM_UPLOAD_CHUNK in bcm_drv.h */
#define RD_BLOCK  1024u
#define FW_BUS    213760u        /* FW_LEN auf 64 Byte aufgerundet */

/* --- SHA-256 (FIPS 180-4) --- */

typedef struct { uint32_t h[8], n; uint8_t b[64]; } sha_t;

static const uint32_t k_sha[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};
static uint32_t ror(uint32_t v, uint32_t n) { return v >> n | v << (32u - n); }
static void sha_block(sha_t *s)
{
    uint32_t w[64], v[8], i, a, b;

    for (i = 0; i < 16u; i++) {
        w[i] = (uint32_t)s->b[4u * i] << 24 | (uint32_t)s->b[4u * i + 1u] << 16 | (uint32_t)s->b[4u * i + 2u] << 8 | s->b[4u * i + 3u];
    }
    for (; i < 64u; i++) {
        a = ror(w[i - 15u], 7) ^ ror(w[i - 15u], 18) ^ w[i - 15u] >> 3;
        b = ror(w[i - 2u], 17) ^ ror(w[i - 2u], 19) ^ w[i - 2u] >> 10;
        w[i] = w[i - 16u] + a + w[i - 7u] + b;
    }
    for (i = 0; i < 8u; i++) v[i] = s->h[i];
    for (i = 0; i < 64u; i++) {
        a = v[7] + (ror(v[4], 6) ^ ror(v[4], 11) ^ ror(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k_sha[i] + w[i];
        b = (ror(v[0], 2) ^ ror(v[0], 13) ^ ror(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + a;
        v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = a + b;
    }
    for (i = 0; i < 8u; i++) s->h[i] += v[i];
}
static void sha_begin(sha_t *s)
{
    static const uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    uint32_t i;

    for (i = 0; i < 8u; i++) s->h[i] = h[i];
    s->n = 0u;
}
static void sha_add(sha_t *s, const uint8_t *p, uint32_t len)
{
    while (len-- != 0u) {
        s->b[s->n++ & 63u] = *p++;
        if ((s->n & 63u) == 0u) { sha_block(s); kick(); }
    }
}
/* 1 = gleich. Gibt die berechnete Summe aus. */
static int sha_is(sha_t *s, const uint8_t *want)
{
    static const uint8_t pad = 0x80u, zero = 0u;
    uint32_t n = s->n * 8u, i, ok = 1u;
    uint8_t  l[8] = { 0 };

    for (i = 0; i < 4u; i++) l[7u - i] = (uint8_t)(n >> (8u * i));
    sha_add(s, &pad, 1u);
    while ((s->n & 63u) != 56u) sha_add(s, &zero, 1u);
    sha_add(s, l, 8u);
    ps("  SHA-256 ");
    for (i = 0; i < 8u; i++) px(s->h[i], 8);
    nl();
    for (i = 0; i < 32u; i++) ok &= (uint8_t)(s->h[i / 4u] >> (24u - 8u * (i & 3u))) == want[i];
    return (int)ok;
}

/* --- Zugriffe auf das Chip-RAM --- */

static int report(const char *what, uint32_t a, uint32_t n, uint32_t rc)
{
    ps("  Busfehler beim "); ps(what); kx(": Chip-Adresse ", a, 5); kv(" Uebertragung ", n); kx(" rc=", rc, 8); nl();
    return 0;
}
static uint32_t pattern(uint32_t a) { a = (a ^ 0x43362000u) * 0x9E3779B1u; return a ^ a >> 15; }

/* Ganzes Chip-RAM mit Testmuster belegen: alter Inhalt darf keinen gelungenen Upload vortaeuschen. */
static int prefill(void)
{
    uint32_t a, i, rc = 0;

    for (a = 0; a < CHIP_RAM; a += UP_BLOCK) {
        if ((a & 0x7FFFu) == 0u) rc = window(a);
        for (i = 0; i < BUFW; i++) g_a[i] = pattern(a + 4u * i);
        if (!rc) rc = cmd53(1, 1u, a & 0x7FFFu, g_a, UP_BLOCK, 1, 0);
        if (rc) return report("Vorbelegen", a, a / UP_BLOCK + 1u, rc);
    }
    return 1;
}
/* Hinter der Firmware muss das Testmuster unveraendert stehen. */
static int tail_ok(void)
{
    uint32_t a, i, n, rc, bad = 0;

    for (a = FW_BUS; a < CHIP_RAM; a += n) {
        n = RD_BLOCK - (a & (RD_BLOCK - 1u));
        rc = window(a);
        if (!rc) rc = cmd53(0, 1u, a & 0x7FFFu, g_b, n, 1, 0);
        if (rc) return report("Lesen hinter der Firmware", a, 0u, rc);
        for (i = 0; i < n / 4u; i++) bad += g_b[i] != pattern(a + 4u * i);
    }
    kv("  hinter der Firmware: Byte ", CHIP_RAM - FW_BUS); kv(", falsche Worte ", bad); nl();
    return bad == 0u;
}

static uint32_t g_uploads;

/* Stueckelung wie fw_chunk() in bcm_drv.c: 2048er, dann ganze 64er-Bloecke, dann der aufgefuellte Rest */
static uint32_t piece(uint32_t left, uint32_t max) { return left > max ? max : (left >= 64u ? left & ~63u : left); }

static int upload(void)
{
    uint32_t a, n, i, k = 0, rc = 0, t = CYCCNT;
    uint32_t *src;

    if (g_uploads != 0u) { ps("  zweiter Upload abgelehnt\r\n"); return 0; }
    g_uploads++;
    for (a = 0; a < FW_LEN; a += n) {
        n = piece(FW_LEN - a, UP_BLOCK);
        src = g_blob + a / 4u;
        if (n < 64u) {
            for (i = 0; i < 16u; i++) g_a[i] = i < n / 4u ? src[i] : 0u;
            src = g_a;
        }
        k++;
        if ((a & 0x7FFFu) == 0u) rc = window(a);
        if (!rc) rc = cmd53(1, 1u, a & 0x7FFFu, src, n < 64u ? 64u : n, 1, 0);
        if (rc) return report("Upload", a, k, rc);
        kick();
    }
    t = us_since(t);
    kv("  Uploads ", g_uploads); kv(", Uebertragungen ", k); kv(", us ", t); nl();
    return k == 106u;
}

static int verify(void)
{
    const uint8_t *p = (const uint8_t *)g_blob, *q = (const uint8_t *)g_b;
    uint32_t a, n, m, i, k = 0, rc = 0, bad = 0, first = 0, tb = 0, t;
    sha_t    s;

    sha_begin(&s);
    for (a = 0; a < FW_LEN; a += n) {
        n = piece(FW_LEN - a, RD_BLOCK);
        m = n < 64u ? 64u : n;
        k++;
        for (i = 0; i < m / 4u; i++) g_b[i] = ~(i < n / 4u ? g_blob[a / 4u + i] : 0u);   /* Puffer sicher ungleich */
        t = CYCCNT;
        if ((a & 0x7FFFu) == 0u) rc = window(a);
        if (!rc) rc = cmd53(0, 1u, a & 0x7FFFu, g_b, m, 1, 0);
        tb += CYCCNT - t;
        if (rc) return report("Zuruecklesen", a, k, rc);
        for (i = 0; i < m; i++) {
            if (q[i] != (i < n ? p[a + i] : 0u) && bad++ == 0u) first = a + i;
        }
        sha_add(&s, q, n);
    }
    kv("  Uebertragungen ", k); kv(", us ", tb / 16u); kv(", verglichen ", a); kv(" Byte, falsch ", bad);
    if (bad) kx(", zuerst bei ", first, 5);
    nl();
    return sha_is(&s, g_want) && bad == 0u;
}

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
