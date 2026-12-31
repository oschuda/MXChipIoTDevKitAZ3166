/* ip_port.c - siehe ip_port.h */
#include <stddef.h>
#include <string.h>
#include "ip_port.h"
#include "modbus_tcp.h"
#include "lwip/apps/mqtt_priv.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/etharp.h"
#include "lwip/ethip6.h"
#include "lwip/init.h"
#include "lwip/mem.h"
#include "lwip/memp.h"
#include "lwip/mld6.h"
#include "lwip/nd6.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/stats.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"

enum { M_IDLE = 0, M_ADDR, M_DNS, M_CONNECT, M_UP, M_FAIL };

static struct {
    uint32_t       now;
    uint8_t        ready;               /* lwIP initialisiert */
    uint8_t        up;
    uint8_t        mode;                /* CFG_IP_* */
    uint8_t        v6;                  /* 1 = IPv6 eingeschaltet */
    ip4_addr_t     ip, mask, gw, dns;
    ip_send_t      send;
    void          *ctx;
    const char    *client_id;
    char           user[CFG_USER_MAX + 1u];
    char           pass[CFG_PASS_MAX + 1u];

    struct netif   nif;
    struct dhcp    dhcp;
    struct pbuf   *rx[IP_RX_QUEUE];
    uint32_t       rx_n;
    struct pbuf   *tx[IP_TX_QUEUE];     /* Modbus steht immer hinten */
    uint32_t       tx_n;
    uint8_t        frame[IP_FRAME_MAX];
    ip_stats_t     st;

    mqtt_client_t  client;
    const mqtt_broker_t *broker;
    uint32_t       gen;                 /* macht spaete Antworten der Namensaufloesung ungueltig */
    uint8_t        m;

    const char    *filter, *filter2, *filter3;
    ip_cmd_t       cmd;
    void          *cmd_ctx;
    char           cmd_topic[MQTT_TOPIC_MAX + 1u];
    uint8_t        cmd_buf[IP_CMD_MAX];
    uint32_t       cmd_n;
    uint8_t        cmd_skip;            /* laufende Nachricht ist kein brauchbarer Befehl */
} g;

u32_t sys_now(void) { return g.now; }

/* --- Rahmen --- */

static int send_now(struct pbuf *p)
{
    uint16_t n = pbuf_copy_partial(p, g.frame, IP_FRAME_MAX, 0);
    int      rc = g.send(g.ctx, g.frame, n);

    if (rc == 0) {
        g.st.tx++;
    } else if (rc < 0) {
        g.st.tx_dropped++;
    }
    return rc;
}

static int is_v6(uint8_t hi, uint8_t lo) { return hi == 0x86u && lo == 0xDDu; }

static void shift(struct pbuf **q, uint32_t *n)
{
    (*n)--;
    memmove(&q[0], &q[1], *n * sizeof q[0]);
}

/* Rahmen des Modbus-Servers? (IPv4 oder IPv6, TCP, Absenderport 502) */
static int is_modbus(const struct pbuf *p)
{
    int      v6 = is_v6(pbuf_get_at(p, 12u), pbuf_get_at(p, 13u));
    uint16_t at = (uint16_t)(v6 ? 54u : 14u + (pbuf_get_at(p, 14u) & 15u) * 4u);

    return (v6 || (pbuf_get_at(p, 12u) == 8u && pbuf_get_at(p, 13u) == 0u)) && pbuf_get_at(p, v6 ? 20u : 23u) == 6u &&
           ((uint32_t)pbuf_get_at(p, at) << 8 | pbuf_get_at(p, (uint16_t)(at + 1u))) == MB_TCP_PORT;
}

/* Ohne Sendeguthaben des Chips warten hoechstens IP_TX_QUEUE Rahmen. Alles andere geht dort vor Modbus und verdraengt es,
 * sonst nimmt Modbus-Last bei schlechtem Funk MQTT die Plaetze weg. Verdraengtes wiederholt TCP. */
