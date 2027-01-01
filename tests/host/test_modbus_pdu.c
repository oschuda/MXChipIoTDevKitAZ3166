/* test_modbus_pdu.c - Modbus-Protokollkern (firmware/app/phase2/modbus_pdu.c): Funktionen, Grenzen, Pruefkette. Kein Board, kein Netz. */
#include <stdio.h>
#include <string.h>
#include "edge_version.h"
#include "modbus_pdu.h"

static int g_fail, g_pass;
#define CHECK(n, c) do { if (c) g_pass++; else { if (g_fail++ < 40) printf("FAIL %s: %s (Zeile %d)\n", n, #c, __LINE__); } } while (0)

static mb_values_t g_v;
static led_ctl_t   g_l;
static restart_ctl_t *g_rs;                  /* NULL = ohne Neustart-Register */
static txp_ctl_t *g_tx;                      /* NULL = ohne Sendeleistung */
static uint8_t     g_r[MB_PDU_MAX];
static uint32_t    g_n;

/* Anfrage aus fn, Adresse, Anzahl oder Wert, dahinter extra */
static uint32_t ask(uint32_t fn, uint32_t at, uint32_t cnt, const void *extra, uint32_t n)
{
    uint8_t q[300];

    q[0] = (uint8_t)fn; q[1] = (uint8_t)(at >> 8); q[2] = (uint8_t)at; q[3] = (uint8_t)(cnt >> 8); q[4] = (uint8_t)cnt;
    if (n != 0u) memcpy(q + 5, extra, n);
    memset(g_r, 0xEE, sizeof g_r);
    return g_n = modbus_pdu(&g_v, &g_l, g_rs, g_tx, q, 5u + n, g_r);
}
/* Ausnahme code, und der LED-Zustand blieb gleich */
static int ex(uint32_t fn, uint32_t at, uint32_t cnt, const void *extra, uint32_t n, uint32_t code)
{
    led_ctl_t o = g_l;

    return ask(fn, at, cnt, extra, n) == 2u && g_r[0] == (fn | 0x80u) && g_r[1] == code && memcmp(&o, &g_l, sizeof o) == 0;
}
static uint32_t w(uint32_t i) { return (uint32_t)g_r[2u + 2u * i] << 8 | g_r[3u + 2u * i]; }
static int echo(uint32_t fn, uint32_t at, uint32_t v)
{
    return g_n == 5u && g_r[0] == fn && ((uint32_t)g_r[1] << 8 | g_r[2]) == at && ((uint32_t)g_r[3] << 8 | g_r[4]) == v;
}

