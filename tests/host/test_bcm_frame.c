/*
 * test_bcm_frame.c - Host-Tests fuer firmware/drivers/bcm43362/bcm_frame.c mit festen Vektoren.
 * Ohne Fremdcode. Der Vergleich gegen NuttX liegt in nuttx_ref/. Kein Chip, kein SDIO.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bcm_frame.h"

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(name, cond) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL %s: %s (Zeile %d)\n", name, #cond, __LINE__); } \
} while (0)

static void seal(uint8_t *f, uint16_t len)      /* Laenge und Pruefwert */
{
    f[0] = (uint8_t)len;
    f[1] = (uint8_t)(len >> 8);
    f[2] = (uint8_t)~f[0];
    f[3] = (uint8_t)~f[1];
}

static void f01_control_set(void)
{
    static const uint8_t want[] = {
        0x24, 0x00, 0xDB, 0xFF, 0x05, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x00,
        0x07, 0x01, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x02, 0x10, 0x01, 0x80, 0x00, 0x00, 0x00, 0x00,
        'm', 'p', 'c', 0x00, 0x01, 0x00, 0x00, 0x00
    };
    static const uint8_t one[4] = { 1, 0, 0, 0 };
    bcm_link_t    l = { 5, 6, 0x8000, 0 };
    bcm_request_t r = { BCM_CMD_SET_VAR, 1, 1, "mpc", one, 4 };
    uint8_t       out[64];

    CHECK("F01", bcm_build_control(&l, &r, out, sizeof out) == (int)sizeof want);
    CHECK("F01", memcmp(out, want, sizeof want) == 0);
    CHECK("F01", l.tx_seq == 6 && l.reqid == 0x8001 && l.pending == 1);
    /* Fenster jetzt zu: keine Wirkung */
    CHECK("F01", bcm_build_control(&l, &r, out, sizeof out) == BCM_E_CREDIT);
    CHECK("F01", l.tx_seq == 6 && l.reqid == 0x8001);
}

static void f02_control_limits(void)
{
    bcm_link_t    l = { 0, 9, 0, 0 };
    bcm_request_t r = { 2, 0, 1, NULL, NULL, 0 };
    uint8_t       out[64];

    CHECK("F02", bcm_build_control(&l, &r, out, 28) == 28);
    CHECK("F02", bcm_build_control(&l, &r, out, 27) == BCM_E_SPACE);
    r.data_len = 1;
    CHECK("F02", bcm_build_control(&l, &r, out, 64) == BCM_E_ARG);
    r.data = out;
    r.data_len = 0xFFFFFFFFu;
    CHECK("F02", bcm_build_control(&l, &r, out, 64) == BCM_E_SPACE);
    r.data_len = 0;
    r.ifidx = 16;
    CHECK("F02", bcm_build_control(&l, &r, out, 64) == BCM_E_ARG);
    CHECK("F02", bcm_build_control(NULL, &r, out, 64) == BCM_E_ARG);
    CHECK("F02", l.tx_seq == 1 && l.reqid == 1);
}

static void f03_data(void)
{
    static const uint8_t want[] = {
        0x15, 0x00, 0xEA, 0xFF, 0xFF, 0x02, 0x00, 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x20, 0x00, 0x00, 0x00, 0xAA, 0xBB, 0xCC
    };
    static const uint8_t eth[3] = { 0xAA, 0xBB, 0xCC };
    bcm_link_t l = { 0xFF, 0, 0, 0 };
    uint8_t    out[32];

    memset(out, 0x5A, sizeof out);
    CHECK("F03", bcm_build_data(&l, eth, 3, out, sizeof out) == (int)sizeof want);
    CHECK("F03", memcmp(out, want, sizeof want) == 0);
    CHECK("F03", l.tx_seq == 0);                    /* Ueberlauf 255 -> 0 */
    CHECK("F03", bcm_build_data(&l, eth, 3, out, sizeof out) == BCM_E_CREDIT);
    l.tx_max = 5;
    CHECK("F03", bcm_build_data(&l, eth, 3, out, 20) == BCM_E_SPACE);
    CHECK("F03", bcm_build_data(&l, NULL, 3, out, 32) == BCM_E_ARG);
}

static void f04_rx_length(void)
{
    uint8_t f[4] = { 0, 0, 0x12, 0x34 };

    CHECK("F04", bcm_rx_length(f, 1534) == 0);
    seal(f, 12);   CHECK("F04", bcm_rx_length(f, 1534) == 12);
    seal(f, 11);   CHECK("F04", bcm_rx_length(f, 1534) == BCM_E_HEADER);
    seal(f, 1534); CHECK("F04", bcm_rx_length(f, 1534) == 1534);
    seal(f, 1535); CHECK("F04", bcm_rx_length(f, 1534) == BCM_E_SPACE);
    seal(f, 100);  f[3] ^= 1u;
    CHECK("F04", bcm_rx_length(f, 1534) == BCM_E_HEADER);
    CHECK("F04", bcm_rx_length(NULL, 1534) == BCM_E_ARG);
}