static err_t link_output(struct netif *nif, struct pbuf *p)
{
    struct pbuf *q;
    uint32_t     at;

    (void)nif;
    if (!g.up || p->tot_len > IP_FRAME_MAX) {
        g.st.tx_dropped++;
        return ERR_IF;
    }
    if (g.tx_n == 0u && send_now(p) <= 0) {
        return ERR_OK;                          /* verworfene Rahmen wiederholt das Protokoll darueber */
    }
    at = g.tx_n;
    if (!is_modbus(p)) {
        while (at != 0u && is_modbus(g.tx[at - 1u])) {
            at--;
        }
        if (g.tx_n == IP_TX_QUEUE && at != g.tx_n) {
            (void)pbuf_free(g.tx[--g.tx_n]);
            g.st.tx_dropped++;
        }
    }
    q = g.tx_n < IP_TX_QUEUE ? pbuf_clone(PBUF_RAW, PBUF_RAM, p) : NULL;
    if (q == NULL) {
        g.st.tx_dropped++;
        return ERR_MEM;
    }
    memmove(&g.tx[at + 1u], &g.tx[at], (g.tx_n - at) * sizeof g.tx[0]);
    g.tx[at] = q;
    g.tx_n++;
    g.st.tx_queued++;
    return ERR_OK;
}

static void flush_tx(void)
{
    while (g.tx_n != 0u && send_now(g.tx[0]) <= 0) {
        (void)pbuf_free(g.tx[0]);
        shift(g.tx, &g.tx_n);
    }
}

static void drop_queues(void)
{
    while (g.tx_n != 0u) {
        (void)pbuf_free(g.tx[--g.tx_n]);
    }
    while (g.rx_n != 0u) {
        (void)pbuf_free(g.rx[--g.rx_n]);
    }
}

void ip_port_rx(const uint8_t *eth, uint16_t len)
{
    struct pbuf *p;

    if (!g.up || len < 14u || len > IP_FRAME_MAX) {
        return;
    }
    if (is_v6(eth[12], eth[13]) && (!g.v6 || memcmp(eth + 6, g.nif.hwaddr, 6u) == 0)) {
        return;                                 /* aus, oder die eigene Nachbarsuche vom Access Point zurueck: saehe wie eine doppelte Adresse aus */
    }
    p = g.rx_n < IP_RX_QUEUE ? pbuf_alloc(PBUF_RAW, len, PBUF_POOL) : NULL;
    if (p == NULL) {
        g.st.rx_dropped++;
        return;
    }
    (void)pbuf_take(p, eth, len);
    g.rx[g.rx_n++] = p;
    g.st.rx++;
}

static void handle_rx(void)
{
    uint32_t     k;
    struct pbuf *p;

    for (k = 0u; k < IP_RX_QUEUE && g.rx_n != 0u; k++) {
        p = g.rx[0];
        shift(g.rx, &g.rx_n);
        if (g.nif.input(p, &g.nif) != ERR_OK) {
            (void)pbuf_free(p);
        }
    }
}

/* --- Adresse --- */

/* Vor netif_set_link_up(): Das stoesst die Frage nach Routern an. Alle Adressen enden auf die MAC-Adresse (EUI-64). */
static void v6_up(void)
{
    g.nif.flags &= (u8_t)~NETIF_FLAG_MLD6;
    netif_set_ip6_autoconfig_enabled(&g.nif, g.v6);
    if (g.v6) {
        g.nif.flags |= NETIF_FLAG_MLD6;
        g.nif.mtu6 = g.nif.mtu;                 /* ein Router im vorigen Netz kann sie verkleinert haben */
        netif_create_ip6_linklocal_address(&g.nif, 1u);
    }
}