static void t_read(void)
{
    static const uint8_t fns[2] = { 3u, 4u };
    uint32_t k, i;

    memset(&g_v, 0, sizeof g_v);
    led_ctl_init(&g_l);
    g_v.uptime_s = 0x00012345u; g_v.age_s = 7u;
    for (k = 0; k < 2u; k++) {                                 /* nichts gueltig: Hinweiswerte */
        CHECK("ungueltig", ask(fns[k], 0u, 32u, NULL, 0u) == 66u && g_r[0] == fns[k] && g_r[1] == 64u);
        CHECK("ungueltig", w(0) == 1u && w(1) == 0u && w(2) == 1u && w(3) == 0x2345u && w(4) == 0x8000u && w(5) == 0xFFFFu);
        for (i = 6u; i < 9u; i++) CHECK("ungueltig", w(i) == 0x8000u);
        for (i = 0; i < 3u; i++) CHECK("ungueltig", w(9u + 2u * i) == 0x8000u && w(10u + 2u * i) == 0u);
        for (i = 15u; i < 21u; i++) CHECK("ungueltig", w(i) == 0xFFFFu);
        CHECK("Rest", w(21) == 7u && w(22) == EDGE_VERSION_MAJOR && w(23) == EDGE_VERSION_MINOR && w(24) == EDGE_VERSION_PATCH);
        CHECK("ungueltig", w(25) == 0xFFFFu && w(26) == 0x8000u && w(27) == 0x8000u && w(28) == 0x8000u && w(29) == 0x8000u);
        CHECK("Tasten ohne Gueltig-Bit", w(30) == 0u && w(31) == 0u);
    }
    g_v.valid = 0xFFu;
    g_v.press_tenth_hpa = 10132u; g_v.gyr_tenth_dps[0] = -3; g_v.gyr_tenth_dps[1] = 20000; g_v.gyr_tenth_dps[2] = 5; g_v.rssi_dbm = -52;
    g_v.keys[0] = 3u; g_v.keys[1] = 0xFFFFu;
    g_v.temp_tenth_c = -55; g_v.hum_tenth_pct = 1000u;
    g_v.acc_mg[0] = -1; g_v.acc_mg[1] = 16; g_v.acc_mg[2] = 1000;
    g_v.mag_mG[0] = -2; g_v.mag_mG[1] = 49152; g_v.mag_mG[2] = 0x12345678;
    g_v.eco2_ppm = 400u; g_v.tvoc_ppb = 0u; g_v.gas[0] = 1u; g_v.gas[1] = 0xFFFFu; g_v.gas[2] = 3u; g_v.gas[3] = 4u;
    for (k = 0; k < 2u; k++) {
        (void)ask(fns[k], 0u, 32u, NULL, 0u);
        CHECK("gueltig", w(1) == 0xFFu && w(4) == 0xFFC9u && w(5) == 1000u && w(6) == 0xFFFFu && w(7) == 16u && w(8) == 1000u);
        CHECK("32 Bit, hohes Wort zuerst", w(9) == 0xFFFFu && w(10) == 0xFFFEu && w(11) == 0u && w(12) == 0xC000u && w(13) == 0x1234u && w(14) == 0x5678u);
        CHECK("Gas", w(15) == 400u && w(16) == 0u && w(17) == 1u && w(18) == 0xFFFFu && w(19) == 3u && w(20) == 4u);   /* echtes 0xFFFF bei gueltigem Bit */
        CHECK("Druck, Drehrate, Pegel, Tasten", w(25) == 10132u && w(26) == 0xFFFDu && w(27) == 20000u && w(28) == 5u && w(29) == 0xFFCCu && w(30) == 3u && w(31) == 0xFFFFu);
    }
    for (i = 0; i < 8u; i++) {                                 /* jedes Bit wirkt nur auf seine Werte */
        g_v.valid = (uint16_t)(1u << i);
        (void)ask(4u, 0u, 32u, NULL, 0u);
        CHECK("Bit einzeln", (w(4) != 0x8000u) == (i == 0u) && (w(8) != 0x8000u) == (i == 1u) && (w(14) != 0u) == (i == 2u) &&
                             (w(15) != 0xFFFFu) == (i == 3u) && (w(17) != 0xFFFFu) == (i == 4u) &&
                             (w(25) != 0xFFFFu) == (i == 5u) && (w(26) != 0x8000u) == (i == 6u) && (w(28) != 0x8000u) == (i == 6u) && (w(29) != 0x8000u) == (i == 7u) && w(30) == 3u);
    }
    for (i = 0; i < 32u; i++) CHECK("einzeln", ask(3u, i, 1u, NULL, 0u) == 4u && ask(4u, i, 32u - i, NULL, 0u) == 2u + 2u * (32u - i));
    for (i = 0; i < 40u; i++) CHECK("Rand", (ask(4u, i, 1u, NULL, 0u) == 4u) == (i < 32u));
    CHECK("Rand", ex(3u, 0u, 33u, NULL, 0u, 2u) && ex(3u, 31u, 2u, NULL, 0u, 2u) && ex(3u, 32u, 1u, NULL, 0u, 2u) && ex(4u, 0xFFFFu, 1u, NULL, 0u, 2u) && ex(3u, 0xFFFFu, 125u, NULL, 0u, 2u));
    CHECK("Anzahl", ex(3u, 0u, 0u, NULL, 0u, 3u) && ex(4u, 0u, 126u, NULL, 0u, 3u) && ex(3u, 500u, 0u, NULL, 0u, 3u) && ex(3u, 0u, 125u, NULL, 0u, 2u));
    g_l.color[0] = 1u; g_l.color[1] = 2u; g_l.color[2] = 3u;
    CHECK("Farbe lesen", ask(3u, 100u, 3u, NULL, 0u) == 8u && w(0) == 1u && w(1) == 2u && w(2) == 3u && ask(3u, 102u, 1u, NULL, 0u) == 4u && w(0) == 3u);
    CHECK("Farbe nur mit 03", ex(4u, 100u, 3u, NULL, 0u, 2u) && ex(3u, 100u, 4u, NULL, 0u, 2u) && ex(3u, 99u, 2u, NULL, 0u, 2u) && ex(3u, 103u, 1u, NULL, 0u, 2u));
}

