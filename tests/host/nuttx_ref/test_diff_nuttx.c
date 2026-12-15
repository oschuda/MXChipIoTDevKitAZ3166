/*
 * test_diff_nuttx.c - Differenztest: eigener Codec bcm_frame.c gegen die unveraenderte NuttX-Referenz.
 * Aufruf: test_diff_nuttx [Startwert]. Kein Chip, kein SDIO, kein Funk.
 *
 * Bekannte, gewollte Abweichungen (gezaehlt, nicht uebergangen):
 *   A1 Sendedaten: die 2 Fuellbytes 12..13 setzt NuttX nicht, der eigene Codec setzt 0.
 *   A2 Ereignis:   BDC-Offset hinter dem Rahmenende. Die NuttX-Pruefung greift nicht, eigener Codec lehnt ab.
 *   A3 Daten:      BDC-Offset hinter dem Rahmenende. NuttX liefert negative Laenge, eigener Codec lehnt ab.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bcm_frame.h"
#include "ref_nuttx.h"

#define N_CONTROL 50000u
#define N_DATA    50000u
#define N_MASK    5000u
#define N_RX      400000u
#define RX_AREA   4096u

static unsigned long g_checks;
static unsigned long g_fail;
static uint32_t      g_s;

#define CHECK(i, cond) do { \
    g_checks++; \
    if (!(cond)) { \
        if (g_fail++ < 20u) { \
            printf("ABWEICHUNG Fall %lu: %s (Zeile %d)\n", (unsigned long)(i), #cond, __LINE__); \
        } \
    } \
} while (0)

static ref_tx_t g_tx;
static ref_rx_t g_rx;

static uint32_t rnd(void)
{
    g_s ^= g_s << 13;
    g_s ^= g_s >> 17;
    g_s ^= g_s << 5;
    return g_s * 0x9E3779B1u;
}

static uint32_t below(uint32_t n) { return (rnd() >> 8) % n; }

static void fill(uint8_t *p, uint32_t n)
{
    while (n-- != 0u) {
        *p++ = (uint8_t)(rnd() >> 24);
    }
}

static uint32_t some_len(uint32_t max)      /* kurz, lang und nahe der Grenze */
{
    switch (below(4)) {
    case 0:  return below(9);
    case 1:  return below(64);
    case 2:  return max - below(8);
    default: return below(max + 1u);
    }
}

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void diff_control(void)
{
    static uint8_t data[2048], ref_io[2048], answer[1501], own[2][2048];
    unsigned long  resent = 0, too_long = 0;
    uint32_t       i;

    for (i = 0; i < N_CONTROL; i++) {
        char          name[33];
        bcm_request_t r;
        bcm_link_t    l;
        uint32_t      k, len, alen, status, reflen;
        uint32_t      nl = below(sizeof name);
        int           use_name = below(2) != 0u;
        int           at = below(8) == 0u;
        int           rc, n, own_n = 0;

        for (k = 0; k < nl; k++) {
            name[k] = (char)(1u + below(126));
        }
        name[nl] = '\0';
        len = some_len(1530u);
        fill(data, len);
        memset(&r, 0, sizeof r);
        r.set = (uint8_t)below(2);
        r.cmd = use_name ? (r.set ? BCM_CMD_SET_VAR : BCM_CMD_GET_VAR) : rnd();
        r.ifidx = (uint8_t)below(16);
        r.name = use_name ? name : NULL;
        r.data = data;
        r.data_len = len;
        memset(&l, 0, sizeof l);
        l.tx_seq = (uint8_t)rnd();
        l.tx_max = (uint8_t)(l.tx_seq + 2u);
        l.reqid  = (uint16_t)rnd();

        alen = some_len(1500u);
        fill(answer, alen);
        status = below(4) == 0u ? rnd() : 0u;
        memcpy(ref_io, data, len);
        reflen = len;
        rc = ref_control(l.tx_seq, l.reqid, r.cmd, r.ifidx, r.set, r.name, ref_io, &reflen,
                         at, answer, alen, status, &g_tx);

        for (n = 0; n <= at; n++) {
            own_n = bcm_build_control(&l, &r, own[n], REF_TX_MAX);
            if (own_n < 0) {
                break;
            }
            CHECK(i, g_tx.frames > n && g_tx.len[n] == (uint32_t)own_n &&
                     memcmp(g_tx.buf[n], own[n], (size_t)own_n) == 0);
        }
        if (own_n < 0) {
            too_long++;
            CHECK(i, own_n == BCM_E_SPACE && rc == -ENOMEM && g_tx.frames == 0);
            continue;
        }
        resent += (unsigned long)at;
        CHECK(i, g_tx.frames == at + 1);
        CHECK(i, rc == (status != 0u ? -EINVAL : 0));
        if (status == 0u && !r.set) {
            CHECK(i, reflen == (alen < len ? alen : len) && memcmp(ref_io, answer, reflen) == 0);
        }
    }
    printf("  Steueranfragen : %u Faelle, davon %lu mit Wiederholung, %lu zu lang\n",
           N_CONTROL, resent, too_long);
    CHECK(0, resent >= 100u && too_long >= 100u);
}