static void v6_down(void)
{
    s8_t i;

    for (i = 0; i < LWIP_IPV6_NUM_ADDRESSES; i++) {
        netif_ip6_addr_set_state(&g.nif, i, IP6_ADDR_INVALID);                /* beendet auch die Verbindungen dieser Adresse */
    }
    (void)mld6_stop(&g.nif);
    nd6_cleanup_netif(&g.nif);
}

ip6_state_t ip_port_addr6(uint32_t i, char out[IP6_TEXT])
{
    u8_t s = g.up && i < LWIP_IPV6_NUM_ADDRESSES ? netif_ip6_addr_state(&g.nif, i) : IP6_ADDR_INVALID;

    out[0] = '\0';
    if (ip6_addr_isinvalid(s)) {
        return IP6_NONE;
    }
    (void)ip6addr_ntoa_r(netif_ip6_addr(&g.nif, i), out, (int)IP6_TEXT);
    return ip6_addr_isduplicated(s) ? IP6_DUPLICATE : ip6_addr_isvalid(s) ? IP6_VALID : IP6_CHECKING;
}

static err_t nif_init(struct netif *nif)
{
    nif->name[0] = 'w';
    nif->name[1] = 'l';
    nif->mtu = 1500u;
    nif->hwaddr_len = 6u;
    nif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    nif->output = etharp_output;
    nif->output_ip6 = ethip6_output;
    nif->linkoutput = link_output;
    return ERR_OK;
}

static void link_change(int up, const uint8_t *mac)
{
    ip_addr_t dns;

    if (up) {
        memcpy(g.nif.hwaddr, mac, 6u);
        g.up = 1u;
        v6_up();
        netif_set_link_up(&g.nif);
        if (g.mode == CFG_IP_STATIC) {
            netif_set_addr(&g.nif, &g.ip, &g.mask, &g.gw);
            ip_addr_copy_from_ip4(dns, g.dns);
            dns_setserver(0u, &dns);
        } else {
            (void)dhcp_start(&g.nif);
        }
        return;
    }
    g.up = 0u;                                  /* ab hier geht nichts mehr hinaus, auch keine DHCP-Freigabe */
    if (g.mode == CFG_IP_DHCP) {
        dhcp_release_and_stop(&g.nif);
    }
    netif_set_link_down(&g.nif);
    netif_set_addr(&g.nif, IP4_ADDR_ANY4, IP4_ADDR_ANY4, IP4_ADDR_ANY4);     /* beendet auch alte TCP-Verbindungen */
    v6_down();
    etharp_cleanup_netif(&g.nif);               /* das naechste Netz kann dieselben Adressen anders vergeben */
    dns_setserver(0u, NULL);
    dns_setserver(1u, NULL);
    drop_queues();
}

int ip_port_has_addr(void) { return g.up && !ip4_addr_isany_val(*netif_ip4_addr(&g.nif)); }

void ip_port_addr(uint8_t out[4])
{
    memcpy(out, netif_ip4_addr(&g.nif), 4u);
}

void ip_port_info(uint8_t out[16])
{
    memcpy(out, netif_ip4_addr(&g.nif), 4u);
    memcpy(out + 4, netif_ip4_netmask(&g.nif), 4u);
    memcpy(out + 8, netif_ip4_gw(&g.nif), 4u);
    memcpy(out + 12, ip_2_ip4(dns_getserver(0u)), 4u);
}

const ip_stats_t *ip_port_stats(void) { return &g.st; }

void ip_port_buffers(ip_buffers_t *b)
{
    memset(b, 0, sizeof *b);
    b->heap_size = MEM_SIZE;
    b->rx_size = PBUF_POOL_SIZE;
    if (g.ready) {
        b->heap_max = lwip_stats.mem.max;
        b->heap_err = lwip_stats.mem.err;
        b->rx_max = lwip_stats.memp[MEMP_PBUF_POOL]->max;
        b->rx_err = lwip_stats.memp[MEMP_PBUF_POOL]->err;
        b->seg_err = lwip_stats.memp[MEMP_TCP_SEG]->err;
        b->pcb_err = lwip_stats.memp[MEMP_TCP_PCB]->err;
    }
}