static void t_coils(void)
{
    uint32_t i;
    uint8_t  b[8];

    led_ctl_init(&g_l);
    for (i = 0; i < 4u; i++) {
        g_l.user = (uint8_t)(i & 1u); g_l.rgb = (uint8_t)(i >> 1);
        CHECK("01", ask(1u, 0u, 2u, NULL, 0u) == 3u && g_r[0] == 1u && g_r[1] == 1u && g_r[2] == i);
        CHECK("01", ask(1u, 0u, 1u, NULL, 0u) == 3u && g_r[2] == (i & 1u) && ask(1u, 1u, 1u, NULL, 0u) == 3u && g_r[2] == i >> 1);
    }
    CHECK("01", ex(1u, 0u, 0u, NULL, 0u, 3u) && ex(1u, 0u, 2001u, NULL, 0u, 3u) && ex(1u, 0u, 3u, NULL, 0u, 2u) && ex(1u, 1u, 2u, NULL, 0u, 2u) && ex(1u, 2u, 1u, NULL, 0u, 2u) && ex(1u, 0u, 2000u, NULL, 0u, 2u));
    led_ctl_init(&g_l);
    g_l.taken = 0u;
    CHECK("05 gelb frei", (ask(5u, 1u, 0u, NULL, 0u), echo(5u, 1u, 0u)) && g_l.taken == 0u);
    CHECK("05 gelb vergeben", (ask(5u, 0u, 0u, NULL, 0u), echo(5u, 0u, 0u)) && g_l.taken == 1u && g_l.user == 0u);
    CHECK("05", (ask(5u, 0u, 0xFF00u, NULL, 0u), echo(5u, 0u, 0xFF00u)) && g_l.user == 1u && g_l.rgb == 0u);
    CHECK("05", (ask(5u, 1u, 0xFF00u, NULL, 0u), echo(5u, 1u, 0xFF00u)) && g_l.rgb == 1u);
    CHECK("05", (ask(5u, 0u, 0u, NULL, 0u), echo(5u, 0u, 0u)) && g_l.user == 0u && g_l.rgb == 1u);
    CHECK("05 Kette", ex(5u, 0u, 1u, NULL, 0u, 3u) && ex(5u, 0u, 0xFF01u, NULL, 0u, 3u) && ex(5u, 2u, 0xFF00u, NULL, 0u, 2u) && ex(5u, 2u, 1u, NULL, 0u, 2u) && ex(5u, 100u, 0u, NULL, 0u, 2u) && ex(5u, 2u, 1u, "x", 1u, 3u));
    b[0] = 1u; b[1] = 1u;
    CHECK("15", (ask(15u, 0u, 2u, b, 2u), echo(15u, 0u, 2u)) && g_l.user == 1u && g_l.rgb == 0u);
    b[1] = 0xFEu;                                              /* ueberzaehlige Bits zaehlen nicht */
    CHECK("15", (ask(15u, 0u, 2u, b, 2u), echo(15u, 0u, 2u)) && g_l.user == 0u && g_l.rgb == 1u);
    b[1] = 0u;
    CHECK("15", (ask(15u, 1u, 1u, b, 2u), echo(15u, 1u, 1u)) && g_l.rgb == 0u);
    CHECK("15 Kette", ex(15u, 0u, 0u, b, 2u, 3u) && ex(15u, 0u, 9u, b, 2u, 3u) && ex(15u, 0u, 2u, b, 1u, 3u) && ex(15u, 0u, 2u, NULL, 0u, 3u) && ex(15u, 0u, 2u, b, 3u, 3u) && ex(15u, 0u, 3u, b, 2u, 2u) && ex(15u, 1u, 2u, b, 2u, 2u));
    b[0] = 0u;
    CHECK("15 Kette", ex(15u, 0u, 2u, b, 2u, 3u) && ex(15u, 9u, 2u, b, 2u, 3u) && ex(15u, 0u, 1969u, b, 2u, 3u));
}