static void f05_rx_credit(void)
{
    uint8_t    f[12] = { 0 };
    bcm_link_t l = { 3, 3, 0, 0 };
    bcm_rx_t   rx;

    seal(f, 12);
    f[7] = 12;
    f[9] = 20;
    CHECK("F05", bcm_rx_parse(&l, f, 12, &rx) == BCM_RX_CREDIT && l.tx_max == 20);
    {                                           /* Board-Test Schritt C: erster Rahmen auf Kanal 1, Guthaben bis 6 */
        bcm_request_t r = { 0 };
        uint8_t       b[64];
        uint32_t      ch, n;

        r.set = 1u;
        r.cmd = 2u;
        for (ch = 0; ch < 16u; ch++) {          /* ein reiner Kopf zaehlt auf jedem Kanal nur als Guthaben */
            bcm_link_t k = { 0 };

            f[5] = (uint8_t)ch;
            f[9] = 6;
            CHECK("F05", bcm_build_control(&k, &r, b, sizeof b) == BCM_E_CREDIT);
            CHECK("F05", bcm_rx_parse(&k, f, 12, &rx) == BCM_RX_CREDIT && rx.kind == BCM_RX_CREDIT && k.tx_max == 6 && k.pending == 0);
            for (n = 0; n < 10u && bcm_build_control(&k, &r, b, sizeof b) > 0; n++) {
                CHECK("F05", b[4] == n);
            }
            CHECK("F05", n == 6u && k.tx_seq == 6 && bcm_build_control(&k, &r, b, sizeof b) == BCM_E_CREDIT);
            f[9] = 7;                           /* neues Guthaben, waehrend eine Antwort aussteht */
            CHECK("F05", bcm_rx_parse(&k, f, 12, &rx) == BCM_RX_CREDIT && k.tx_max == 7 && k.pending == 1);
            CHECK("F05", bcm_build_control(&k, &r, b, sizeof b) > 0 && b[4] == 6);
        }
        f[5] = 0;
    }
    f[9] = 30;
    f[7] = 11;
    CHECK("F05", bcm_rx_parse(&l, f, 12, &rx) == BCM_E_OFFSET && l.tx_max == 20);
    f[7] = 13;
    CHECK("F05", bcm_rx_parse(&l, f, 12, &rx) == BCM_E_OFFSET && l.tx_max == 20);
    CHECK("F05", bcm_rx_parse(&l, f, 11, &rx) == BCM_E_SPACE);
    CHECK("F05", bcm_rx_parse(&l, f, 3, &rx) == BCM_E_ARG);
}

static void f06_rx_control(void)
{
    uint8_t    f[32] = { 0 };
    bcm_link_t l = { 0, 1, 0x8001, 1 };
    bcm_rx_t   rx;

    seal(f, 32);
    f[7]  = 12;
    f[12] = 0x06; f[13] = 0x01;                 /* GET_VAR */
    f[16] = 4;
    f[22] = 0x01; f[23] = 0x80;                 /* reqid 0x8001 */
    f[24] = 0xFE; f[25] = 0xFF; f[26] = 0xFF; f[27] = 0xFF;
    f[28] = 0x11;

    f[16] = 5;
    CHECK("F06", bcm_rx_parse(&l, f, 32, &rx) == BCM_E_SHORT && l.pending == 1);
    f[16] = f[17] = f[18] = f[19] = 0xFF;       /* Laenge nahe 2^32: kein Ueberlauf */
    CHECK("F06", bcm_rx_parse(&l, f, 32, &rx) == BCM_E_SHORT && l.pending == 1);
    f[16] = 4; f[17] = f[18] = f[19] = 0;
    f[22] = 0x02;
    CHECK("F06", bcm_rx_parse(&l, f, 32, &rx) == BCM_E_UNEXPECTED && l.pending == 1);
    f[22] = 0x01;
    CHECK("F06", bcm_rx_parse(&l, f, 32, &rx) == BCM_RX_CONTROL && l.pending == 0);
    CHECK("F06", rx.cmd == BCM_CMD_GET_VAR && rx.status == 0xFFFFFFFEu);
    CHECK("F06", rx.data == f + 28 && rx.data_len == 4);
    CHECK("F06", bcm_rx_parse(&l, f, 32, &rx) == BCM_E_UNEXPECTED);   /* doppelte Antwort */
    CHECK("F06", rx.data == NULL);
}

