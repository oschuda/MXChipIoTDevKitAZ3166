/* edge_net.c - siehe edge_net.h */
#include <stddef.h>
#include <string.h>
#include "discovery.h"
#include "edge_net.h"

static int  w_init(void *x)     { return ((bcm_drv_t *)x)->bus.power != NULL ? 0 : -1; }
static int  w_start(void *x, const wifi_cred_t *c) { return bcm_drv_join(x, c->ssid, c->psk); }
static int  w_poll(void *x)     { return bcm_drv_join_status(x); }
static int  w_is_up(void *x)    { return bcm_drv_is_up(x); }
static void w_leave(void *x)    { bcm_drv_leave(x); }

static int  rng(void *x, uint8_t *out, uint32_t len) { (void)x; return edge_random(out, len); }

static void on_eth(void *ctx, const uint8_t *eth, uint16_t len)
{
    (void)ctx;
    ip_port_rx(eth, len);
}

static int send_eth(void *ctx, const uint8_t *eth, uint16_t len)
{
    int rc = bcm_drv_send(ctx, eth, len);

    return rc == 0 ? 0 : rc == BCM_E_CREDIT ? 1 : -1;
}

typedef char node_len_matches[(DISCOVERY_NODE_MAX == CFG_NODE_MAX) ? 1 : -1];
typedef char opt_bits_match[(DISC_OPT_SGP30 == CFG_OPT_GAS && DISC_OPT_MGAS == CFG_OPT_MGAS) ? 1 : -1];

/* Topic ".../led/<name>/set", ".../sys/reboot/set" oder ".../sys/txpower/set" */
static int on_command(void *ctx, const char *topic, const uint8_t *data, uint32_t len)
{
    edge_net_t *n = ctx;
    size_t      base = strlen(n->disc.led_base), t = strlen(topic);

    if (n->restart_topic[0] != '\0' && strcmp(topic, n->restart_topic) == 0) {
        return restart_mqtt(&n->shared->restart, n->shared->values.uptime_s, data, len) == RS_OK ? 0 : -1;
    }
    if (n->txp_topic[0] != '\0' && strcmp(topic, n->txp_topic) == 0) {
        return txp_mqtt(&n->shared->txp, n->shared->values.uptime_s, data, len) == TXP_OK ? 0 : -1;
    }
    if (t < base + 4u || memcmp(topic, n->disc.led_base, base) != 0 || memcmp(topic + t - 4u, "/set", 4u) != 0) {
        return -1;
    }
    return led_ctl_command(&n->shared->led, topic + base, (uint32_t)(t - base - 4u), data, len);
}

/* Geaenderte LED-Zustaende einreihen, nach jedem Verbinden alle. Ein Platz der FIFO bleibt fuer "offline" frei. */
static void announce_leds(edge_net_t *n)
{
    char     topic[MQTT_TOPIC_MAX + 1u], text[LED_TEXT_MAX];
    uint32_t i, len, c = net_mqtt_connects(&n->net);

    if (net_mqtt_state(&n->net) != MQTT_ST_CONNECTED || n->announced != c) {
        return;
    }
    n->led_due |= n->led_seen != c ? (1u << LED_ITEMS) - 1u : led_ctl_diff(&n->led_sent, &n->shared->led);
    n->led_seen = c;
    n->led_sent = n->shared->led;
    for (i = 0u; i < LED_ITEMS; i++) {
        if ((n->led_due & 1u << i) == 0u || mqtt_outbox_count(&n->net.mqtt) + 1u >= MQTT_OUTBOX_N) {
            continue;
        }
        strcpy(topic, n->disc.led_base);
        strcat(topic, led_ctl_name((led_item_t)i));
        len = led_ctl_text(&n->shared->led, (led_item_t)i, text);
        if (net_enqueue(&n->net, topic, (const uint8_t *)text, len, 1) == 0) {
            n->led_due &= ~(1u << i);
        }
    }
}