static void t_color(void)
{
    static const uint8_t ok3[] = { 6u, 0, 255, 0, 128, 0, 0 }, big3[] = { 6u, 0, 1, 1, 0, 0, 2 }, last3[] = { 6u, 0, 1, 0, 2, 0xFF, 0xFF };
    static const uint8_t ok4[] = { 8u, 0, 1, 0, 2, 0, 3, 0, 4 }, ok2[] = { 4u, 0, 9, 0, 10 }, ok1[] = { 2u, 0, 77 }, big2[] = { 4u, 0, 1, 1, 0 };

    led_ctl_init(&g_l);
    CHECK("06", (ask(6u, 100u, 0u, NULL, 0u), echo(6u, 100u, 0u)) && g_l.color[0] == 0u && g_l.color[1] == 255u && g_l.rgb == 0u);
    CHECK("06", (ask(6u, 102u, 255u, NULL, 0u), echo(6u, 102u, 255u)) && (ask(6u, 101u, 128u, NULL, 0u), echo(6u, 101u, 128u)) && g_l.color[1] == 128u);
    CHECK("06 Kette", ex(6u, 100u, 256u, NULL, 0u, 3u) && ex(6u, 100u, 0xFFFFu, NULL, 0u, 3u) && ex(6u, 99u, 1u, NULL, 0u, 2u) && ex(6u, 103u, 1u, NULL, 0u, 2u) && ex(6u, 99u, 256u, NULL, 0u, 2u) && ex(6u, 0u, 1u, NULL, 0u, 2u));
    CHECK("16", (ask(16u, 100u, 3u, ok3, 7u), echo(16u, 100u, 3u)) && g_l.color[0] == 255u && g_l.color[1] == 128u && g_l.color[2] == 0u && g_l.rgb == 0u);
    CHECK("16 ab 101", (ask(16u, 101u, 2u, ok2, 5u), echo(16u, 101u, 2u)) && g_l.color[0] == 255u && g_l.color[1] == 9u && g_l.color[2] == 10u);
    CHECK("16 einzeln", (ask(16u, 102u, 1u, ok1, 3u), echo(16u, 102u, 1u)) && g_l.color[2] == 77u);
    /* Beispiele aus docs/modbus.md, Stufe fuer Stufe */
    CHECK("Anzahl 0", ex(16u, 100u, 0u, ok3, 7u, 3u) && ex(16u, 100u, 0u, "", 1u, 3u));
    CHECK("Start 99 und falsche Bytezahl", ex(16u, 99u, 3u, ok2, 5u, 3u));
    CHECK("Start 99, sonst stimmig", ex(16u, 99u, 3u, ok3, 7u, 2u));
    CHECK("Start 100, Anzahl 4", ex(16u, 100u, 4u, ok4, 9u, 2u));
    CHECK("Start 99 und Kanal 256", ex(16u, 99u, 3u, big3, 7u, 2u));
    CHECK("Kanal 256", ex(16u, 100u, 3u, big3, 7u, 3u) && ex(16u, 100u, 3u, last3, 7u, 3u) && ex(16u, 101u, 2u, big2, 5u, 3u));
    CHECK("Laenge", ex(16u, 100u, 3u, ok3, 6u, 3u) && ex(16u, 100u, 3u, ok4, 9u, 3u) && ex(16u, 100u, 124u, ok3, 7u, 3u) && ex(16u, 101u, 3u, ok3, 7u, 2u) && ex(16u, 0u, 1u, ok1, 3u, 2u));
}

