/*
 * bench_main.c - Laufzeitvergleich eigener Rahmen-Codec gegen NuttX auf dem HOST.
 * Sagt nichts ueber die Laufzeit auf dem STM32F412 aus.
 *
 * Je Last: beide Pfade in den Ausgangszustand, Erstlauf nach Initialisierung (kein Kaltstart: Code und
 * Daten koennen schon im Cache liegen), Warmlauf, dann REPS Messreihen mit wechselndem Beginn. Nach jeder
 * Reihe wird auf Rueckstaende geprueft, am Ende der Inhalt beider Pfade verglichen.
 * Aufruf: bench <Laufnummer>; die Nummer bestimmt Beginn und Reihenfolge der Lasten.
 * CSV: Bereich;Last;Pfad;Byte;angenommen;Soll;Erstlauf ns;Median ns;min ns;max ns;Vorgaenge;Dauer ms;kuerzeste Reihe ms
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bench.h"

#define CASES 64u
#define REPS  11u
#define BATCH_NS 60000000.0     /* Mindestdauer einer Messung: 60 ms */

typedef uint32_t (*pass_t)(bench_kind_t, bench_case_t *, uint32_t);

static bench_case_t g_c[CASES];
static uint32_t     g_s = 0x43362u;

static uint32_t rnd(void)
{
    g_s ^= g_s << 13;
    g_s ^= g_s >> 17;
    g_s ^= g_s << 5;
    return g_s * 0x9E3779B1u >> 8;
}

static double now_ns(void)                      /* CPU-Zeit: Unterbrechungen durch andere Dienste zaehlen nicht */
{
    struct timespec t;

    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t) != 0) {
        exit(2);
    }
    return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void header(bench_case_t *c, uint32_t len, uint8_t channel)
{
    c->rx_len = len;
    put16(c->rx, len);
    put16(c->rx + 2, ~len);
    c->rx[4] = 0u;
    c->rx[5] = channel;
    c->rx[6] = 0u;
    c->rx[7] = 12u;
    c->rx[8] = 0u;
    c->rx[9] = (uint8_t)rnd();
    c->rx[10] = c->rx[11] = 0u;
}

static void control_rx(bench_case_t *c, uint32_t payload)
{
    header(c, 28u + payload, 0u);
    memset(c->rx + 12, 0, 16u);
    put16(c->rx + 12, 263u);
    put16(c->rx + 16, payload);
    put16(c->rx + 22, 0x1234u);
}

static void event_rx(bench_case_t *c, uint32_t payload)
{
    uint8_t *p = c->rx + 16;

    header(c, 88u + payload, 1u);
    memset(c->rx + 12, 0, 76u);
    p[12] = 0x88; p[13] = 0x6C;
    p[20] = 0x10; p[21] = 0x18;
    p[31] = (uint8_t)(rnd() % 129u);
}

static void data_rx(bench_case_t *c, uint32_t eth)
{
    header(c, 16u + eth, 2u);
    c->rx[12] = 0x20u;
    c->rx[13] = c->rx[14] = c->rx[15] = 0u;
}

typedef struct {
    const char  *name;
    const char  *group;                         /* Steuer, Senden, Empfang, Fehler */
    bench_kind_t kind;
    uint32_t     a;                             /* Laenge */
    int          variant;
    uint32_t     want[2];                       /* Soll je Pfad: angenommene Faelle eigen, NuttX */
} load_t;

static const load_t k_loads[] = {
    { "SET 4 Byte",              "Steuer",  LOAD_CONTROL, 4,    1, { CASES, CASES } },
    { "GET 64 Byte",             "Steuer",  LOAD_CONTROL, 64,   0, { CASES, CASES } },
    { "SET 1400 Byte",           "Steuer",  LOAD_CONTROL, 1400, 1, { CASES, CASES } },
    { "Daten 64 Byte",           "Senden",  LOAD_TX,      64,   0, { CASES, CASES } },
    { "Daten 590 Byte",          "Senden",  LOAD_TX,      590,  0, { CASES, CASES } },
    { "Daten 1514 Byte",         "Senden",  LOAD_TX,      1514, 0, { CASES, CASES } },
    { "Daten 64 Byte",           "Empfang", LOAD_RX,      64,   10, { CASES, CASES } },
    { "Daten 590 Byte",          "Empfang", LOAD_RX,      590,  10, { CASES, CASES } },
    { "Daten 1514 Byte",         "Empfang", LOAD_RX,      1514, 10, { CASES, CASES } },
    { "Ereignis",                "Empfang", LOAD_RX,      16,   11, { CASES, CASES } },
    { "nur Guthaben",            "Empfang", LOAD_RX,      0,    12, { CASES, CASES } },
    { "Pruefwert falsch",        "Fehler",  LOAD_RX,      590,  20, { 0, 0 } },
    { "Rahmen zu lang",          "Fehler",  LOAD_RX,      0,    21, { 0, 0 } },
    { "Datenbeginn falsch",      "Fehler",  LOAD_RX,      590,  22, { 0, 0 } },
    { "Antwort zu kurz",         "Fehler",  LOAD_RX,      64,   23, { 0, 0 } },
    { "Antwort unerwartet",      "Fehler",  LOAD_RX,      64,   24, { 0, 0 } },
    { "Kanal unbekannt",         "Fehler",  LOAD_RX,      590,  25, { 0, 0 } },
    { "Ereignis fremde Kennung", "Fehler",  LOAD_RX,      16,   26, { 0, 0 } },
    { "Ereignisnummer zu gross", "Fehler",  LOAD_RX,      16,   27, { 0, 0 } },
    { "Senden zu lang",          "Fehler",  LOAD_TX,      1515, 0, { 0, 0 } },
    /* bekannte Abweichung A3 (README): NuttX nimmt den Rahmen an */
    { "Datenoffset zu gross",    "Fehler",  LOAD_RX,      590,  28, { 0, CASES } }
};
#define N_LOADS (sizeof k_loads / sizeof k_loads[0])