/* --- MQTT --- */

static void failed(ip_mqtt_err_t e)
{
    g.st.mqtt_err = e;
    g.m = M_FAIL;
}

/* Befehle: erst Topic, dann der Inhalt in einem oder mehreren Stuecken */
static void on_pub(void *arg, const char *topic, u32_t total)
{
    size_t n = strlen(topic);

    (void)arg;
    g.cmd_n = 0u;
    g.cmd_skip = 1u;
    if ((g.client.rx_buffer[0] & 1u) == 0u && total <= IP_CMD_MAX && n <= MQTT_TOPIC_MAX) {       /* Bit 0: retained */
        memcpy(g.cmd_topic, topic, n + 1u);
        g.cmd_skip = 0u;
    }
}

static void on_data(void *arg, const u8_t *data, u16_t len, u8_t flags)
{
    (void)arg;
    if (len > IP_CMD_MAX - g.cmd_n) {
        g.cmd_skip = 1u;
    } else if (!g.cmd_skip && len != 0u) {
        memcpy(g.cmd_buf + g.cmd_n, data, len);
        g.cmd_n += len;
    }
    if ((flags & MQTT_DATA_FLAG_LAST) != 0u) {
        if (!g.cmd_skip && g.cmd != NULL && g.cmd(g.cmd_ctx, g.cmd_topic, g.cmd_buf, g.cmd_n) == 0) {
            g.st.cmd_ok++;
        } else {
            g.st.cmd_bad++;
        }
        g.cmd_skip = 1u;
        g.cmd_n = 0u;
    }
}

static void on_suback(void *arg, err_t e)
{
    if (g.m == M_UP) {
        *(ip_sub_t *)arg = e == ERR_OK ? IP_SUB_OK : IP_SUB_REFUSED;          /* kein Grund zu trennen */
    }
}

static void on_mqtt(mqtt_client_t *c, void *arg, mqtt_connection_status_t s)
{
    (void)arg;
    if (s == MQTT_CONNECT_ACCEPTED) {
        g.m = M_UP;
        g.st.mqtt_err = IP_MQTT_NONE;
        if (g.filter != NULL) {
            g.cmd_skip = 1u;
            g.cmd_n = 0u;
            mqtt_set_inpub_callback(c, on_pub, on_data, NULL);
            g.st.sub = mqtt_subscribe(c, g.filter, 1u, on_suback, &g.st.sub) == ERR_OK ? IP_SUB_WAIT : IP_SUB_REFUSED;
            if (g.filter2 != NULL) {
                g.st.sub2 = mqtt_subscribe(c, g.filter2, 1u, on_suback, &g.st.sub2) == ERR_OK ? IP_SUB_WAIT : IP_SUB_REFUSED;
            }
            if (g.filter3 != NULL) {
                g.st.sub3 = mqtt_subscribe(c, g.filter3, 1u, on_suback, &g.st.sub3) == ERR_OK ? IP_SUB_WAIT : IP_SUB_REFUSED;
            }
        }
    } else if (g.m == M_UP) {
        failed(IP_MQTT_LOST);
    } else if (s == MQTT_CONNECT_REFUSED_USERNAME_PASS || s == MQTT_CONNECT_REFUSED_NOT_AUTHORIZED_) {
        failed(IP_MQTT_LOGIN);
    } else {
        failed(s < MQTT_CONNECT_DISCONNECTED ? IP_MQTT_REFUSED : IP_MQTT_TCP);
    }
}