static void diff_data(void)
{
    static uint8_t eth[2048], own[2048];
    unsigned long  pad = 0, too_long = 0, blocked = 0;
    uint32_t       i, s, m;

    for (i = 0; i < N_DATA; i++) {
        uint32_t   len = some_len(1520u);
        bcm_link_t l;
        int        n, rc;

        fill(eth, len);
        memset(&l, 0, sizeof l);
        l.tx_seq = (uint8_t)rnd();
        l.tx_max = (uint8_t)(l.tx_seq + 1u);
        rc = ref_data(l.tx_seq, l.tx_max, eth, len, &g_tx);
        n  = bcm_build_data(&l, eth, (uint16_t)len, own, REF_TX_MAX);
        if (n < 0) {
            too_long++;
            CHECK(i, n == BCM_E_SPACE && rc == -ENOMEM);
            continue;
        }
        CHECK(i, rc == 0 && g_tx.frames == 1 && g_tx.len[0] == (uint32_t)n);
        CHECK(i, memcmp(g_tx.buf[0], own, 12) == 0 && own[12] == 0 && own[13] == 0 &&
                 memcmp(g_tx.buf[0] + 14, own + 14, (size_t)n - 14u) == 0);
        if (g_tx.buf[0][12] != 0 || g_tx.buf[0][13] != 0) {
            pad++;                                              /* A1 */
        }
    }
    for (s = 0; s < 256u; s++) {
        for (m = 0; m < 256u; m++) {
            bcm_link_t l;
            int        n, rc;

            memset(&l, 0, sizeof l);
            l.tx_seq = (uint8_t)s;
            l.tx_max = (uint8_t)m;
            rc = ref_data((uint8_t)s, (uint8_t)m, eth, 1, &g_tx);
            n  = bcm_build_data(&l, eth, 1, own, REF_TX_MAX);
            CHECK(s * 256u + m, (rc == -EAGAIN) == (n == BCM_E_CREDIT) && (rc == 0) == (n > 0));
            if (n < 0) {
                blocked++;
            }
        }
    }
    printf("  Datenrahmen    : %u Faelle, %lu zu lang; A1 Fuellbytes ungleich 0 bei NuttX: %lu\n",
           N_DATA, too_long, pad);
    printf("  Sendefenster   : 65536 Kombinationen, %lu gesperrt\n", blocked);
    CHECK(0, pad > 0u && too_long >= 100u && blocked == 256u);
}

static void diff_mask(void)
{
    uint32_t i;

    for (i = 0; i < N_MASK; i++) {
        uint8_t       want[17];
        uint8_t       mask[BCM_EVENT_MASK_LEN] = { 0 };
        uint8_t       own[128];
        bcm_link_t    l;
        bcm_request_t r;
        uint32_t      e;
        int           n;

        fill(want, sizeof want);
        for (e = 0; e < BCM_EVENT_COUNT; e++) {
            if (((want[e >> 3] >> (e & 7u)) & 1u) != 0u) {
                (void)bcm_event_mask_set(mask, e);
            }
        }
        memset(&r, 0, sizeof r);
        r.cmd = BCM_CMD_SET_VAR;
        r.set = 1;
        r.name = "event_msgs";
        r.data = mask;
        r.data_len = sizeof mask;
        memset(&l, 0, sizeof l);
        l.tx_seq = (uint8_t)rnd();
        l.tx_max = (uint8_t)(l.tx_seq + 1u);
        l.reqid  = (uint16_t)rnd();
        CHECK(i, ref_event_mask(l.tx_seq, l.reqid, want, &g_tx) == 0);
        n = bcm_build_control(&l, &r, own, sizeof own);
        CHECK(i, n > 0 && g_tx.len[0] == (uint32_t)n && memcmp(g_tx.buf[0], own, (size_t)n) == 0);
    }
    printf("  Ereignismaske  : %u Faelle\n", N_MASK);
}