static uint32_t prepare(const load_t *l)        /* Rueckgabe: bewegte Byte am Bus je Vorgang */
{
    uint32_t i, k, bytes = 0u;

    for (i = 0; i < CASES; i++) {
        bench_case_t *c = &g_c[i];

        memset(c, 0, sizeof *c);
        for (k = 0; k < BENCH_BUF; k++) {
            c->data[k] = (uint8_t)rnd();
            c->rx[k] = (uint8_t)rnd();
        }
        c->len = l->a;
        if (l->kind == LOAD_CONTROL) {
            c->set = (uint8_t)l->variant;
            c->name = c->set ? "roam_off" : "ver";
            control_rx(c, l->a);
            bytes = 28u + (uint32_t)strlen(c->name) + 1u + l->a + c->rx_len;
        } else if (l->kind == LOAD_TX) {
            bytes = l->a > 1514u ? 0u : 18u + l->a;
        } else {
            switch (l->variant) {
            case 10: data_rx(c, l->a); break;
            case 11: event_rx(c, l->a); break;
            case 12: header(c, 12u, 0u); break;
            case 20: data_rx(c, l->a); c->rx[2] ^= 1u; break;
            case 21: header(c, 1535u, 2u); break;
            case 22: data_rx(c, l->a); c->rx[7] = 11u; break;
            case 23: control_rx(c, l->a); c->rx[16]++; break;
            case 24: control_rx(c, l->a); c->rx[22] ^= 1u; break;
            case 25: data_rx(c, l->a); c->rx[5] = 3u; break;
            case 26: event_rx(c, l->a); c->rx[16 + 21] ^= 1u; break;
            case 28: data_rx(c, l->a); c->rx[15] = 255u; break;
            default: event_rx(c, l->a); c->rx[16 + 31] = 129u; break;
            }
            bytes = l->variant == 20 || l->variant == 21 ? 4u : c->rx_len;
        }
    }
    return bytes;
}

static int cmp(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;

    return (x > y) - (x < y);
}

static double timed(pass_t f, const load_t *l, uint32_t passes)
{
    double   t = now_ns();
    uint32_t i;

    for (i = 0; i < passes; i++) {
        (void)f(l->kind, g_c, CASES);
    }
    return (now_ns() - t) / ((double)passes * CASES);
}


static int same_content(const load_t *l)        /* Fall fuer Fall, ausserhalb der Messung */
{
    static uint8_t sink[BENCH_BUF];
    uint32_t       i;

    own_bench_init();
    ref_bench_init();
    for (i = 0; i < CASES; i++) {
        uint32_t b0, b1, r0, r1, a0, a1;

        memset(bench_sink, 0, sizeof bench_sink);
        bench_bytes = bench_regs = 0u;
        a0 = own_pass(l->kind, &g_c[i], 1u);
        b0 = bench_bytes;
        r0 = bench_regs;
        memcpy(sink, bench_sink, sizeof sink);
        memset(bench_sink, 0, sizeof bench_sink);
        bench_bytes = bench_regs = 0u;
        a1 = ref_pass(l->kind, &g_c[i], 1u);
        b1 = bench_bytes;
        r1 = bench_regs;
        if (l->kind == LOAD_TX) {               /* A1: Fuellbytes setzt NuttX nicht */
            bench_sink[12] = bench_sink[13] = 0u;
        }
        if (a0 * CASES != l->want[0] || a1 * CASES != l->want[1] || b0 != b1 ||
            (l->want[0] == l->want[1] && r0 != r1) ||
            memcmp(sink, bench_sink, sizeof sink) != 0 || memcmp(own_answer, ref_answer, sizeof own_answer) != 0 ||
            memcmp(own_event, ref_event, sizeof own_event) != 0) {
            fprintf(stderr, "FEHLER: %s/%s Fall %u: angenommen %u/%u, Byte %u/%u, Register %u/%u, Inhalt %d %d %d\n",
                    l->group, l->name, i, a0, a1, b0, b1, r0, r1, memcmp(sink, bench_sink, sizeof sink),
                    memcmp(own_answer, ref_answer, sizeof own_answer), memcmp(own_event, ref_event, sizeof own_event));
            return 0;
        }
    }
    return 1;
}