static void mq_open(const ip_addr_t *a)
{
    struct mqtt_connect_client_info_t i;

    memset(&i, 0, sizeof i);
    i.client_id = g.client_id;
    i.client_user = g.user[0] != '\0' ? g.user : NULL;
    i.client_pass = g.pass[0] != '\0' ? g.pass : NULL;
    i.keep_alive = IP_MQTT_KEEPALIVE_S;
    i.will_topic = g.broker->avail;
    i.will_msg = "offline";
    i.will_qos = 1u;
    i.will_retain = 1u;
    g.m = M_CONNECT;
    if (mqtt_client_connect(&g.client, a, g.broker->port, on_mqtt, NULL, &i) != ERR_OK) {
        failed(IP_MQTT_TCP);
    }
}

static void on_dns(const char *name, const ip_addr_t *a, void *arg)
{
    (void)name;
    if (g.m != M_DNS || (uint32_t)(uintptr_t)arg != g.gen) {
        return;                                 /* Antwort auf einen abgebrochenen Versuch */
    }
    if (a == NULL) {
        failed(IP_MQTT_DNS);
    } else {
        mq_open(a);
    }
}

static void mqtt_progress(void)
{
    ip_addr_t a;
    uint8_t   lit[4];
    err_t     e;

    if (g.m != M_ADDR || !ip_port_has_addr()) {
        return;
    }
    if (cfg_parse_ip(g.broker->host, lit)) {
        IP_ADDR4(&a, lit[0], lit[1], lit[2], lit[3]);
        mq_open(&a);
        return;
    }
    g.m = M_DNS;
    e = dns_gethostbyname_addrtype(g.broker->host, &a, on_dns, (void *)(uintptr_t)g.gen,
                                   LWIP_DNS_ADDRTYPE_IPV4);       /* MQTT laeuft immer ueber IPv4 */
    if (e == ERR_OK) {
        mq_open(&a);
    } else if (e != ERR_INPROGRESS) {
        failed(IP_MQTT_DNS);
    }
}

static int mq_start(void *ctx, const mqtt_broker_t *b)
{
    (void)ctx;
    mqtt_disconnect(&g.client);
    g.broker = b;
    g.gen++;
    g.st.mqtt_err = IP_MQTT_NONE;
    g.m = M_ADDR;
    return 0;
}

static int mq_poll(void *ctx)
{
    (void)ctx;
    return g.m == M_UP ? MQTT_CONN_OK : g.m == M_FAIL || g.m == M_IDLE ? MQTT_CONN_FAIL : MQTT_CONN_PENDING;
}

static int mq_is_connected(void *ctx)
{
    (void)ctx;
    return g.m == M_UP && ip_port_has_addr() && mqtt_client_is_connected(&g.client);
}

static void on_puback(void *arg, err_t e)
{
    (void)arg;
    if (e == ERR_OK) {
        g.st.acked++;
    } else if (g.m == M_UP) {
        failed(IP_MQTT_LOST);                   /* Config oder "online" fehlt beim Broker: neu verbinden sendet alles erneut */
    }
}

static int mq_publish(void *ctx, const char *topic, const uint8_t *payload, uint32_t len, int retain)
{
    (void)ctx;
    if (g.m != M_UP || len > MQTT_PAYLOAD_MAX) {
        return -1;
    }
    return mqtt_publish(&g.client, topic, payload, (u16_t)len, retain ? 1u : 0u, retain ? 1u : 0u,
                        retain ? on_puback : NULL, NULL) == ERR_OK ? 0 : -1;
}

/* Ohne MQTT-DISCONNECT: Der Broker veroeffentlicht dann den letzten Willen "offline". */
static void mq_close(void *ctx)
{
    (void)ctx;
    if (g.st.mqtt_err == IP_MQTT_NONE && g.m != M_IDLE && g.m != M_UP) {        /* Frist des Automaten abgelaufen */
        g.st.mqtt_err = g.m == M_ADDR ? IP_MQTT_NO_ADDR : g.m == M_DNS ? IP_MQTT_DNS : IP_MQTT_TCP;
    }
    g.m = M_IDLE;
    g.st.sub = g.st.sub2 = g.st.sub3 = IP_SUB_NONE;
    g.gen++;
    mqtt_disconnect(&g.client);
}

