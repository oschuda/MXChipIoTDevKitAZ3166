/*
 * modbus_tcp.c - siehe modbus_tcp.h.
 *
 * Schutz von MQTT, mit dem sich Modbus die Puffer von lwIP teilt: Empfangenes wird sofort in einen eigenen Puffer kopiert,
 * die Menge unbestaetigter Antworten ist begrenzt, und TCP_PRIO_MIN laesst bei Platzmangel Modbus weichen, nie MQTT.
 * Trennt das Board von sich aus, dann mit RST: Das gibt Platz und Puffer sofort frei, auch wenn die Gegenstelle weg ist.
 */
#include <stddef.h>
#include <string.h>
#include "lwip/ip.h"
#include "lwip/pbuf.h"
#include "lwip/sys.h"
#include "lwip/tcp.h"
#include "modbus_tcp.h"

typedef struct {
    struct tcp_pcb *pcb;                      /* NULL = Platz frei */
    uint32_t        t_rx;                     /* zuletzt etwas empfangen */
    uint32_t        t_part;                   /* Beginn der unvollstaendigen Anfrage */
    uint16_t        n;
    uint8_t         buf[MB_TCP_ADU_MAX];
} conn_t;

static struct {
    uint8_t            on, tried;
    uint32_t           t_try;
    struct tcp_pcb    *lis;
    const mb_values_t *v;
    led_ctl_t         *led;
    restart_ctl_t     *restart;
    txp_ctl_t         *txp;
    conn_t             c[MB_TCP_CONNS];
    modbus_tcp_stats_t st;
} m;

const modbus_tcp_stats_t *modbus_tcp_stats(void) { return &m.st; }

/* Von lwIP fuer jedes TCP-Segment gerufen (lwipopts.h). Hier statt beim Annehmen, damit Fremde aus dem Internet weder den Port
 * sehen noch Verbindungsplaetze belegen. Erweiterungskoepfe hat lwIP an dieser Stelle schon ausgewertet. */
err_t modbus_tcp_guard(const struct tcp_pcb *pcb)
{
    const ip6_addr_t *a = ip6_current_src_addr();
    struct netif     *n = ip_current_netif();
    s8_t              i;

    if (pcb->local_port != MB_TCP_PORT || !ip_current_is_v6()) {
        return ERR_OK;
    }
    if (a->addr[0] == PP_HTONL(0xFE800000u) && a->addr[1] == 0u) {
        return ERR_OK;
    }
    for (i = 1; ip6_addr_isuniquelocal(a) && i < LWIP_IPV6_NUM_ADDRESSES; i++) {
        if (ip6_addr_isvalid(netif_ip6_addr_state(n, i)) && ip6_addr_net_eq(a, netif_ip6_addr(n, i))) {
            return ERR_OK;
        }
    }
    m.st.blocked++;
    return ERR_VAL;
}

/* Platz freigeben. Die Verbindung selbst bleibt beim Aufrufer. */
static struct tcp_pcb *release(conn_t *c)
{
    struct tcp_pcb *p = c->pcb;

    tcp_arg(p, NULL);
    tcp_recv(p, NULL);
    tcp_sent(p, NULL);
    tcp_err(p, NULL);
    c->pcb = NULL;
    c->n = 0u;
    m.st.conns--;
    return p;
}

static void drop(conn_t *c)
{
    m.st.dropped++;
    tcp_abort(release(c));
}

/* Alle vollstaendigen Anfragen beantworten. 0 = ok, -1 = Verbindung ist zu trennen. */
static int answer(conn_t *c)
{
    uint8_t  r[MB_TCP_ADU_MAX];
    uint32_t len, k;

    while (c->n >= 6u) {
        len = (uint32_t)c->buf[4] << 8 | c->buf[5];                   /* Unit-ID und PDU */
        if (c->buf[2] != 0u || c->buf[3] != 0u || len < 2u || len > MB_TCP_ADU_MAX - 6u) {
            return -1;
        }
        if (c->n < 6u + len) {
            break;
        }
        /* Vor der Ausfuehrung pruefen, ob die Antwort hinausgeht */
        if ((uint32_t)TCP_SND_BUF - tcp_sndbuf(c->pcb) + MB_TCP_ADU_MAX > MB_TCP_UNACKED || tcp_sndqueuelen(c->pcb) >= MB_TCP_QUEUE) {
            return -1;
        }
        k = modbus_pdu(m.v, m.led, m.restart, m.txp, c->buf + 7, len - 1u, r + 7);
        m.st.requests++;
        if ((r[7] & 0x80u) != 0u) {
            m.st.exceptions++;
        }
        memcpy(r, c->buf, 4u);
        r[4] = (uint8_t)((k + 1u) >> 8);
        r[5] = (uint8_t)(k + 1u);
        r[6] = c->buf[6];
        if (tcp_write(c->pcb, r, (u16_t)(7u + k), TCP_WRITE_FLAG_COPY) != ERR_OK) {
            return -1;
        }
        c->n = (uint16_t)(c->n - (6u + len));
        memmove(c->buf, c->buf + 6u + len, c->n);
        c->t_part = sys_now();
    }
    return 0;
}

