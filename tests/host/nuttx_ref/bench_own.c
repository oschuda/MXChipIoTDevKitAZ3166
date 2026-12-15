/* bench_own.c - eigener Pfad: bcm_frame.c mit denselben Buskopien und Registerzugriffen wie NuttX. */
#include <string.h>
#include "bcm_frame.h"
#include "bench.h"

#define RX_MAX 1534u
#define TX_MAX 1532u

static bcm_link_t g_l;
static uint8_t    g_room[4096 + 4096 + BENCH_BUF];
static uint8_t   *g_buf = g_room;
uint8_t           own_answer[BENCH_BUF];
uint8_t           own_event[48];

void own_bench_init(void) { memset(&g_l, 0, sizeof g_l); }

void own_set_buffer(uintptr_t like)     /* gleiche Lage innerhalb einer 4-KB-Seite wie der NuttX-Puffer */
{
    g_buf = g_room + ((like - (uintptr_t)g_room) & 4095u);
}

const char *own_state(bench_kind_t k, uint32_t sent)
{
    if (g_l.tx_seq != (uint8_t)sent) {
        return "Sendenummer passt nicht zur Zahl der Sendungen";
    }
    if (k == LOAD_CONTROL && g_l.pending) {
        return "Anfrage noch offen";
    }
    return NULL;
}

/* Ein Empfang: erst 4 Byte, dann der Rest, wie am Bus. 1 = angenommen. */
static uint32_t receive(const uint8_t *from, bcm_rx_t *rx)
{
    int n;
    int rc;

    bench_bus_read(g_buf, from, 4u);
    n = bcm_rx_length(g_buf, RX_MAX);
    if (n <= 0) {
        if (n < 0) {                            /* NuttX bricht hier mit zwei Registerzugriffen ab */
            bench_bus_reg();
            bench_bus_reg();
        }
        return 0u;
    }
    bench_bus_read(g_buf + 4, from + 4, (uint32_t)n - 4u);
    rc = bcm_rx_parse(&g_l, g_buf, (size_t)n, rx);
    if (rc == BCM_E_OFFSET) {
        bench_bus_reg();
        bench_bus_reg();
    }
    return rc > 0 ? 1u : 0u;
}

uint32_t own_pass(bench_kind_t k, bench_case_t *c, uint32_t n)
{
    uint32_t i;
    uint32_t ok = 0u;
    bcm_rx_t rx;

    for (i = 0u; i < n; i++, c++) {
        int len;

        g_l.tx_max = (uint8_t)(g_l.tx_seq + 1u);
        if (k == LOAD_CONTROL) {
            bcm_request_t r;

            g_l.reqid &= 0x3FFFu;
            r.cmd = c->set ? BCM_CMD_SET_VAR : BCM_CMD_GET_VAR;
            r.ifidx = 0u;
            r.set = c->set;
            r.name = c->name;
            r.data = c->set ? c->data : own_answer;   /* GET: ein Puffer fuer Hin- und Rueckweg, wie NuttX */
            r.data_len = c->len;
            len = bcm_build_control(&g_l, &r, g_buf, TX_MAX);
            if (len < 0) {
                continue;
            }
            bench_bus_write(g_buf, (uint32_t)len);
            c->rx[22] = (uint8_t)g_l.reqid;     /* Antwort traegt die Nummer der Anfrage */
            c->rx[23] = (uint8_t)(g_l.reqid >> 8);
            if (receive(c->rx, &rx) != 0u && rx.kind == BCM_RX_CONTROL && rx.status == 0u) {
                if (!c->set) {
                    memcpy(own_answer, rx.data, rx.data_len < c->len ? rx.data_len : c->len);
                }
                ok++;
            }
        } else if (k == LOAD_TX) {
            len = bcm_build_data(&g_l, c->data, (uint16_t)c->len, g_buf, TX_MAX);
            if (len > 0) {
                bench_bus_write(g_buf, (uint32_t)len);
                ok++;
            }
        } else {
            g_l.reqid = 0x1234u;
            g_l.pending = 1u;
            if (receive(c->rx, &rx) != 0u) {
                if (rx.kind == BCM_RX_EVENT) {
                    memcpy(own_event, rx.data - 48, 48u);
                }
                ok++;
            }
        }
    }
    return ok;
}