const mqtt_port_t ip_port_mqtt = { NULL, mq_start, mq_poll, mq_is_connected, mq_publish, mq_close };

/* --- Ablauf --- */

void ip_port_start(const edge_config_t *c, const char *client_id, ip_send_t send, void *ctx)
{
    if (!g.ready) {
        lwip_init();
        (void)netif_add(&g.nif, NULL, NULL, NULL, NULL, nif_init, ethernet_input);
        netif_set_default(&g.nif);
        netif_set_up(&g.nif);
        dhcp_set_struct(&g.nif, &g.dhcp);
        g.ready = 1u;
    }
    ip_port_stop();
    memset(&g.st, 0, sizeof g.st);
    g.mode = c->ip_mode;
    g.v6 = (c->options & CFG_OPT_IPV6) != 0u;
    memcpy(&g.ip, c->ip, 4u);
    memcpy(&g.mask, c->mask, 4u);
    memcpy(&g.gw, c->gw, 4u);
    memcpy(&g.dns, c->dns, 4u);
    memcpy(g.user, c->user, sizeof g.user);
    memcpy(g.pass, c->pass, sizeof g.pass);
    g.client_id = client_id;
    g.send = send;
    g.ctx = ctx;
}

void ip_port_commands(const char *filter, const char *filter2, const char *filter3, ip_cmd_t cb, void *ctx)
{
    g.filter = filter;
    g.filter2 = filter2;
    g.filter3 = filter3;
    g.cmd = cb;
    g.cmd_ctx = ctx;
}

void ip_port_step(uint32_t now_ms, int up, const uint8_t mac[6])
{
    g.now = now_ms;
    if (!g.ready) {
        return;
    }
    if (g.send == NULL) {                       /* beendet: nur alte TCP-Verbindungen auslaufen lassen */
        sys_check_timeouts();
        return;
    }
    if ((up != 0) != (g.up != 0u)) {
        link_change(up, mac);
    }
    handle_rx();
    sys_check_timeouts();
    mqtt_progress();
    if (g.up) {
        flush_tx();
    }
}

/* Freier Heap von lwIP: Dort stehen noch gesendete Segmente, auch das CONNECT mit dem Kennwort des Brokers. Vom groessten
 * Stueck abwaerts belegt, passt jede Anforderung genau in eine Luecke; so bleibt kein Rest unberuehrt. */
static void wipe_heap(void)
{
    struct hole { struct hole *next; } *list = NULL, *p;
    uint32_t n;
#if LWIP_STATS
    struct stats_mem keep = lwip_stats.mem;     /* zaehlt nicht als Verbrauch der Anwendung */
#endif

    for (n = MEM_SIZE; n >= MEM_ALIGNMENT; ) {
        p = mem_malloc((mem_size_t)n);
        if (p == NULL) {
            n -= MEM_ALIGNMENT;
            continue;
        }
        cfg_wipe(p, n);
        p->next = list;
        list = p;
    }
    while (list != NULL) {
        p = list;
        list = p->next;
        mem_free(p);
    }
#if LWIP_STATS
    lwip_stats.mem = keep;
#endif
}

void ip_port_stop(void)
{
    if (!g.ready) {
        return;
    }
    mq_close(NULL);
    if (g.up) {
        link_change(0, NULL);
    }
    cfg_wipe(g.user, sizeof g.user);
    cfg_wipe(g.pass, sizeof g.pass);
    cfg_wipe(g.client.output.buf, sizeof g.client.output.buf);
    cfg_wipe(g.frame, sizeof g.frame);
    wipe_heap();                                /* nach link_change(): alte Verbindungen halten dann nichts mehr fest */
    g.send = NULL;
    g.filter = g.filter2 = g.filter3 = NULL;
    g.cmd = NULL;
}