/* Meist fast gueltige Rahmen, damit auch die hinteren Pruefungen erreicht werden. */
static void make_rx(uint8_t *f, uint16_t reqid)
{
    uint32_t len = 12u + some_len(REF_RX_MAX - 12u);
    uint32_t room, n;
    uint8_t *p;

    fill(f, 2048u);
    if (below(8) == 0u)   len = 12u + below(120);
    if (below(50) == 0u)  len = below(2049u);
    if (below(40) == 0u)  len = 12u;
    if (below(100) == 0u) len = 0u;
    put16(f, len);
    put16(f + 2, ~len);
    f[5] = (uint8_t)(below(20) == 0u ? below(16) : below(3));
    if (below(4) == 0u)   f[5] = (uint8_t)(f[5] | (rnd() & 0xF0u));
    f[7] = (uint8_t)(below(4) == 0u ? 12u + below(20) : 12u);
    if (below(30) == 0u)  f[7] = (uint8_t)rnd();
    if (below(60) == 0u && len < 256u) f[7] = (uint8_t)len;

    p = f + f[7];
    if ((f[5] & 0x0Fu) == 0u) {
        room = len > f[7] + 16u ? len - f[7] - 16u : 0u;
        put16(p + 4, below(8) == 0u ? room + 1u + below(3) : (below(2) != 0u ? room : below(room + 1u)));
        put16(p + 6, below(40) == 0u ? rnd() : 0u);
        put16(p + 10, below(8) == 0u ? rnd() : reqid);
        if (below(2) != 0u) {
            memset(p + 12, 0, 4);
        }
    } else {
        p[3] = (uint8_t)(below(3) == 0u ? below(6) : 0u);
        if (below(12) == 0u) {
            p[3] = (uint8_t)rnd();
        }
        p += 4u + 4u * p[3];
        p[12] = 0x88; p[13] = 0x6C;
        p[19] = 0x00; p[20] = 0x10; p[21] = 0x18;
        memset(p + 28, 0, 3);
        p[31] = (uint8_t)below(140);
    }
    if (below(6) == 0u) {                           /* einzelne Bits kippen */
        for (n = 1u + below(3); n != 0u; n--) {
            uint32_t at = below(110);
            f[at] = (uint8_t)(f[at] ^ (1u << below(8)));
        }
    }
}

static void diff_rx(void)
{
    static uint8_t f[RX_AREA];
    unsigned long  kind[6] = { 0 }, err[10] = { 0 };
    unsigned long  a2 = 0, a2_taken = 0, a3 = 0;
    uint32_t       i, k;

    for (i = 0; i < N_RX; i++) {
        bcm_link_t l;
        bcm_rx_t   rx;
        uint32_t   want = some_len(1500u);
        uint8_t    old = (uint8_t)rnd();
        uint8_t   *exact = NULL;
        int        rc, n;

        memset(&l, 0, sizeof l);
        memset(&rx, 0, sizeof rx);
        l.tx_max  = old;
        l.reqid   = (uint16_t)rnd();
        l.pending = (uint8_t)(below(10) != 0u);
        make_rx(f, l.reqid);
        ref_rx(f, RX_AREA, old, l.pending, l.reqid, want, &g_rx);

        n  = bcm_rx_length(f, REF_RX_MAX);
        rc = n;
        if (n > 0) {
            exact = malloc((size_t)n);              /* exakte Groesse: ASan sieht jeden Ueberlauf */
            if (exact == NULL) {
                exit(2);
            }
            memcpy(exact, f, (size_t)n);
            rc = bcm_rx_parse(&l, exact, (size_t)n, &rx);
        }
        if (rc < 0) {
            err[-rc]++;
        } else {
            kind[rc]++;
        }

        CHECK(i, l.tx_max == g_rx.max_seq);         /* Guthaben auch bei Fehlern gleich */
        CHECK(i, (rc == BCM_RX_CONTROL) == (g_rx.answered == 1));

        if (rc == BCM_E_OFFSET && f[7] >= 12u && (int)f[7] <= n) {
            if ((f[5] & 0x0Fu) == 2u) {             /* A3 */
                a3++;
                CHECK(i, g_rx.rc == 0 && g_rx.has_data && g_rx.data_len < 0);
            } else {                                /* A2 */
                a2++;
                CHECK(i, g_rx.rc == 0 || g_rx.rc == -EINVAL);
                a2_taken += (unsigned long)(g_rx.events != 0);
            }
            free(exact);
            continue;
        }
        CHECK(i, g_rx.events == (rc == BCM_RX_EVENT ? 1 : 0));
        CHECK(i, g_rx.has_data == (rc == BCM_RX_DATA ? 1 : 0));
        switch (rc) {
        case BCM_RX_NONE:
            CHECK(i, g_rx.rc == -ENODATA);
            break;
        case BCM_RX_CREDIT:
        case BCM_RX_EMPTY:
            CHECK(i, g_rx.rc == 0);
            break;
        case BCM_RX_CONTROL:
            k = rx.data_len < want ? rx.data_len : want;
            CHECK(i, g_rx.rc == 0 && g_rx.status == rx.status);
            CHECK(i, g_rx.ctl_len == k && memcmp(g_rx.ctl, rx.data, k) == 0);
            break;
        case BCM_RX_EVENT:
            CHECK(i, g_rx.rc == 0 && g_rx.event == rx.event);
            CHECK(i, g_rx.event_len == 48u + rx.data_len &&
                     memcmp(g_rx.event_hdr, rx.data - 48, 48) == 0);
            break;
        case BCM_RX_DATA:
            CHECK(i, g_rx.rc == 0);
            CHECK(i, g_rx.data_off == (long)(rx.data - exact) && g_rx.data_len == (long)rx.data_len);
            break;
        case BCM_E_SPACE:
            CHECK(i, g_rx.rc == -ENOMEM && g_rx.aborted == 1);
            break;
        case BCM_E_SHORT:                           /* bei Daten verwirft NuttX erst in bcmf_bdc_rx_frame */
            CHECK(i, g_rx.rc == ((f[5] & 0x0Fu) == 2u ? 0 : -EINVAL));
            break;
        default:
            CHECK(i, g_rx.rc == -EINVAL);
            break;
        }
        free(exact);
    }
    printf("  Empfang        : %u Faelle\n", N_RX);
    printf("    angenommen   : leer %lu, Guthaben %lu, Antwort %lu, Ereignis %lu, Ereignis ohne Inhalt %lu, Daten %lu\n",
           kind[BCM_RX_NONE], kind[BCM_RX_CREDIT], kind[BCM_RX_CONTROL], kind[BCM_RX_EVENT],
           kind[BCM_RX_EMPTY], kind[BCM_RX_DATA]);
    printf("    abgelehnt    : zu lang %lu, Kopf %lu, Offset %lu, zu kurz %lu, Kanal %lu, unerwartet %lu, Ereignis %lu\n",
           err[2], err[3], err[4], err[5], err[6], err[7], err[8]);
    printf("    A2 Ereignis-Offset zu gross: %lu (NuttX hat %lu angenommen); A3 Daten-Offset zu gross: %lu\n",
           a2, a2_taken, a3);
    for (k = 0; k < 6u; k++) {
        CHECK(k, kind[k] >= 100u);                  /* jeder Zweig wirklich erreicht */
    }
    for (k = 2; k < 9u; k++) {
        CHECK(k, err[k] >= 100u);
    }
    CHECK(0, a2 >= 100u && a3 >= 100u);
}