/* Zustand der Sendeleistung melden: bei Aenderungen (hoechstens einmal je Sekunde), nach jedem Verbinden und im Prueffenster
 * regelmaessig. Auf die Quittung des Brokers kommt es dort an. */
static void announce_txp(edge_net_t *n, uint32_t now_ms)
{
    const txp_ctl_t *t = &n->shared->txp;
    char             topic[MQTT_TOPIC_MAX + 1u], text[TXP_TEXT_MAX];
    uint32_t         len, c = net_mqtt_connects(&n->net), age = now_ms - n->t_txp;

    if (net_mqtt_state(&n->net) != MQTT_ST_CONNECTED || n->announced != c || mqtt_outbox_count(&n->net.mqtt) + 1u >= MQTT_OUTBOX_N) {
        return;
    }
    if (n->txp_seen == c && (n->txp_rev == t->rev || age < 1000u) && (t->state != TXP_PROBING || age < TXP_BEAT_MS)) {
        return;
    }
    strcpy(topic, n->disc.led_base);
    strcpy(topic + strlen(topic) - 4u, "sys/txpower");
    len = txp_text(t, text);
    if (net_enqueue(&n->net, topic, (const uint8_t *)text, len, 1) == 0) {
        n->txp_seen = c;
        n->txp_rev = t->rev;
        n->t_txp = now_ms;
    }
}

static void txp_run(edge_net_t *n, uint32_t now_ms)
{
    txp_ctl_t *t = &n->shared->txp;
    txp_in_t   in;

    if (!t->mqtt && !t->modbus) {
        return;                                 /* ausgeschaltet: Der Treiber behaelt seinen Startwert */
    }
    in.link = bcm_drv_is_up(&n->drv) != 0;
    in.ok = in.link && (!n->mqtt_on || net_mqtt_state(&n->net) == MQTT_ST_CONNECTED);
    in.drv = (int8_t)bcm_drv_tx_status(&n->drv);
    in.read = n->drv.tx_read;
    in.acks = ip_port_stats()->acked + modbus_tcp_stats()->acked;
    (void)bcm_drv_set_tx(&n->drv, txp_step(t, now_ms, &in));
    announce_txp(n, now_ms);
}