/* Register 110 und 111: nur mit Schalter, 110 nur lesen, 111 nur mit 06 schreiben */
static void t_restart(void)
{
    static const uint8_t code[] = { 2u, 0xAB, 0xCD };
    restart_ctl_t        r, o;
    uint32_t             i;

    memset(&g_v, 0, sizeof g_v);
    led_ctl_init(&g_l);
    memset(&r, 0, sizeof r);
    r.code = 0xABCDu;
    g_v.uptime_s = 1000u;
    for (i = 0; i < 2u; i++) {                                 /* ohne und mit ausgeschaltetem Neustart */
        g_rs = i ? &r : NULL;
        CHECK("Neustart aus", ex(3u, 110u, 1u, NULL, 0u, 2u) && ex(3u, 111u, 1u, NULL, 0u, 2u) && ex(6u, 111u, 0xABCDu, NULL, 0u, 2u) && ex(6u, 110u, 0xABCDu, NULL, 0u, 2u));
    }
    CHECK("Neustart aus", r.src == RS_NONE && r.rejected == 0u);
    r.on = 1u;
    CHECK("110 lesen", ask(3u, 110u, 2u, NULL, 0u) == 6u && w(0) == 0xABCDu && w(1) == 0u && ask(3u, 110u, 1u, NULL, 0u) == 4u && w(0) == 0xABCDu && ask(3u, 111u, 1u, NULL, 0u) == 4u && w(0) == 0u);
    CHECK("Rand", ex(3u, 109u, 1u, NULL, 0u, 2u) && ex(3u, 109u, 2u, NULL, 0u, 2u) && ex(3u, 110u, 3u, NULL, 0u, 2u) && ex(3u, 112u, 1u, NULL, 0u, 2u) && ex(3u, 100u, 12u, NULL, 0u, 2u) && ex(4u, 110u, 1u, NULL, 0u, 2u));
    o = r;
    CHECK("nur 06 auf 111", ex(6u, 110u, 0xABCDu, NULL, 0u, 2u) && ex(6u, 112u, 0xABCDu, NULL, 0u, 2u) && ex(16u, 111u, 1u, code, 3u, 2u) && ex(16u, 110u, 1u, code, 3u, 2u) && ex(5u, 111u, 0xFF00u, NULL, 0u, 2u) && ex(6u, 111u, 0xABCDu, "x", 1u, 3u));
    CHECK("ohne Wirkung", memcmp(&o, &r, sizeof r) == 0);
    CHECK("falscher Code", ex(6u, 111u, 0u, NULL, 0u, 3u) && ex(6u, 111u, 0xABCCu, NULL, 0u, 3u) && r.rejected == 2u && r.src == RS_NONE && r.code == 0xABCDu);
    g_v.uptime_s = RS_LOCK_S - 1u;
    CHECK("Sperrzeit", ex(6u, 111u, 0xABCDu, NULL, 0u, 6u) && ex(6u, 111u, 1u, NULL, 0u, 3u) && r.src == RS_NONE);
    CHECK("Code auch in der Sperrzeit lesbar", ask(3u, 110u, 1u, NULL, 0u) == 4u && w(0) == 0xABCDu);
    g_v.uptime_s = RS_LOCK_S;
    CHECK("angenommen", (ask(6u, 111u, 0xABCDu, NULL, 0u), echo(6u, 111u, 0xABCDu)) && r.src == RS_MODBUS);
    CHECK("verbraucht", ask(3u, 110u, 2u, NULL, 0u) == 6u && w(0) == 0u && w(1) == 0u && ex(6u, 111u, 0xABCDu, NULL, 0u, 3u) && ex(6u, 111u, 0u, NULL, 0u, 3u));
    CHECK("Farbe bleibt", (ask(6u, 102u, 7u, NULL, 0u), echo(6u, 102u, 7u)) && g_l.color[2] == 7u);
    g_rs = NULL;
}