/* A2 gezielt: ein kurzer Rahmen zeigt mit dem Offset auf ein altes Ereignis im selben Puffer. */
static void stale_event(void)
{
    static uint8_t f[RX_AREA];
    bcm_link_t     l;
    bcm_rx_t       rx;
    uint8_t       *p = f + 12 + 4 + 80;
    int            own;

    memset(f, 0, sizeof f);
    put16(f, 400u);
    put16(f + 2, ~400u);
    f[5] = 1; f[7] = 12; f[15] = 20;
    p[12] = 0x88; p[13] = 0x6C; p[20] = 0x10; p[21] = 0x18; p[31] = 16;
    ref_rx(f, RX_AREA, 0, 0, 0, 0, &g_rx);
    CHECK(0, g_rx.rc == 0 && g_rx.events == 1 && g_rx.event == 16u);

    memset(f, 0, sizeof f);
    put16(f, 16u);                                  /* nur SDPCM- und BDC-Kopf */
    put16(f + 2, ~16u);
    f[5] = 1; f[7] = 12; f[15] = 20;
    ref_rx(f, RX_AREA, 0, 0, 0, 0, &g_rx);
    memset(&l, 0, sizeof l);
    own = bcm_rx_parse(&l, f, 16, &rx);
    printf("  A2 gezielt     : 16-Byte-Rahmen, altes Ereignis im Puffer: NuttX rc=%d, Ereignisse=%d; eigener Codec %d\n",
           g_rx.rc, g_rx.events, own);
    CHECK(0, own == BCM_E_OFFSET);
}

int main(int argc, char **argv)
{
    g_s = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 0) : 0x43362u;
    if (g_s == 0u) {
        g_s = 1u;
    }
    printf("Differenztest gegen NuttX, Startwert 0x%lx\n", (unsigned long)g_s);
    ref_init();
    diff_control();
    diff_data();
    diff_mask();
    diff_rx();
    stale_event();
    CHECK(0, ref_buffers_balanced());
    printf("diff_nuttx: %lu Pruefungen, %lu Abweichungen\n", g_checks, g_fail);
    return g_fail != 0u;
}