int edge_net_start(edge_net_t *n, const bcm_bus_t *bus, const edge_blob_t *blob, const edge_config_t *c, edge_shared_t *shared)
{
    bcm_config_t d;

    edge_net_stop(n);
    if (cfg_check(c) != CFG_OK) {
        return EDGE_NET_CONFIG;
    }
    if (discovery_build_ex(&n->disc, c->node, c->options & (CFG_OPT_GAS | CFG_OPT_MGAS)) != 0) {
        return EDGE_NET_CONFIG;                 /* Knotenkennung unbrauchbar fuer Topics */
    }
    memset(&d, 0, sizeof d);
    d.fw = blob->fw;
    d.fw_len = blob->fw_len;
    d.nvram = blob->nvram;
    d.nvram_len = blob->nvram_len;
    d.verify = 1u;
    d.net = 1u;
    d.ipv6 = (c->options & CFG_OPT_IPV6) != 0u;
    if ((c->mac[0] | c->mac[1] | c->mac[2] | c->mac[3] | c->mac[4] | c->mac[5]) != 0u) {
        d.mac_set = 1u;
        memcpy(d.mac, c->mac, 6u);
    }
    d.on_eth = on_eth;
    d.rng = rng;
    memcpy(d.country, c->country, 3u);
    d.tx_dbm = c->tx_dbm;
    if (bcm_drv_init(&n->drv, bus, &d) != 0) {
        return EDGE_NET_DRIVER;
    }
    n->wifi.ctx = &n->drv;
    n->wifi.init = w_init;
    n->wifi.join_start = w_start;
    n->wifi.join_poll = w_poll;
    n->wifi.is_up = w_is_up;
    n->wifi.leave = w_leave;
    net_init(&n->net);
    (void)net_set_wifi_credentials(&n->net, c->ssid, c->psk);                       /* beides ist schon geprueft */
    if ((c->options & CFG_OPT_MQTT_OFF) == 0u) {
        n->mqtt_on = 1u;
        (void)net_set_mqtt_broker(&n->net, c->host, c->port, n->disc.avail_topic);  /* ohne Broker bleibt MQTT aus */
    }
    n->shared = shared;
    ip_port_start(c, n->disc.node, send_eth, &n->drv);
    strcpy(n->led_filter, n->disc.led_base);
    strcat(n->led_filter, "+/set");
    shared->restart.on = (c->options & CFG_OPT_RESTART) != 0u;
    if (shared->restart.on) {
        strcpy(n->restart_topic, n->disc.led_base);                                 /* endet auf "led/" */
        strcpy(n->restart_topic + strlen(n->restart_topic) - 4u, "sys/reboot/set");
    }
    txp_begin(&shared->txp, n->drv.tx_max, n->mqtt_on && (c->options & CFG_OPT_TXP_MQTT) != 0u,
              (c->options & CFG_OPT_MODBUS) != 0u && (c->options & CFG_OPT_TXP_MODBUS) != 0u);
    if (shared->txp.mqtt) {
        strcpy(n->txp_topic, n->disc.led_base);
        strcpy(n->txp_topic + strlen(n->txp_topic) - 4u, "sys/txpower/set");
    }
    ip_port_commands(n->led_filter, shared->restart.on ? n->restart_topic : NULL, shared->txp.mqtt ? n->txp_topic : NULL, on_command, n);
    if ((c->options & CFG_OPT_MODBUS) != 0u) {
        modbus_tcp_start(&shared->values, &shared->led, &shared->restart, &shared->txp);
    }
    net_enable(&n->net);
    n->running = 1u;
    return 0;
}

void edge_net_step(edge_net_t *n, uint32_t now_ms)
{
    if (!n->running) {
        return;
    }
    bcm_drv_step(&n->drv, now_ms);
    ip_port_step(now_ms, bcm_drv_is_up(&n->drv), n->drv.mac);
    modbus_tcp_step(now_ms);
    net_tick(&n->net, now_ms, &n->wifi, &ip_port_mqtt);
    (void)net_announce_pending(&n->net, &n->announced, discovery_messages(&n->disc), n->disc.count);
    announce_leds(n);
    txp_run(n, now_ms);
}

int edge_net_state(edge_net_t *n, const uint8_t *json, uint32_t len)
{
    return n->running ? net_queue(&n->net, n->disc.state_topic, json, len) : -1;
}

int edge_net_say(edge_net_t *n, const char *name, const uint8_t *data, uint32_t len, uint32_t room)
{
    char     topic[MQTT_TOPIC_MAX + 1u];
    uint32_t c = net_mqtt_connects(&n->net);

    if (!n->running || net_mqtt_state(&n->net) != MQTT_ST_CONNECTED || n->announced != c || mqtt_outbox_count(&n->net.mqtt) + room > MQTT_OUTBOX_N) {
        return -1;
    }
    strcpy(topic, n->disc.led_base);
    strcpy(topic + strlen(topic) - 4u, name);
    return net_enqueue(&n->net, topic, data, len, 0);
}

void edge_net_stop(edge_net_t *n)
{
    if (n->running) {
        modbus_tcp_stop();                      /* solange die Verbindung noch steht */
        net_disable(&n->net, &n->wifi, &ip_port_mqtt);
        ip_port_stop();
        bcm_drv_off(&n->drv);                   /* ohne Wirkung, wenn gesperrt: Dann ist der Chip schon aus */
    }
    cfg_wipe(n, (uint32_t)sizeof *n);
}

void edge_net_unlock(edge_net_t *n)
{
    if (n->running) {
        bcm_drv_lock_reset(&n->drv);
    }
}