/* Register 120 bis 132: Sendeleistung, nur mit Schalter fuer Modbus. 120 bis 129 lesen (03), 130 bis 132 nur zusammen mit 16 */
static void t_txp(void)
{
    static const uint8_t ok[] = { 6u, 0x12, 0x34, 0x56, 0x78, 0, 40 }, high[] = { 6u, 0, 0, 0, 2, 0, 41 }, neg[] = { 6u, 0, 0, 0, 2, 0xFF, 0xD8 }, big[] = { 6u, 0, 0, 0, 2, 1, 40 },
                         other[] = { 6u, 0, 0, 0, 2, 0, 20 }, zero[] = { 6u, 0, 0, 0, 0, 0, 20 }, two[] = { 4u, 0, 0, 0, 2 };
    txp_ctl_t t, o;
    uint32_t  i;

    memset(&g_v, 0, sizeof g_v);
    led_ctl_init(&g_l);
    g_v.uptime_s = 1000u;
    txp_begin(&t, 40u, 1, 0);                                  /* nur MQTT erlaubt */
    for (i = 0; i < 2u; i++) {
        g_tx = i ? &t : NULL;
        CHECK("Leistung aus", ex(3u, 120u, 1u, NULL, 0u, 2u) && ex(3u, 129u, 1u, NULL, 0u, 2u) && ex(16u, 130u, 3u, ok, 7u, 2u));
    }
    CHECK("Leistung aus", t.rejected == 0u && t.state == TXP_IDLE);
    t.modbus = 1u;
    CHECK("lesen", ask(3u, 120u, 10u, NULL, 0u) == 22u && w(0) == TXP_IDLE && w(1) == 0u && w(2) == 0x8000u && w(3) == 40u && w(4) == 0x8000u && w(5) == 40u && w(6) == 0u && w(7) == 0u && w(8) == 0u && w(9) == 40u);
    CHECK("Rand", ex(3u, 119u, 2u, NULL, 0u, 2u) && ex(3u, 120u, 11u, NULL, 0u, 2u) && ex(3u, 130u, 1u, NULL, 0u, 2u) && ex(4u, 120u, 1u, NULL, 0u, 2u) && ex(3u, 110u, 11u, NULL, 0u, 2u) && ex(3u, 100u, 21u, NULL, 0u, 2u));
    o = t;
    CHECK("nur 16, nur ganz", ex(6u, 132u, 20u, NULL, 0u, 2u) && ex(6u, 130u, 20u, NULL, 0u, 2u) && ex(16u, 130u, 2u, two, 5u, 2u) && ex(16u, 131u, 3u, ok, 7u, 2u) && ex(16u, 120u, 3u, ok, 7u, 2u) && ex(16u, 129u, 3u, ok, 7u, 2u) && ex(16u, 130u, 3u, ok, 6u, 3u));
    CHECK("ohne Wirkung", memcmp(&o, &t, sizeof t) == 0);
    CHECK("Werte", ex(16u, 130u, 3u, high, 7u, 3u) && ex(16u, 130u, 3u, neg, 7u, 3u) && ex(16u, 130u, 3u, big, 7u, 3u) && ex(16u, 130u, 3u, zero, 7u, 3u) && t.rejected == 4u && t.state == TXP_IDLE && t.target == 40u);
    g_v.uptime_s = TXP_LOCK_S - 1u;
    CHECK("Sperrzeit", ex(16u, 130u, 3u, other, 7u, 6u) && t.state == TXP_IDLE);
    g_v.uptime_s = TXP_LOCK_S;
    t.cap = 54u;
    CHECK("angenommen", ask(16u, 130u, 3u, ok, 7u) == 5u && echo(16u, 130u, 3u) && t.state == TXP_PROBING && t.id == 0x12345678u && t.target == 40u);
    CHECK("Wiederholung", ask(16u, 130u, 3u, ok, 7u) == 5u && echo(16u, 130u, 3u) && ex(16u, 130u, 3u, other, 7u, 6u) && t.target == 40u);
    t.read = 38u;
    CHECK("Stand", ask(3u, 120u, 10u, NULL, 0u) == 22u && w(0) == TXP_PROBING && w(1) == TXP_BUSY && w(2) == 40u && w(3) == 40u && w(4) == 38u && w(6) == 0x1234u && w(7) == 0x5678u && w(8) == 6u && w(9) == 54u);
    CHECK("Farbe bleibt", g_l.color[0] == 255u && g_l.color[2] == 255u);
    g_tx = NULL;
}