static err_t on_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t e)
{
    conn_t      *c = arg;
    struct pbuf *q;
    uint32_t     at, k;
    int          rc = 0;

    (void)e;
    if (c == NULL) {                                                  /* Platz schon freigegeben */
        if (p != NULL) {
            tcp_recved(pcb, p->tot_len);
            (void)pbuf_free(p);
        }
        return ERR_OK;
    }
    if (p == NULL) {                                                  /* Gegenstelle hat geschlossen */
        (void)release(c);
        if (tcp_close(pcb) != ERR_OK) {
            tcp_abort(pcb);
            return ERR_ABRT;
        }
        return ERR_OK;
    }
    c->t_rx = sys_now();
    for (q = p; q != NULL && rc == 0; q = q->next) {
        for (at = 0u; at < q->len && rc == 0; at += k) {
            k = MB_TCP_ADU_MAX - c->n;                                /* nie 0: Ein voller Puffer ist eine ganze Anfrage */
            if (k > q->len - at) {
                k = q->len - at;
            }
            if (c->n == 0u) {
                c->t_part = sys_now();
            }
            memcpy(c->buf + c->n, (const uint8_t *)q->payload + at, k);
            c->n = (uint16_t)(c->n + k);
            rc = answer(c);
        }
    }
    tcp_recved(pcb, p->tot_len);
    (void)pbuf_free(p);
    if (rc != 0) {
        drop(c);
        return ERR_ABRT;
    }
    return ERR_OK;
}

static err_t on_sent(void *arg, struct tcp_pcb *pcb, u16_t len)
{
    (void)arg;
    (void)pcb;
    (void)len;
    m.st.acked++;
    return ERR_OK;
}

/* lwIP hat die Verbindung schon aufgeloest (RST, WLAN weg, Platz fuer MQTT gebraucht) */
static void on_err(void *arg, err_t e)
{
    conn_t *c = arg;

    (void)e;
    if (c != NULL && c->pcb != NULL) {
        c->pcb = NULL;
        c->n = 0u;
        m.st.conns--;
    }
}

static err_t on_accept(void *arg, struct tcp_pcb *pcb, err_t e)
{
    uint32_t i, now = sys_now();
    conn_t  *c = NULL, *old = &m.c[0];

    (void)arg;
    if (e != ERR_OK || pcb == NULL) {
        return ERR_VAL;
    }
    for (i = 0u; i < MB_TCP_CONNS; i++) {
        if (m.c[i].pcb == NULL) {
            c = &m.c[i];
            break;
        }
        if (now - m.c[i].t_rx > now - old->t_rx) {
            old = &m.c[i];
        }
    }
    if (c == NULL) {
        if (now - old->t_rx < MB_TCP_EVICT_MS) {
            m.st.refused++;
            return ERR_MEM;                                           /* lwIP trennt die neue Verbindung mit RST */
        }
        drop(old);
        c = old;
    }
    c->pcb = pcb;
    c->n = 0u;
    c->t_rx = now;
    m.st.conns++;
    m.st.accepted++;
    tcp_arg(pcb, c);
    tcp_recv(pcb, on_recv);
    tcp_sent(pcb, on_sent);
    tcp_err(pcb, on_err);
    tcp_nagle_disable(pcb);
    return ERR_OK;
}

static void open_port(void)
{
    struct tcp_pcb *p = tcp_new_ip_type(IPADDR_TYPE_ANY), *l;

    if (p == NULL) {
        return;
    }
    ip_set_option(p, SOF_REUSEADDR);                                  /* sonst sperrt eine nachlaufende alte Verbindung den Port */
    tcp_setprio(p, TCP_PRIO_MIN);                                     /* gilt auch fuer angenommene Verbindungen */
    if (tcp_bind(p, IP_ANY_TYPE, MB_TCP_PORT) != ERR_OK || (l = tcp_listen(p)) == NULL) {
        (void)tcp_close(p);
        return;
    }
    tcp_accept(l, on_accept);
    m.lis = l;
    m.st.listening = 1u;
}

void modbus_tcp_start(const mb_values_t *v, led_ctl_t *led, restart_ctl_t *restart, txp_ctl_t *txp)
{
    modbus_tcp_stop();
    memset(&m, 0, sizeof m);
    m.v = v;
    m.led = led;
    m.restart = restart;
    m.txp = txp;
    m.on = 1u;
}

void modbus_tcp_step(uint32_t now_ms)
{
    uint32_t i;

    if (!m.on) {
        return;
    }
    if (m.lis == NULL && (!m.tried || now_ms - m.t_try >= MB_TCP_RETRY_MS)) {
        m.tried = 1u;
        m.t_try = now_ms;
        open_port();
    }
    for (i = 0u; i < MB_TCP_CONNS; i++) {
        conn_t *c = &m.c[i];

        if (c->pcb != NULL && (now_ms - c->t_rx >= MB_TCP_IDLE_MS || (c->n != 0u && now_ms - c->t_part >= MB_TCP_PARTIAL_MS))) {
            drop(c);
        }
    }
}

void modbus_tcp_stop(void)
{
    uint32_t i;

    if (!m.on) {
        return;
    }
    m.on = 0u;
    for (i = 0u; i < MB_TCP_CONNS; i++) {
        if (m.c[i].pcb != NULL) {
            tcp_abort(release(&m.c[i]));
        }
    }
    if (m.lis != NULL) {
        (void)tcp_close(m.lis);
        m.lis = NULL;
    }
    m.st.listening = 0u;
}