static double diag(int what)                    /* Median aus 11, ns je Vorgang */
{
    static uint8_t room[4096 + 4096 + BENCH_BUF];
    uint8_t *same = room + ((ref_buffer() - (uintptr_t)room) & 4095u);
    uint8_t *a16 = room + ((16u - ((uintptr_t)room & 15u)) & 15u);
    double   t[REPS];
    uint32_t i, r, n = 20000u;

    for (r = 0; r < REPS; r++) {
        double t0 = now_ns();

        if (what == 0) {
            ref_diag_frame(n);
        } else if (what == 1) {
            ref_diag_malloc(n);
        } else {
            for (i = 0; i < n; i++) {
                bench_bus_read((what == 2 ? same : a16) + 4, g_c[i % CASES].rx + 4, 1526u);
            }
        }
        t[r] = (now_ns() - t0) / n;
    }
    qsort(t, REPS, sizeof t[0], cmp);
    return t[REPS / 2u];
}

int main(int argc, char **argv)
{
    static const pass_t      fn[2] = { own_pass, ref_pass };
    static const char *const who[2] = { "eigen", "nuttx" };
    uint32_t run = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 0) : 1u;
    uint32_t flip = run & 1u;                   /* ungerade: NuttX beginnt */
    uint32_t back = ((run - 1u) >> 1) & 1u;     /* Laeufe 3 und 4: Lasten rueckwaerts */
    uint32_t i, r, j, k;
    int      bad = 0;

    ref_bench_init();
    own_set_buffer(ref_buffer());
    for (i = 0; i < N_LOADS; i++) {
        const load_t *l = &k_loads[back ? N_LOADS - 1u - i : i];
        uint32_t      bytes = prepare(l);
        uint32_t      ok[2], passes[2], done[2] = { 0u, 0u }, ops[2] = { 0u, 0u };
        double        first[2], t[2][REPS], sum[2] = { 0.0, 0.0 }, shortest[2] = { 1e30, 1e30 };

        own_bench_init();
        ref_bench_init();
        for (r = 0; r < 2u; r++) {
            double t0;

            j = r ^ flip;
            t0 = now_ns();
            ok[j] = fn[j](l->kind, g_c, CASES);
            first[j] = (now_ns() - t0) / CASES;
            done[j] = CASES;
        }
        for (j = 0; j < 2u; j++) {              /* Warmlauf, legt die Zahl der Durchgaenge fest */
            double per = timed(fn[j], l, 200u);

            passes[j] = (uint32_t)(BATCH_NS * 1.05 / (per * CASES)) + 1u;
            done[j] += 200u * CASES;
        }
        for (r = 0; r < REPS; r++) {
            for (k = 0; k < 2u; k++) {
                const char *rest;
                uint32_t    n;
                double      d;

                j = (k ^ flip ^ r) & 1u;
                n = passes[j] * CASES;
                t[j][r] = timed(fn[j], l, passes[j]);
                d = t[j][r] * n;
                sum[j] += d;
                ops[j] += n;
                done[j] += n;
                if (d < shortest[j]) {
                    shortest[j] = d;
                }
                n = l->kind == LOAD_RX || l->want[j] == 0u ? 0u : done[j];
                rest = j == 0u ? own_state(l->kind, n) : ref_state(l->kind, n);
                if (rest != NULL) {
                    fprintf(stderr, "FEHLER: %s/%s %s nach Reihe %u: %s\n", l->group, l->name, who[j], r, rest);
                    bad = 1;
                }
            }
        }
        for (j = 0; j < 2u; j++) {
            qsort(t[j], REPS, sizeof t[j][0], cmp);
            printf("%s;%s;%s;%u;%u;%u;%.1f;%.1f;%.1f;%.1f;%u;%.1f;%.1f\n", l->group, l->name, who[j], bytes, ok[j],
                   l->want[j], first[j], t[j][REPS / 2u], t[j][0], t[j][REPS - 1u], ops[j], sum[j] / 1e6,
                   shortest[j] / 1e6);
            bad |= ok[j] != l->want[j];
        }
        bad |= !same_content(l);
        fflush(stdout);
    }
    fprintf(stderr, "Zusatz (ns): NuttX-Rahmenpuffer holen+zurueck %.0f, malloc+free 64 Byte %.0f, "
            "Kopie 1526 Byte bei NuttX-Pufferlage %.0f, bei 16-Byte-Lage+4 %.0f\n", diag(0), diag(1), diag(2), diag(3));
    return bad;
}