static void t_frame(void)
{
    uint8_t   q[260];
    uint32_t  fn, n, i, r, rnd = 4711u;
    led_ctl_t o;

    memset(q, 0, sizeof q);
    led_ctl_init(&g_l);
    for (fn = 0; fn < 256u; fn++) {
        int known = fn == 1u || fn == 3u || fn == 4u || fn == 5u || fn == 6u || fn == 15u || fn == 16u;

        q[0] = (uint8_t)fn;
        for (n = 1u; n < 5u; n++) {                            /* zu kurz: unbekannte Funktion bleibt 01 */
            r = modbus_pdu(&g_v, &g_l, g_rs, g_tx, q, n, g_r);
            CHECK("kurz", r == 2u && g_r[0] == (uint8_t)(fn | 0x80u) && g_r[1] == (known ? 3u : 1u));
        }
        if (!known) CHECK("unbekannt", modbus_pdu(&g_v, &g_l, g_rs, g_tx, q, 5u, g_r) == 2u && g_r[1] == 1u);
        if (known && fn < 15u) CHECK("zu lang", modbus_pdu(&g_v, &g_l, g_rs, g_tx, q, 6u, g_r) == 2u && g_r[1] == 3u);
    }
    for (i = 0; i < 400000u; i++) {                            /* zufaellig: Antwort immer gueltig, abgelehnt aendert nichts */
        for (n = 0; n < 12u; n++) { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; q[n] = (uint8_t)(rnd >> 11); }
        if (i % 2u) { static const uint8_t f[7] = { 1, 3, 4, 5, 6, 15, 16 }; q[0] = f[rnd % 7u]; q[1] = 0u; q[2] = (uint8_t)(i % 4u ? 98u + q[2] % 6u : q[2] % 40u); q[3] = 0u; q[4] &= 7u; q[5] &= 7u; }
        n = 1u + (rnd >> 8) % 12u;
        o = g_l;
        r = modbus_pdu(&g_v, &g_l, g_rs, g_tx, q, n, g_r);
        CHECK("Zufall", r >= 2u && r <= MB_PDU_MAX && (g_r[0] & 0x7Fu) == (q[0] & 0x7Fu) && g_l.user <= 1u && g_l.rgb <= 1u);
        if ((g_r[0] & 0x80u) != 0u) CHECK("Zufall", r == 2u && g_r[1] >= 1u && g_r[1] <= 3u && memcmp(&o, &g_l, sizeof o) == 0);
    }
}

int main(void)
{
    t_read();
    t_coils();
    t_color();
    t_restart();
    t_txp();
    t_frame();
    printf("modbus_pdu: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail != 0;
}