static void f07_rx_event(void)
{
    uint8_t    f[12 + 4 + 72 + 3] = { 0 };
    uint8_t   *p = f + 16;
    bcm_link_t l = { 0 };
    bcm_rx_t   rx;

    seal(f, sizeof f);
    f[5]  = 1;
    f[7]  = 12;
    p[12] = 0x88; p[13] = 0x6C;
    p[20] = 0x10; p[21] = 0x18;
    p[27] = 0x01;                               /* flags */
    p[31] = 16;                                 /* Link-Ereignis */
    p[35] = 2;
    p[39] = 3;
    p[47] = 3;
    p[48] = 0x02; p[53] = 0x99;
    p[72] = 0x77;
    CHECK("F07", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_RX_EVENT);
    CHECK("F07", rx.event == 16 && rx.event_status == 2 && rx.event_reason == 3 && rx.event_flags == 1);
    CHECK("F07", rx.event_len == 3 && rx.addr[0] == 0x02 && rx.addr[5] == 0x99);
    CHECK("F07", rx.data_len == 3 && rx.data[0] == 0x77);
    p[31] = 128; CHECK("F07", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_RX_EVENT);
    p[31] = 129; CHECK("F07", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_E_EVENT);
    p[31] = 16; p[21] = 0x19;
    CHECK("F07", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_E_EVENT);
    p[21] = 0x18; p[13] = 0x6D;
    CHECK("F07", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_E_EVENT);
    p[13] = 0x6C; f[15] = 1;                    /* ein Zusatzwort: 1 Byte zu kurz */
    CHECK("F07", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_E_SHORT);
    f[15] = 255;
    CHECK("F07", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_E_OFFSET);
    f[7] = (uint8_t)sizeof f;
    CHECK("F07", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_RX_EMPTY);
}

static void f08_rx_data(void)
{
    uint8_t    f[12 + 4 + 8] = { 0 };
    bcm_link_t l = { 0 };
    bcm_rx_t   rx;

    seal(f, sizeof f);
    f[5] = 0xF2;                                /* obere vier Bit zaehlen nicht zum Kanal */
    f[7] = 12;
    f[15] = 1;
    CHECK("F08", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_RX_DATA && rx.data == f + 20 && rx.data_len == 4);
    f[15] = 2;
    CHECK("F08", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_RX_DATA && rx.data_len == 0);
    f[15] = 3;
    CHECK("F08", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_E_OFFSET);
    f[7] = 21;
    CHECK("F08", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_E_SHORT);
    f[7] = 12; f[5] = 3;
    CHECK("F08", bcm_rx_parse(&l, f, sizeof f, &rx) == BCM_E_CHANNEL);
}

static void f09_event_mask(void)
{
    uint8_t m[BCM_EVENT_MASK_LEN] = { 0 };

    CHECK("F09", bcm_event_mask_set(m, 0) == 0 && bcm_event_mask_set(m, 16) == 0 &&
                 bcm_event_mask_set(m, 128) == 0);
    CHECK("F09", m[0] == 1 && m[2] == 1 && m[16] == 1 && m[1] == 0);
    CHECK("F09", bcm_event_mask_set(m, 129) == BCM_E_ARG && bcm_event_mask_set(NULL, 0) == BCM_E_ARG);
}

/* Zufallsrahmen in exakt passendem Speicher: ASan meldet jeden Zugriff ausserhalb. */
static void f10_random_bounds(void)
{
    uint32_t   s = 0x43362u;
    uint32_t   i;
    int        ok = 1;
    bcm_link_t l = { 0 };

    for (i = 0; i < 100000u; i++) {
        size_t   len;
        size_t   k;
        uint8_t *f;
        bcm_rx_t rx;
        int      rc;

        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        len = 12u + (s >> 8) % 140u;
        f = malloc(len);
        if (f == NULL) { ok = 0; break; }
        for (k = 0; k < len; k++) {
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            f[k] = (uint8_t)(s >> 11);
        }
        seal(f, (uint16_t)len);
        f[5] = (uint8_t)(f[5] & 0xF3u);
        f[7] = (uint8_t)(12u + (f[7] & 7u));
        l.pending = 1u;
        rc = bcm_rx_parse(&l, f, len, &rx);
        if (rc > 0 && rx.data != NULL &&
            (rx.data < f || rx.data + rx.data_len > f + len)) { ok = 0; }
        free(f);
    }
    CHECK("F10", ok);
}

int main(void)
{
    f01_control_set();
    f02_control_limits();
    f03_data();
    f04_rx_length();
    f05_rx_credit();
    f06_rx_control();
    f07_rx_event();
    f08_rx_data();
    f09_event_mask();
    f10_random_bounds();
    printf("bcm_frame: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail != 0;
}
