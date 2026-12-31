/*
 * test_edge_net.c - Netzbetrieb als Ganzes: Konfiguration, WLAN-Treiber gegen den simulierten Chip, lwIP und MQTT gegen
 * das simulierte Netz (net_sim). Deterministisch: Zeit und Zufall kommen aus dem Test. Kein Board, kein echtes Netz.
 * Alle Namen, Adressen und Kennwoerter sind erfunden oder fuer Dokumentation reserviert.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chip_sim.h"
#include "discovery.h"
#include "edge_net.h"
#include "lwip/dns.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/stats.h"
#include "net_sim.h"
#include "sim_ap.h"

static int g_fail, g_pass;
static const char *g_case = "";
#define CHECK(c) do { if (c) g_pass++; else { if (g_fail++ < 40) printf("FAIL %s: %s (Zeile %d)\n", g_case, #c, __LINE__); } } while (0)

#define FW_LEN 213732u
#define NV_LEN 1066u
#define SSID   "TESTNETZ"
#define PSK    "testpass123"
#define BPW    "brokerpass456"

static uint8_t     g_fw[FW_LEN], g_nv[NV_LEN];
static chip_sim_t  g_s;
static sim_ap_t    g_ap;
static net_sim_t   g_l;
static edge_net_t  g_n;
static edge_shared_t g_sh;
static uint32_t    g_now, g_t0, g_rnd, g_states;
static uint32_t    g_secret;        /* Rahmen mit WLAN-Kennwort, oder Broker-Kennwort ausserhalb von CONNECT */
static uint32_t    g_state_ms;      /* so oft meldet die Anwendung Messwerte, 0 = nie */

uint32_t edge_rand(void)
{
    g_rnd ^= g_rnd << 13; g_rnd ^= g_rnd >> 17; g_rnd ^= g_rnd << 5;
    return g_rnd * 0x9E3779B1u;
}
int edge_random(uint8_t *out, uint32_t len) { while (len-- != 0u) *out++ = (uint8_t)(edge_rand() >> 13); return 0; }
void edge_net_assert(const char *msg) { printf("ASSERT in lwIP (%s): %s\n", g_case, msg); exit(2); }

static int has(const void *p, size_t n, const char *s)
{
    size_t i, l = strlen(s);

    for (i = 0; i + l <= n; i++) if (memcmp((const char *)p + i, s, l) == 0) return 1;
    return 0;
}
static void from_chip(void *ctx, const uint8_t *e, uint32_t len)
{
    if (has(e, len, PSK) || has(e, len, SSID)) g_secret++;
    if (has(e, len, BPW) && !(len > 60u && e[54] == 0x10u)) g_secret++;
    net_sim_eth(ctx, e, len);
}
static int to_chip(void *ctx, const uint8_t *e, uint32_t len, uint32_t delay) { return chip_sim_eth(ctx, e, len, delay); }

static bcm_bus_t bus(void)
{
    bcm_bus_t b;

    b.ctx = &g_s; b.power = chip_sim_power; b.enumerate = chip_sim_enumerate; b.write = chip_sim_write; b.read = chip_sim_read; b.irq = chip_sim_irq;
    return b;
}
static edge_config_t conf(void)
{
    edge_config_t c;

    memset(&c, 0, sizeof c);
    strcpy(c.node, "edge-test1");
    memcpy(c.country, "DE", 3u);
    c.tx_dbm = 20;
    strcpy(c.ssid, SSID); strcpy(c.psk, PSK); strcpy(c.host, "broker.example"); strcpy(c.user, "edge"); strcpy(c.pass, BPW);
    c.port = 1883u;
    c.ip_mode = CFG_IP_DHCP;
    return c;
}
static void ip4(uint8_t *o, uint32_t v) { o[0] = (uint8_t)(v >> 24); o[1] = (uint8_t)(v >> 16); o[2] = (uint8_t)(v >> 8); o[3] = (uint8_t)v; }
static edge_config_t fixed(const char *host)
{
    edge_config_t c = conf();

    strcpy(c.host, host);
    c.ip_mode = CFG_IP_STATIC;
    ip4(c.ip, NS_DEV); ip4(c.mask, 0xFFFFFF00u); ip4(c.gw, NS_ROUTER); ip4(c.dns, NS_ROUTER);
    return c;
}
static int start(const edge_config_t *c)
{
    static const edge_blob_t blob = { g_fw, FW_LEN, g_nv, NV_LEN };
    bcm_bus_t b = bus();

    return edge_net_start(&g_n, &b, &blob, c, &g_sh);
}
/* Neuer Lauf: frischer Chip, frisches Netz. lwIP selbst laeuft ueber alle Faelle hinweg weiter, wie im Dauerbetrieb. */
static void world(const char *name)
{
    g_case = name;
    edge_net_stop(&g_n);
    memset(&g_sh, 0, sizeof g_sh);
    led_ctl_init(&g_sh.led);
    chip_sim_init(&g_s);
    g_s.fw = g_fw; g_s.fw_len = FW_LEN; g_s.nvram = g_nv; g_s.nvram_len = NV_LEN; g_s.ap_ssid = SSID; g_s.ap_psk = PSK;
    sim_ap_attach(&g_ap, &g_s);
    net_sim_init(&g_l, to_chip, &g_s, g_s.mac);
    g_l.user = "edge"; g_l.pass = BPW;
    g_s.on_eth = from_chip; g_s.eth_ctx = &g_l;
    g_secret = g_states = 0u;
    g_state_ms = 5000u;
    chip_sim_time(&g_s, g_now);
    net_sim_time(&g_l, g_now);
    g_t0 = g_now;
}
static int mc_busy(void)
{
    uint32_t i;

    for (i = 0; i < NS_MC; i++) if (g_l.mc[i].st == 1 || g_l.mc[i].st == 3 || (g_l.mc[i].st == 2 && g_l.mc[i].out_n != 0u)) return 1;
    return 0;
}
static void run(uint32_t ms)        /* 1 ms je Durchlauf, solange etwas unterwegs ist, sonst 10 ms */
{
    uint32_t end = g_now + ms, i, dt;
    char     j[40];

    while (g_now != end) {
        dt = g_s.q_n != 0u || g_l.c.out_n != 0u || mc_busy() || g_n.drv.cmd != 0u || (g_n.drv.state >= BCM_ST_BOOT && g_n.drv.state <= BCM_ST_CONFIG) ? 1u : 10u - (g_now - g_t0) % 10u;
        g_now += dt < end - g_now ? dt : end - g_now;
        chip_sim_time(&g_s, g_now);
        net_sim_time(&g_l, g_now);
        if (g_state_ms != 0u && (g_now - g_t0) % g_state_ms == 0u) {
            (void)snprintf(j, sizeof j, "{\"v\":1,\"t\":21.5,\"h\":%lu}", (unsigned long)++g_states);
            (void)edge_net_state(&g_n, (const uint8_t *)j, (uint32_t)strlen(j));
        }
        for (i = 0; i < (g_n.drv.state < BCM_ST_UP ? 4u : 2u); i++) edge_net_step(&g_n, g_now);
    }
}
static int online(void) { return bcm_drv_is_up(&g_n.drv) && net_mqtt_state(&g_n.net) == MQTT_ST_CONNECTED && g_l.online; }
static uint32_t until_online(uint32_t max)
{
    uint32_t t;

    for (t = 0; t < max && !online(); t += 10u) run(10);
    return t;
}
static int last_is(const char *topic, const char *text, int retain)
{
    uint32_t n = 0;
    uint8_t  r = 0, q = 0;
    const uint8_t *d = net_sim_last(&g_l, topic, &n, &r, &q);

    return d != NULL && n == strlen(text) && memcmp(d, text, n) == 0 && r == retain && q == retain;
}
/* Alles da, was Home Assistant braucht: "online" und beide Configs, retained mit QoS 1 */
static int announced(void)
{
    const net_msg_t *m = discovery_messages(&g_n.disc);
    uint32_t         i, n;
    uint8_t          r, q;
    const uint8_t   *d;

    for (i = 0; i < DISCOVERY_BASE; i++) {
        d = net_sim_last(&g_l, m[i].topic, &n, &r, &q);
        if (d == NULL || n != m[i].len || memcmp(d, m[i].payload, n) != 0 || r != 1u || q != 1u) return 0;
    }
    return last_is("homesphere/edge/edge-test1/availability", "online", 1);
}
static int state_fresh(void)        /* der neueste gesendete Messwert ist hoechstens einen Stand alt */
{
    char     j[40];
    uint32_t i;

    for (i = 0; i < 2u && g_states > i; i++) {
        (void)snprintf(j, sizeof j, "{\"v\":1,\"t\":21.5,\"h\":%lu}", (unsigned long)(g_states - i));
        if (last_is("homesphere/edge/edge-test1/telemetry", j, 0)) return 1;
    }
    return 0;
}
/* Sucht in allen statischen Daten ausser denen der drei Simulatoren, also auch in lwIP und seinem Heap. */
extern char __data_start, _end;
#if defined(__SANITIZE_ADDRESS__)
__attribute__((no_sanitize("address"), no_sanitize("undefined")))      /* liest mit Absicht ueber Objektgrenzen */
#endif
static int left_in_ram(const char *s)
{
    const volatile char *p = &__data_start, *e = &_end;
    uint32_t i;

    for (; p < e; p++) {
        if ((p >= (char *)&g_s && p < (char *)(&g_s + 1)) || (p >= (char *)&g_l && p < (char *)(&g_l + 1)) || (p >= (char *)&g_ap && p < (char *)(&g_ap + 1))) continue;
        for (i = 0; s[i] != '\0' && p + i < e && p[i] == s[i]; i++) { }
        if (s[i] == '\0') return 1;
    }
    return 0;
}
/* Am Ende jedes Falls: keine Regelverstoesse, keine Geheimnisse, nach dem Beenden alles aus und alle Puffer frei */
static void finish(void)
{
    uint32_t i;

    if (g_s.violations != 0u) printf("  %s, Chip: %s\n", g_case, g_s.what);
    if (g_l.violations != 0u) printf("  %s, Netz: %s\n", g_case, g_l.what);
    CHECK(g_s.violations == 0u && g_l.violations == 0u && g_secret == 0u);
    CHECK(g_s.radio_no_country == 0u && g_s.radio_no_limit == 0u);
    edge_net_stop(&g_n);
    CHECK(!g_s.powered && g_n.running == 0u && ip_addr_isany(dns_getserver(0u)));
    CHECK(!left_in_ram(PSK) && !left_in_ram(BPW) && !left_in_ram(SSID));
    for (i = 0; i < 1500u; i++) {               /* beendete TCP-Verbindungen bleiben noch bis zu zwei Minuten (TIME_WAIT) */
        g_now += 100u;
        ip_port_step(g_now, 0, g_s.mac);
    }
    CHECK(lwip_stats.memp[MEMP_PBUF_POOL]->used == 0u && lwip_stats.memp[MEMP_TCP_PCB]->used == 0u && lwip_stats.memp[MEMP_TCP_SEG]->used == 0u);
    CHECK(lwip_stats.mem.used == 0u && lwip_stats.memp[MEMP_UDP_PCB]->used <= 1u);      /* der DNS-Dienst behaelt seinen */
    CHECK(lwip_stats.memp[MEMP_TCP_PCB_LISTEN]->used == 0u && modbus_tcp_stats()->conns == 0u && !modbus_tcp_stats()->listening);
}
static void good(void)
{
    run(8000);
    CHECK(online() && announced() && state_fresh());
}

static uint32_t eth6(uint32_t i)       /* wie viele Adressen den Zustand haben */
{
    char     t[IP6_TEXT];
    uint32_t k, n = 0;

    for (k = 0; k < IP6_ADDRS; k++) n += ip_port_addr6(k, t) == (ip6_state_t)i;
    return n;
}
static int addr6(uint32_t i, ip6_state_t s, const char *text)
{
    char t[IP6_TEXT];

    if (ip_port_addr6(i, t) == s && strcmp(t, text) == 0) return 1;
    printf("  Adresse %lu: %d \"%s\"\n", (unsigned long)i, (int)ip_port_addr6(i, t), t);
    return 0;
}

/* Als Erstes: Die Millisekundenzeit laeuft im Betrieb ueber. Ein spaeterer Sprung dorthin wuerde die Uhren von lwIP zurueckstellen. */
static void n00_wrap(void)
{
    edge_config_t c = conf();

    g_now = 0xFFFFFFFFu - 12000u;
    world("Zeitueberlauf");
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good(); run(60000);
    CHECK(g_now < 100000u && online() && g_l.connects == 1u && state_fresh());
    finish();
}
/* Eigene MAC-Adresse: wird vor dem Einschalten des Funks gesetzt, zurueckgelesen und gilt im Netz */
static void n13_mac(void)
{
    edge_config_t c = conf();
    static const uint8_t m[6] = { 0x02u, 0xEDu, 0x00u, 0x00u, 0x00u, 0x01u };
    uint32_t i;

    world("MAC eigene Adresse");
    memcpy(c.mac, m, 6u);
    net_sim_init(&g_l, to_chip, &g_s, m);                           /* das Netz kennt das Geraet unter der verlangten Adresse */
    g_l.user = "edge"; g_l.pass = BPW;
    CHECK(start(&c) == 0 && until_online(30000) < 10000u);
    good();
    CHECK(g_s.mac_sets == 1u && g_s.mac_sets_after_up == 0u && memcmp(g_s.mac, m, 6u) == 0 && memcmp(g_n.drv.mac, m, 6u) == 0);
    for (i = 0; i < g_s.trace_n; i++) {                              /* Reihenfolge: setzen, zuruecklesen, erst dann Land und Funk */
        if (strcmp(g_s.trace[i].name, "cur_etheraddr") == 0 && g_s.trace[i].set) {
            CHECK(i + 1u < g_s.trace_n && strcmp(g_s.trace[i + 1u].name, "cur_etheraddr") == 0 && !g_s.trace[i + 1u].set &&
                  i + 2u < g_s.trace_n && strcmp(g_s.trace[i + 2u].name, "country") == 0);
        }
    }
    finish();

    world("MAC nicht gesetzt");
    c = conf();
    CHECK(start(&c) == 0 && until_online(30000) < 10000u);
    good();
    CHECK(g_s.mac_sets == 0u);
    for (i = 0; i < g_s.trace_n; i++) CHECK(!(strcmp(g_s.trace[i].name, "cur_etheraddr") == 0 && g_s.trace[i].set));
    finish();

    world("MAC vom Chip nicht uebernommen");
    c = conf(); memcpy(c.mac, m, 6u);
    g_s.mac_refuse = 1;
    CHECK(start(&c) == 0);
    run(30000);
    CHECK(!online() && g_s.mac_sets >= 1u && g_s.ups == 0u && g_n.drv.err == BCM_ERR_MAC && !g_n.drv.mac_ok);
    finish();
}
static void n01_start(void)
{
    edge_config_t c = conf();
    uint32_t      t;

    world("Start mit DHCP");
    CHECK(start(&c) == 0);
    t = until_online(20000);
    printf("  Einschalten bis MQTT verbunden, mit DHCP und DNS: %lu ms simuliert\n", (unsigned long)t);
    CHECK(t < 6000u && g_l.dhcp_acks == 1u && g_l.dns_asks == 1u && g_l.syns == 1u && g_l.connects == 1u);
    CHECK(g_s.qtxpower == 54u && strcmp(g_s.country, "DE") == 0);       /* Wunsch 20 dBm, gekuerzt auf 13,5 */
    CHECK(strcmp(g_l.will_topic, "homesphere/edge/edge-test1/availability") == 0 && strcmp(g_l.will_msg, "offline") == 0);
    good();
    run(120000);
    CHECK(online() && g_l.connects == 1u && state_fresh() && g_l.pubs >= 27u && g_l.wills == 0u);
    g_state_ms = 0u;                            /* ohne Messwerte haelt der Ping die Verbindung */
    run(120000);
    CHECK(online() && g_l.connects == 1u && g_l.pings >= 3u && g_l.pings <= 5u);
    CHECK(ip_port_stats()->mqtt_err == IP_MQTT_NONE && ip_port_stats()->rx_dropped == 0u && ip_port_stats()->tx_dropped == 0u);
    edge_net_stop(&g_n);
    CHECK(edge_net_state(&g_n, (const uint8_t *)"{}", 2u) == -1);
    finish();
}
static void n02_static(void)
{
    edge_config_t c = fixed("192.0.2.7");

    world("feste Adresse, Broker als Adresse");
    CHECK(start(&c) == 0 && until_online(20000) < 6000u && g_l.dhcp_acks == 0u && g_l.dns_asks == 0u);
    good(); finish();
    c = fixed("broker.example");
    c.user[0] = c.pass[0] = '\0';
    world("feste Adresse, Broker als Name, ohne Anmeldung");
    g_l.user = g_l.pass = NULL;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u && g_l.dhcp_acks == 0u && g_l.dns_asks == 1u);
    good(); finish();
}
static void n03_refused(void)
{
    edge_config_t c;
    uint32_t      i;

    for (i = 0; i < 6u; i++) {                  /* ohne gueltige Konfiguration bleibt der Chip aus */
        c = conf();
        if (i == 0u) memset(&c, 0, sizeof c);
        if (i == 1u) c.country[0] = '\0';
        if (i == 2u) c.tx_dbm = 0;
        if (i == 3u) c.psk[4] = '\0';
        if (i == 4u) c.host[0] = '\0';
        if (i == 5u) c.ip_mode = 0u;
        world("Konfiguration unvollstaendig");
        CHECK(start(&c) == EDGE_NET_CONFIG);
        run(1000);
        CHECK(g_s.ops == 0u && g_s.power_ups == 0u);
        finish();
    }
}
/* Stoerung, die den Aufbau verhindert. Danach verschwindet sie, und alles kommt ohne Eingriff zurueck. */
static void n04_blocked(void)
{
    static const struct { const char *n; ip_mqtt_err_t e; } k[] = {
        { "DHCP stumm", IP_MQTT_NO_ADDR }, { "DHCP lehnt ab", IP_MQTT_NO_ADDR }, { "ARP stumm", IP_MQTT_DNS }, { "DNS stumm", IP_MQTT_DNS },
        { "Name unbekannt", IP_MQTT_DNS }, { "Broker stumm", IP_MQTT_TCP }, { "Broker lehnt TCP ab", IP_MQTT_TCP }, { "keine Antwort auf CONNECT", IP_MQTT_TCP },
        { "Broker ueberlastet", IP_MQTT_REFUSED }, { "Broker: nicht berechtigt", IP_MQTT_LOGIN }, { "falsches Broker-Kennwort", IP_MQTT_LOGIN },
        { "falsche Adresse im DNS", IP_MQTT_TCP }
    };
    edge_config_t c = conf();
    uint32_t      i, seen, j;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        world(k[i].n);
        switch (i) {
        case 0: g_l.dhcp_silent = 1; break;
        case 1: g_l.dhcp_nak = 1; break;
        case 2: g_l.arp_silent = 1; break;
        case 3: g_l.dns_silent = 1; break;
        case 4: g_l.dns_fail = 1; break;
        case 5: g_l.tcp_silent = 1; break;
        case 6: g_l.tcp_reset = 1; break;
        case 7: g_l.connack_silent = 1; break;
        case 8: g_l.connack = 3u; break;
        case 9: g_l.connack = 5u; break;
        case 10: g_l.pass = "anderes"; break;
        default: g_l.dns_addr = NS_OTHER; g_l.tcp_reset = 1; break;
        }
        CHECK(start(&c) == 0);
        for (j = 0, seen = 0; j < 100u; j++) { run(1000); seen |= 1u << ip_port_stats()->mqtt_err; CHECK(net_mqtt_state(&g_n.net) != MQTT_ST_CONNECTED); }
        CHECK((seen & 1u << k[i].e) != 0u && (seen & ~(1u | 1u << k[i].e)) == 0u);      /* genau dieser Grund */
        CHECK(bcm_drv_is_up(&g_n.drv) && g_s.boots == 1u && g_l.pubs == 0u && g_l.connects <= 10u && g_l.syns <= 60u);
        g_l.dhcp_silent = g_l.dhcp_nak = g_l.arp_silent = g_l.dns_silent = g_l.dns_fail = g_l.tcp_silent = g_l.tcp_reset = g_l.connack_silent = 0;
        g_l.connack = 0u; g_l.pass = BPW; g_l.dns_addr = NS_BROKER;
        CHECK(until_online(200000) < 140000u);
        good(); finish();
    }
}
/* Der Broker sendet alles in kleinsten Stuecken. In lwIP 2.2.1 scheitert daran schon das CONNACK, hier behoben. */
static void n17_split(void)
{
    edge_config_t c = conf();
    uint32_t      i;

    for (i = 1u; i < 4u; i++) {
        world("Broker sendet zerstueckelt");
        g_l.split = i;
        CHECK(start(&c) == 0 && until_online(20000) < 6000u);
        good(); run(60000);
        CHECK(online() && g_l.connects == 1u && state_fresh());
        finish();
    }
}
/* Verbindung steht und geht verloren */
static void n05_lost(void)
{
    static const char *const k[] = { "Broker schliesst", "Broker verstummt", "Broker bestaetigt nicht", "Access Point meldet ab", "Chip haengt",
                                     "Funk heimlich aus", "Bus gestoert", "DHCP-Verlaengerung abgelehnt", "Broker zieht um" };
    edge_config_t c = conf();
    uint32_t      i, t, n;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        world(k[i]);
        if (i == 7u) g_l.lease_s = 60u;
        CHECK(start(&c) == 0 && until_online(20000) < 6000u);
        good();
        n = g_l.connects;
        switch (i) {
        case 0: net_sim_close(&g_l); break;
        case 1: g_l.dead = 1; break;
        case 2: g_l.no_puback = 1; net_sim_close(&g_l); break;
        case 3: chip_sim_lose(&g_s, 5u, 7u); break;
        case 4: g_s.hang = 1; break;
        case 5: g_s.radio = 0; g_s.assoc = 0; break;
        case 6: g_s.bus_fail_at = g_s.ops + 1u; g_s.bus_fail_n = 1000u; break;
        case 7: g_l.dhcp_nak = 1; break;
        default: g_l.dns_addr = NS_OTHER; net_sim_close(&g_l); run(10000); break;
        }
        for (t = 0; t < 120000u && net_mqtt_state(&g_n.net) == MQTT_ST_CONNECTED && i != 8u; t += 10u) run(10);
        if (i == 2u) {                          /* verbunden, aber "online" wird nie bestaetigt: neu verbinden statt still weitermachen */
            CHECK(until_online(20000) < 10000u);
            for (t = 0; t < 120000u && net_mqtt_state(&g_n.net) == MQTT_ST_CONNECTED; t += 10u) run(10);
            CHECK(t > 15000u && t < 25000u && ip_port_stats()->mqtt_err == IP_MQTT_LOST);
        }
        if (i == 0u) CHECK(ip_port_stats()->mqtt_err == IP_MQTT_LOST);
        printf("  %s: bemerkt nach %lu ms\n", k[i], (unsigned long)t);
        CHECK(t < (i == 1u ? 50000u : i == 4u ? 50000u : i == 5u ? 45000u : i == 7u ? 60000u : i == 2u ? 25000u : 3000u));
        g_l.dead = g_l.no_puback = g_s.hang = g_l.dhcp_nak = 0;
        g_s.bus_fail_n = 0u;
        CHECK(until_online(200000) < 40000u);
        CHECK(g_l.connects > n && g_l.wills >= 1u);             /* der letzte Wille kam beim Broker an */
        good();
        CHECK(g_s.boots == (i >= 4u && i <= 6u ? 2u : 1u));
        finish();
    }
}
static void n06_lockout(void)
{
    edge_config_t c = conf();
    uint32_t      i, t, ops, frames;

    world("Sperre und Aufheben");
    CHECK(start(&c) == 0);
    for (i = 0; i < BCM_LOCK_FAILS; i++) {
        CHECK(until_online(200000) < 80000u);
        g_s.hang = 1;
        for (t = 0; t < 60000u && bcm_drv_is_up(&g_n.drv); t += 10u) run(10);
        CHECK(t < 50000u);
        g_s.hang = 0;
    }
    CHECK(g_n.drv.state == BCM_ST_LOCKED && g_n.drv.lock == BCM_LOCK_UNSTABLE && !g_s.powered && g_s.power_ups == BCM_LOCK_FAILS);
    ops = g_s.ops; frames = g_l.frames_in;
    run(600000);                                /* zehn Minuten: kein Zugriff, kein Rahmen, Messwerte stauen sich nicht */
    CHECK(g_s.ops == ops && g_l.frames_in == frames && g_n.drv.state == BCM_ST_LOCKED && net_mqtt_state(&g_n.net) == MQTT_ST_WAIT_NET);
    edge_net_unlock(&g_n);
    CHECK(until_online(200000) < 80000u);
    good(); finish();

    world("falsches WLAN-Kennwort");            /* kein Ausfall: keine Sperre, Wartezeiten wachsen */
    g_s.ap_psk = "anderes-kennwort";
    CHECK(start(&c) == 0);
    run(600000);
    CHECK(g_n.drv.state != BCM_ST_LOCKED && g_n.drv.join_err == BCM_JOIN_KEY && g_s.boots == 1u && g_l.frames_in == 0u);
    g_s.ap_psk = PSK;
    CHECK(until_online(200000) < 80000u);
    good(); finish();

    world("toter Chip");
    g_s.no_card = 1;
    CHECK(start(&c) == 0);
    run(300000);
    CHECK(g_n.drv.state == BCM_ST_LOCKED && g_n.drv.lock == BCM_LOCK_START && g_s.power_ups == BCM_LOCK_STARTS);
    g_s.no_card = 0;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);       /* neue Konfiguration durch den Nutzer startet ebenfalls neu */
    good(); finish();
}
static void n07_reconfigure(void)
{
    edge_config_t c = conf(), d = fixed("192.0.2.8");

    world("neue Konfiguration im Betrieb");
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    memcpy(d.country, "US", 3u);
    d.user[0] = d.pass[0] = '\0';
    CHECK(start(&d) == 0);
    run(20);
    g_l.user = g_l.pass = NULL;
    CHECK(until_online(20000) < 6000u && g_s.qtxpower == 40u && strcmp(g_s.country, "US") == 0 && g_l.c.my_ip == NS_OTHER);
    good();
    d.port = 0u;
    CHECK(start(&d) == EDGE_NET_CONFIG);        /* ungueltig: alles aus, nicht mit der alten weiter */
    run(5000);
    CHECK(!g_s.powered && g_n.running == 0u);
    finish();

    world("Ende waehrend der Anmeldung");       /* das CONNECT mit dem Kennwort liegt noch unbestaetigt in lwIP */
    g_l.connack_silent = 1;
    d = fixed("broker.example");                /* feste Adresse: sonst ueberschreibt die DHCP-Freigabe die Stelle zufaellig */
    CHECK(start(&d) == 0);
    run(3000);
    CHECK(g_l.connects == 1u || g_l.syns == 1u);
    CHECK(left_in_ram(BPW));                    /* Gegenprobe der Suche: im Betrieb ist es da */
    finish();

    world("Broker gewechselt, alte DNS-Antwort kommt spaet");
    g_l.dns_silent = 1;
    CHECK(start(&c) == 0);
    run(2500);
    CHECK(g_l.dns_asks >= 1u);
    strcpy(c.host, "ersatz.example");
    CHECK(start(&c) == 0);
    run(1500);
    g_l.dns_silent = 0;
    CHECK(until_online(200000) < 60000u && g_l.c.my_ip == NS_OTHER);
    good(); finish();
}
/* ip_port fuer sich: Sendeschlange bei fehlendem Guthaben, mit ARP-Antworten als Probe */
static uint32_t g_u_n, g_u_block;
static uint8_t  g_u[32];
static int u_send(void *ctx, const uint8_t *e, uint16_t len)
{
    (void)ctx;
    if (g_u_block) return 1;
    if (len >= 42u && e[12] == 8u && e[13] == 6u && e[21] == 2u && g_u_n < sizeof g_u) g_u[g_u_n++] = e[41];
    if (len >= 74u && e[12] == 0x86u && e[20] == 6u && g_u_n < sizeof g_u) g_u[g_u_n++] = e[55];      /* TCP ueber IPv6: Absenderport */
    return 0;
}
static void u_ask(uint8_t who, int up)
{
    uint8_t f[60];

    memset(f, 0, sizeof f);
    memset(f, 0xFF, 6u);
    f[6] = 2u; f[11] = who; f[12] = 8u; f[13] = 6u; f[15] = 1u; f[16] = 8u; f[18] = 6u; f[19] = 4u; f[21] = 1u;
    memcpy(f + 22, f + 6, 6u);
    ip4(f + 28, 0xC0000200u + who); ip4(f + 38, NS_DEV);
    ip_port_rx(f, sizeof f);
    ip_port_step(++g_now, up, g_s.mac);
}
static void u_tcp6(uint16_t port)       /* Rahmen des Geraets, wie ihn lwIP uebergibt */
{
    uint8_t      f[74];
    struct pbuf *p = pbuf_alloc(PBUF_RAW, sizeof f, PBUF_RAM);

    memset(f, 0, sizeof f);
    f[12] = 0x86u; f[13] = 0xDDu; f[14] = 0x60u; f[20] = 6u; f[54] = (uint8_t)(port >> 8); f[55] = (uint8_t)port;
    CHECK(p != NULL && pbuf_take(p, f, sizeof f) == ERR_OK);
    (void)netif_default->linkoutput(netif_default, p);
    (void)pbuf_free(p);
}
static void n12_queue(void)
{
    static uint8_t big[IP_FRAME_MAX + 1u];
    edge_config_t  c = fixed("192.0.2.7");
    uint32_t       i, q, d;

    world("Sendeschlange");
    ip_port_start(&c, "probe", u_send, NULL);
    ip_port_step(++g_now, 1, g_s.mac);
    g_u_n = 0u;
    g_u_block = 1u;
    u_ask(101u, 1); u_ask(102u, 1);
    CHECK(g_u_n == 0u && ip_port_stats()->tx_queued >= 2u && ip_port_stats()->tx_dropped == 0u);
    g_u_block = 0u;
    u_ask(103u, 1);
    CHECK(g_u_n == 3u && g_u[0] == 101u && g_u[1] == 102u && g_u[2] == 103u);       /* nichts verloren, Reihenfolge bleibt */
    g_u_block = 1u;
    q = ip_port_stats()->tx_queued; d = ip_port_stats()->tx_dropped;
    for (i = 0; i < IP_TX_QUEUE + 2u; i++) u_ask((uint8_t)(110u + i), 1);
    CHECK(ip_port_stats()->tx_queued == q + IP_TX_QUEUE && ip_port_stats()->tx_dropped == d + 2u);
    ip_port_step(++g_now, 0, g_s.mac);          /* Verbindung weg: Altes geht nicht ins naechste Netz */
    g_u_block = g_u_n = 0u;
    ip_port_step(++g_now, 1, g_s.mac);
    ip_port_step(++g_now, 1, g_s.mac);
    CHECK(g_u_n == 0u);
    u_ask(120u, 1);
    CHECK(g_u_n == 1u && g_u[0] == 120u);
    g_u_block = 1u; g_u_n = 0u;                 /* Modbus steht auch ueber IPv6 hinten, anderes nicht */
    u_tcp6(502u); u_tcp6(1883u); u_ask(121u, 1);
    g_u_block = 0u;
    ip_port_step(++g_now, 1, g_s.mac);
    CHECK(g_u_n == 3u && g_u[0] == (1883u & 0xFFu) && g_u[1] == 121u && g_u[2] == (502u & 0xFFu));
    q = ip_port_stats()->rx;
    ip_port_rx(big, sizeof big); ip_port_rx(big, 13u);
    CHECK(ip_port_stats()->rx == q);
    ip_port_rx(big, IP_FRAME_MAX);
    CHECK(ip_port_stats()->rx == q + 1u);
    ip_port_stop();
    finish();
}
static void n08_loss(void)
{
    edge_config_t c = conf();
    uint32_t      i, t, sum = 0, worst = 0, seeds = 40u;

#ifdef __SANITIZE_ADDRESS__
    seeds = 12u;
#endif
    for (i = 0; i < seeds; i++) {               /* Verlust und doppelte Rahmen in beiden Richtungen */
        world("Verlust");
        g_l.seed = i + 1u;
        g_l.loss = 5u + i % 4u * 5u;
        g_l.dup = i % 3u * 5u;
        CHECK(start(&c) == 0);
        t = until_online(400000);
        CHECK(t < 400000u);
        sum += t;
        if (t > worst) worst = t;
        run(60000);
        g_l.loss = g_l.dup = 0u;
        run(30000);                             /* laengste Wartezeit von TCP abwarten */
        CHECK(until_online(200000) < 130000u);
        good(); finish();
    }
    printf("  5 bis 20 %% Verlust, %lu Laeufe: verbunden nach %lu ms im Mittel, %lu ms hoechstens\n", (unsigned long)seeds, (unsigned long)(sum / seeds), (unsigned long)worst);
}
/* Kaputte und feindliche Rahmen und Broker-Daten: kein Absturz, kein Speicherfehler, danach laeuft alles weiter */
static void n09_hostile(void)
{
    static uint8_t f[1600];
    edge_config_t  c = conf();
    uint32_t       i, k, n, seeds = 400u;

#ifdef __SANITIZE_ADDRESS__
    seeds = 150u;
#endif
    world("feindliche Rahmen");
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    for (i = 0; i < seeds * 10u; i++) {
        n = 14u + edge_rand() % 1480u;
        for (k = 0; k < n; k++) f[k] = (uint8_t)(edge_rand() >> 11);
        memcpy(f, i % 4u == 0u ? (const uint8_t *)"\xFF\xFF\xFF\xFF\xFF\xFF" : g_s.mac, 6u);
        f[12] = 8u;
        f[13] = (uint8_t)(i % 5u == 0u ? 6u : 0u);
        if (f[13] == 0u && n >= 34u) {          /* ein gueltiger IP-Kopf bringt den Rahmen tiefer hinein */
            uint32_t a = 0;
            f[14] = 0x45u; f[16] = (uint8_t)((n - 14u) >> 8); f[17] = (uint8_t)(n - 14u); f[20] = f[21] = 0u;
            f[23] = (uint8_t)(i % 3u == 0u ? 6u : i % 3u == 1u ? 17u : 1u);
            ip4(f + 30, NS_DEV);
            if (f[23] == 17u && n > 42u) { f[36] = 0u; f[37] = (uint8_t)(i % 2u ? 68u : 53u); f[40] = f[41] = 0u; f[38] = (uint8_t)((n - 34u) >> 8); f[39] = (uint8_t)(n - 34u); }
            f[24] = f[25] = 0u;
            for (k = 0; k < 10u; k++) a += (uint32_t)f[14u + 2u * k] << 8 | f[15u + 2u * k];
            while (a >> 16) a = (a & 0xFFFFu) + (a >> 16);
            f[24] = (uint8_t)(~a >> 8); f[25] = (uint8_t)~a;
        }
        (void)chip_sim_eth(&g_s, f, n, 0u);
        run(3);
    }
    g_l.violations = 0u;                        /* Antworten auf den Unsinn gehen an fremde Adressen: hier kein Verstoss */
    CHECK(until_online(200000) < 80000u);
    good(); finish();

    world("lange Nachricht des Brokers");      /* liegt in mehreren Puffern. In lwIP 2.2.1 eine Endlosschleife, hier behoben */
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    for (n = 100u; n < 1600u; n += 37u) {
        memset(f, 'x', sizeof f);
        f[0] = 0x30u; f[1] = (uint8_t)((n - 3u) % 128u | 0x80u); f[2] = (uint8_t)((n - 3u) / 128u); f[3] = 0u; f[4] = 3u;
        if (n < 131u) { f[1] = (uint8_t)(n - 2u); f[2] = 0u; f[3] = 3u; }
        net_sim_raw(&g_l, f, n);
        run(700);
    }
    run(60000);
    CHECK(online() && g_l.connects == 1u);      /* alle richtig ueberlesen, die Verbindung steht noch */
    good(); finish();

    world("feindlicher Broker");
    CHECK(start(&c) == 0);
    for (i = 0; i < seeds; i++) {
        CHECK(until_online(400000) < 130000u);
        n = 1u + edge_rand() % 600u;
        for (k = 0; k < n; k++) f[k] = (uint8_t)(edge_rand() >> 11);
        switch (i % 6u) {
        case 0: memset(f, 0xFF, n = 600u); break;                       /* endloses Laengenfeld: Fehler in lwIP 2.2.1, hier behoben */
        case 1: f[0] = 0x30u; f[1] = 0x7Fu; f[2] = 0xFFu; f[3] = 0xFFu; break;     /* Topic laenger als das Paket */
        case 2: f[0] = 0x32u; f[1] = 5u; f[2] = 0u; f[3] = 1u; n = 7u; break;
        case 3: f[0] = 0x40u; f[1] = 2u; f[2] = 0x77u; f[3] = 0x77u; n = 4u; break;         /* Bestaetigung fuer nichts */
        case 4: f[0] = 0x20u; f[1] = 0u; n = 2u; break;                                     /* leeres CONNACK */
        default: break;
        }
        net_sim_raw(&g_l, f, n);
        run(500);
        if (g_l.c.st != 0) net_sim_close(&g_l);
        run(1500);
    }
    CHECK(until_online(400000) < 130000u);
    good(); finish();
}
static void n10_credit(void)
{
    edge_config_t c = conf();

    world("wenig Guthaben");
    g_s.credit_window = 2u;
    CHECK(start(&c) == 0 && until_online(20000) < 10000u);
    good(); run(60000);
    CHECK(online() && g_l.connects == 1u && state_fresh());
    CHECK(ip_port_stats()->tx_queued > 0u && ip_port_stats()->tx_dropped == 0u);       /* Rahmen warten, keiner geht verloren */
    finish();
}
static void n11_long(void)
{
    edge_config_t c = conf();
    uint32_t      h, hours = 12u, n = 0;

#ifdef __SANITIZE_ADDRESS__
    hours = 2u;
#endif
    world("Dauerlauf");
    g_l.lease_s = 1800u;
    g_state_ms = 10000u;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    for (h = 0; h < hours; h++) {
        run(3400000);
        CHECK(online() && state_fresh() && g_n.drv.fails == 0u);
        if (h % 3u == 1u) { chip_sim_lose(&g_s, 5u, 3u); n++; }
        if (h % 3u == 2u) { net_sim_close(&g_l); n++; }
        run(200000);
        CHECK(online() && (h % 3u == 0u || announced()));
    }
    CHECK(g_l.connects == n + 1u && g_s.boots == 1u && g_l.dhcp_acks >= 4u * hours);
    printf("  Dauerlauf %lu h: %lu Nachrichten, %lu Verbindungen, %lu DHCP-Antworten\n", (unsigned long)hours, (unsigned long)g_l.pubs, (unsigned long)g_l.connects, (unsigned long)g_l.dhcp_acks);
    finish();
}

/* --- LEDs ueber MQTT --- */
#define LED "homesphere/edge/edge-test1/led/"
static int say_led(const char *name, const char *text, int qos)
{
    char t[80];
    int  r;

    (void)snprintf(t, sizeof t, LED "%s", name);
    r = net_sim_publish(&g_l, t, text, (uint32_t)strlen(text), qos, 0);
    run(1500);
    return r;
}
static int led_is(int user, int rgb, uint32_t r, uint32_t g, uint32_t b)       /* Zustand im Geraet und beim Broker */
{
    char t[40];

    (void)snprintf(t, sizeof t, "%lu,%lu,%lu", (unsigned long)r, (unsigned long)g, (unsigned long)b);
    return g_sh.led.user == user && g_sh.led.rgb == rgb && g_sh.led.color[0] == r && g_sh.led.color[1] == g && g_sh.led.color[2] == b &&
           last_is(LED "user", user ? "ON" : "OFF", 1) && last_is(LED "rgb", rgb ? "ON" : "OFF", 1) && last_is(LED "farbe", t, 1);
}
static void n14_led(void)
{
    static const char *const bad[] = { "256,0,0", "1,2", "1, 2,3", "", "ON", "1,2,3,4,5,6,7,8,9", "255,255,2555" };
    static char   big[400];
    edge_config_t c = conf();
    uint32_t      i, n;

    world("LEDs ueber MQTT");
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    CHECK(g_l.subs == 1u && strcmp(g_l.filter, LED "+/set") == 0 && ip_port_stats()->sub == IP_SUB_OK && led_is(0, 0, 255u, 255u, 255u));
    CHECK(net_sim_last(&g_l, "homeassistant/light/edge-test1/led_user/config", NULL, NULL, NULL) && net_sim_last(&g_l, "homeassistant/light/edge-test1/led_rgb/config", NULL, NULL, NULL));
    CHECK(say_led("user/set", "ON", 1) && g_l.pubacks == 1u && led_is(1, 0, 255u, 255u, 255u));
    CHECK(say_led("farbe/set", "255,128,0", 0) && led_is(1, 0, 255u, 128u, 0u));          /* Farbe schaltet nicht ein */
    CHECK(say_led("rgb/set", "ON", 0) && led_is(1, 1, 255u, 128u, 0u) && ip_port_stats()->cmd_ok == 3u && ip_port_stats()->cmd_bad == 0u);
    n = g_l.pubs;
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) CHECK(say_led("farbe/set", bad[i], (int)(i & 1u)) && led_is(1, 1, 255u, 128u, 0u));
    CHECK(ip_port_stats()->cmd_bad == i && say_led("user/set", "off", 0) && say_led("wifi/set", "ON", 0) && led_is(1, 1, 255u, 128u, 0u) && ip_port_stats()->cmd_bad == i + 2u);
    memset(big, 'x', sizeof big);                                                       /* laenger als der Puffer von lwIP: kommt in Stuecken */
    CHECK(net_sim_publish(&g_l, LED "user/set", big, 300u, 1, 0) == 1);
    CHECK(net_sim_publish(&g_l, LED "user/set", "OFF", 3u, 1, 1) == 1);                  /* gespeicherter Befehl: ignoriert */
    run(3000);
    CHECK(led_is(1, 1, 255u, 128u, 0u) && ip_port_stats()->cmd_bad == i + 4u && ip_port_stats()->cmd_ok == 3u && g_l.connects == 1u);
    CHECK(g_l.pubs - n < 12u);                                                          /* ohne Aenderung keine Zustandsmeldung */
    for (i = 1u; i < 12u; i++) {                                                        /* zerstueckelte Zustellung */
        char t[20];
        g_l.split = i;
        (void)snprintf(t, sizeof t, "%lu,20,255", (unsigned long)i);
        CHECK(say_led("farbe/set", t, (int)(i & 1u)) && g_sh.led.color[0] == i && g_sh.led.color[1] == 20u);
    }
    g_l.split = 0u;
    CHECK(online() && g_l.connects == 1u && led_is(1, 1, 11u, 20u, 255u));
    for (i = 0; i < 7u; i++) (void)net_sim_publish(&g_l, LED "user/set", i & 1u ? "ON" : "OFF", i & 1u ? 2u : 3u, 1, 0);      /* Schwall */
    run(5000);
    CHECK(led_is(0, 1, 11u, 20u, 255u) && g_l.connects == 1u);
    net_sim_close(&g_l);                                                                /* Wiederverbindung: neues Abo, alle Zustaende erneut, LED bleibt */
    run(200);
    g_sh.led.user = 1u;
    memset(g_l.msg, 0, sizeof g_l.msg);
    CHECK(until_online(20000) < 10000u);
    good();
    CHECK(g_l.subs == 2u && led_is(1, 1, 11u, 20u, 255u) && say_led("rgb/set", "OFF", 1) && led_is(1, 0, 11u, 20u, 255u));
    chip_sim_lose(&g_s, 5u, 7u);
    run(3000);
    CHECK(until_online(200000) < 40000u);
    good();
    CHECK(led_is(1, 0, 11u, 20u, 255u));
    finish();

    for (i = 0; i < 2u; i++) {                                                          /* ohne Abo laufen die Messwerte weiter */
        world(i ? "Abo unbeantwortet" : "Abo abgelehnt");
        if (i) g_l.sub_silent = 1; else g_l.sub_refuse = 1;
        CHECK(start(&c) == 0 && until_online(20000) < 6000u);
        good(); run(90000);
        CHECK(online() && state_fresh() && g_l.connects == 1u && g_l.subs == 1u && ip_port_stats()->sub == IP_SUB_REFUSED && led_is(0, 0, 255u, 255u, 255u));
        finish();
    }
}

/* --- Neustart ueber MQTT: eigenes Abo, nur mit Schalter --- */
#define REBOOT "homesphere/edge/edge-test1/sys/reboot/set"
static int say_reboot(const char *text, int retain)
{
    int r = net_sim_publish(&g_l, REBOOT, text, (uint32_t)strlen(text), 1, retain);

    run(500);
    return r;
}
static void n21_restart(void)
{
    edge_config_t c = conf();

    world("Fernneustart aus");
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    g_sh.values.uptime_s = 1000u;
    CHECK(g_l.subs == 1u && g_l.filter2[0] == '\0' && !g_sh.restart.on && ip_port_stats()->sub2 == IP_SUB_NONE && say_reboot("RESET", 0) == 0);
    CHECK(g_sh.restart.src == RS_NONE);
    finish();

    c.options = CFG_OPT_RESTART;
    world("Fernneustart ein");
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    CHECK(g_l.subs == 2u && strcmp(g_l.filter, LED "+/set") == 0 && strcmp(g_l.filter2, REBOOT) == 0 && g_sh.restart.on);
    CHECK(ip_port_stats()->sub == IP_SUB_OK && ip_port_stats()->sub2 == IP_SUB_OK);
    g_sh.values.uptime_s = RS_LOCK_S - 1u;
    CHECK(say_reboot("RESET", 0) == 1 && g_sh.restart.src == RS_NONE && g_sh.restart.rejected == 1u);           /* Sperrzeit */
    g_sh.values.uptime_s = RS_LOCK_S;
    CHECK(say_reboot("RESET", 1) == 1 && g_sh.restart.src == RS_NONE && g_sh.restart.rejected == 1u);           /* gespeichert: ignoriert */
    CHECK(say_reboot("reset", 0) == 1 && say_reboot("", 0) == 1 && say_reboot("RESET1", 0) == 1 && g_sh.restart.src == RS_NONE && g_sh.restart.rejected == 4u);
    CHECK(say_led("user/set", "ON", 1) && led_is(1, 0, 255u, 255u, 255u));                                      /* das erste Abo wirkt weiter */
    CHECK(say_led("reboot/set", "RESET", 1) && g_sh.restart.src == RS_NONE);                                    /* falsches Topic */
    net_sim_close(&g_l); run(200);
    CHECK(until_online(20000) < 10000u);
    good();
    CHECK(g_l.subs == 4u && strcmp(g_l.filter2, REBOOT) == 0 && g_sh.restart.src == RS_NONE);
    CHECK(say_reboot("RESET", 0) == 1 && g_sh.restart.src == RS_MQTT && online() && g_l.connects == 2u);        /* ausfuehren muss die Anwendung */
    CHECK(say_reboot("RESET", 0) == 1 && g_sh.restart.src == RS_MQTT && g_sh.restart.rejected == 5u);
    finish();

    world("Fernneustart: Abo abgelehnt");                                                                       /* z. B. fehlendes Recht am Broker */
    g_l.sub_refuse = 2;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good(); run(30000);
    CHECK(online() && g_l.connects == 1u && ip_port_stats()->sub == IP_SUB_OK && ip_port_stats()->sub2 == IP_SUB_REFUSED && say_led("user/set", "ON", 1) && g_sh.led.user);
    finish();
}

/* --- Sendeleistung ueber MQTT und Modbus --- */
#define TXP     "homesphere/edge/edge-test1/sys/txpower"
static int say_txp(uint32_t id, uint32_t q, int retain)
{
    char t[64];
    int  r;

    (void)snprintf(t, sizeof t, "{\"request_id\":%lu,\"target_qdbm\":%lu}", (unsigned long)id, (unsigned long)q);
    r = net_sim_publish(&g_l, TXP "/set", t, (uint32_t)strlen(t), 1, retain);
    run(2500);
    return r;
}
static int txp_told(const char *part)           /* steht im zuletzt gemeldeten Zustand, retained */
{
    uint32_t n = 0;
    uint8_t  r = 0, q = 0;
    const uint8_t *d = net_sim_last(&g_l, TXP, &n, &r, &q);

    return d != NULL && r == 1u && q == 1u && has(d, n, part);
}
static uint32_t txp_tells(void)
{
    uint32_t i, n = 0;

    for (i = 0; i < NS_MSGS; i++) n += strcmp(g_l.msg[i].topic, TXP) == 0;
    return n;
}
static int txp_is(uint32_t state, uint32_t reason, uint32_t chip) { return g_sh.txp.state == state && g_sh.txp.reason == reason && g_sh.txp.read == chip && g_s.qtxpower == chip; }

/* --- Modbus --- */
static uint8_t  g_a[300];           /* letzte Antwort, ab dem Funktionscode */
static uint16_t g_tid;

static uint32_t adu(uint8_t *q, const uint8_t *pdu, uint32_t n)
{
    g_tid++;
    q[0] = (uint8_t)(g_tid >> 8); q[1] = (uint8_t)g_tid; q[2] = q[3] = 0u; q[4] = (uint8_t)((n + 1u) >> 8); q[5] = (uint8_t)(n + 1u); q[6] = 0x11u;
    memcpy(q + 7, pdu, n);
    return n + 7u;
}
/* Antwort der Gegenstelle i abholen, 0 = noch keine ganze */
static uint32_t take(uint32_t i)
{
    ns_client_t *c = &g_l.mc[i];
    uint32_t     n;

    if (c->in_n < 6u || c->in_n < 6u + (n = (uint32_t)c->in[4] << 8 | c->in[5])) return 0u;
    if (c->in[2] != 0u || c->in[3] != 0u || c->in[6] != 0x11u || n < 3u) return 999u;
    memcpy(g_a, c->in + 7, n - 1u);
    c->in_n -= 6u + n;
    memmove(c->in, c->in + 6u + n, c->in_n);
    return n - 1u;
}
static uint32_t ask(uint32_t i, const uint8_t *pdu, uint32_t n)
{
    uint8_t  q[300];
    uint32_t t, r = 0;
    uint16_t id;

    n = adu(q, pdu, n);
    id = g_tid;
    net_sim_mc_send(&g_l, i, q, n);
    for (t = 0; t < 20000u && g_l.mc[i].st == 2; t++) {
        if (g_l.mc[i].in_n >= 2u && ((uint32_t)g_l.mc[i].in[0] << 8 | g_l.mc[i].in[1]) != id) return 998u;
        if ((r = take(i)) != 0u) break;
        run(1);
    }
    return r;
}
static uint32_t rd(uint32_t i, uint32_t fn, uint32_t at, uint32_t cnt)
{
    uint8_t p[5];

    p[0] = (uint8_t)fn; p[1] = 0u; p[2] = (uint8_t)at; p[3] = (uint8_t)(cnt >> 8); p[4] = (uint8_t)cnt;
    return ask(i, p, 5u);
}
static int reads(uint32_t i) { return rd(i, 3u, 0u, 32u) == 66u && g_a[0] == 3u && g_a[1] == 64u && g_a[3] == MB_TABLE; }
static int opened(uint32_t i, uint32_t ip)
{
    net_sim_mc_open(&g_l, i, ip);
    run(300);
    return g_l.mc[i].st == 2;
}
static edge_config_t only_modbus(void)
{
    edge_config_t c = fixed("");

    memset(c.host, 0, sizeof c.host); memset(c.user, 0, sizeof c.user); memset(c.pass, 0, sizeof c.pass); memset(c.dns, 0, 4u);
    c.port = 0u;
    c.options = CFG_OPT_MODBUS | CFG_OPT_MQTT_OFF;
    return c;
}
static uint32_t wr_txp(uint32_t id, uint32_t q)   /* 0 = angenommen, sonst Ausnahme */
{
    uint8_t p[12] = { 16, 0, 130, 0, 3, 6, 0, 0, 0, 0, 0, 0 };

    p[8] = (uint8_t)(id >> 8); p[9] = (uint8_t)id; p[10] = (uint8_t)(q >> 8); p[11] = (uint8_t)q;
    return ask(0u, p, 12u) == 5u ? 0u : g_a[1];
}
static void n22_txp(void)
{
    edge_config_t c = conf();
    uint32_t      i, n;

    world("Sendeleistung aus");
    c.options = CFG_OPT_MODBUS;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    g_sh.values.uptime_s = 1000u;
    CHECK(g_l.subs == 1u && say_txp(1u, 40u, 0) == 0 && txp_tells() == 0u && opened(0u, NS_OTHER) && wr_txp(1u, 40u) == 2u && rd(0u, 3u, 120u, 1u) == 2u);
    CHECK(g_s.qtxpower == 54u && g_n.drv.tx_read == 54u && bcm_drv_tx_status(&g_n.drv) == 0);
    finish();

    world("Sendeleistung ueber MQTT");
    c.options = CFG_OPT_TXP_MQTT | CFG_OPT_MODBUS;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    CHECK(g_l.subs == 2u && strcmp(g_l.filter2, TXP "/set") == 0 && ip_port_stats()->sub3 == IP_SUB_OK && ip_port_stats()->sub2 == IP_SUB_NONE && txp_told("\"state\":\"idle\"") && txp_told("\"max_qdbm\":54"));
    CHECK(opened(0u, NS_OTHER) && rd(0u, 3u, 120u, 1u) == 2u && wr_txp(1u, 40u) == 2u);                         /* fuer Modbus nicht freigegeben */
    g_sh.values.uptime_s = TXP_LOCK_S - 1u;
    CHECK(say_txp(1u, 40u, 0) == 1 && txp_is(TXP_IDLE, TXP_LOCKED, 54u) && txp_told("\"reason\":\"locked\""));
    g_sh.values.uptime_s = 1000u;
    n = g_n.drv.starts;
    CHECK(say_txp(1u, 40u, 1) == 1 && txp_is(TXP_IDLE, TXP_LOCKED, 54u) && g_sh.txp.rejected == 1u);              /* gespeichert: ignoriert */
    CHECK(say_txp(1u, 55u, 0) == 1 && txp_is(TXP_IDLE, TXP_RANGE, 54u) && say_led("user/set", "ON", 1) && g_sh.led.user);
    CHECK(say_txp(1u, 40u, 0) == 1 && txp_is(TXP_PROBING, TXP_OK, 40u) && txp_told("\"state\":\"probing\"") && txp_told("\"driver_limit_qdbm\":40"));
    CHECK(say_txp(2u, 20u, 0) == 1 && txp_is(TXP_PROBING, TXP_BUSY, 40u));
    run(119000);
    CHECK(txp_is(TXP_COMMITTED, TXP_OK, 40u) && g_sh.txp.lkg == 40u && txp_told("\"state\":\"committed\"") && online() && g_l.connects == 1u && g_n.drv.starts == n && g_n.drv.fail_total == 0u);
    net_sim_close(&g_l); run(200);                                                                               /* neue Verbindung: Zustand wird erneut gemeldet, der Wert bleibt */
    memset(g_l.msg, 0, sizeof g_l.msg);
    CHECK(until_online(20000) < 10000u); good();
    CHECK(g_l.connects == 2u && txp_told("\"effective_cap_qdbm\":40") && txp_is(TXP_COMMITTED, TXP_OK, 40u));

    CHECK(say_txp(3u, 20u, 0) == 1 && txp_is(TXP_PROBING, TXP_OK, 20u));                                         /* Verbindung steht, aber nichts wird quittiert: guter Empfang zaehlt nicht */
    g_l.dead = 1;
    run(44000);  CHECK(g_n.drv.state == BCM_ST_UP);
    run(4000);   CHECK(g_sh.txp.lkg == 40u && g_sh.txp.target == 40u && g_s.qtxpower == 40u && g_sh.txp.reason == TXP_NO_ACK);
    g_l.dead = 0;
    CHECK(until_online(120000) < 120000u); run(3000);
    CHECK(txp_is(TXP_COMMITTED, TXP_NO_ACK, 40u) && txp_told("\"reason\":\"no_ack\"") && txp_told("\"rollbacks\":1"));
    CHECK(say_txp(3u, 20u, 0) == 1 && txp_is(TXP_COMMITTED, TXP_BLOCKED_ID, 40u));

    CHECK(say_txp(4u, 12u, 0) == 1 && txp_is(TXP_PROBING, TXP_OK, 12u));                                         /* Chip faellt im Fenster aus: Er startet schon mit dem alten Wert */
    g_s.hang = 1;
    for (i = 0; i < 60000u && bcm_drv_is_up(&g_n.drv); i += 10u) run(10);
    g_s.hang = 0; g_s.trace_n = 0u;
    CHECK(until_online(120000) < 120000u); run(3000);
    for (i = 0; i < g_s.trace_n && !(strcmp(g_s.trace[i].name, "qtxpower") == 0 && g_s.trace[i].set); i++) { }
    CHECK(i < g_s.trace_n && g_s.trace[i].data[0] == 40u);
    CHECK(txp_is(TXP_COMMITTED, TXP_LINK, 40u) && g_n.drv.starts > n && g_sh.txp.rollbacks == 2u && g_sh.txp.id == 4u);
    finish();

    world("Sendeleistung ueber Modbus");                                                                          /* ohne MQTT: Quittungen kommen von der Gegenstelle */
    c = only_modbus(); c.options |= CFG_OPT_TXP_MODBUS | CFG_OPT_TXP_MQTT;
    CHECK(start(&c) == 0); run(8000);
    g_sh.values.uptime_s = 1000u;
    CHECK(!g_sh.txp.mqtt && g_sh.txp.modbus && opened(0u, NS_OTHER) && rd(0u, 3u, 120u, 10u) == 22u && g_a[2] == 0u && g_a[3] == TXP_IDLE && g_a[11] == 54u);
    CHECK(wr_txp(1u, 55u) == 3u && wr_txp(1u, 30u) == 0u && wr_txp(2u, 31u) == 6u);
    for (i = 0; i < 119u; i++) { run(1000); CHECK(wr_txp(1u, 30u) == 0u); }                                       /* zyklischer Schreiber */
    run(3000);
    CHECK(txp_is(TXP_COMMITTED, TXP_OK, 30u) && g_sh.txp.rollbacks == 0u && rd(0u, 3u, 120u, 10u) == 22u && g_a[3] == TXP_COMMITTED && g_a[9] == 30u && g_a[11] == 30u && g_a[13] == 30u && g_a[17] == 1u);
    CHECK(wr_txp(2u, 10u) == 0u);
    run(46000);                                                                                                 /* die Gegenstelle schweigt */
    CHECK(txp_is(TXP_COMMITTED, TXP_NO_ACK, 30u) && wr_txp(2u, 10u) == 3u && wr_txp(3u, 54u) == 0u);
    for (i = 0; i < 122u; i++) { run(1000); (void)reads(0u); }
    CHECK(txp_is(TXP_IDLE, TXP_OK, 54u));
    finish();

    world("Sendeleistung: Chip lehnt ab");
    c = conf(); c.options = CFG_OPT_TXP_MQTT | CFG_OPT_RESTART;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    g_sh.values.uptime_s = 1000u;
    CHECK(g_l.subs == 3u && strcmp(g_l.filter3, TXP "/set") == 0);
    g_s.bad_name = "qtxpower"; g_s.bad_status = 0xFFFFFFE9u;
    CHECK(say_txp(1u, 40u, 0) == 1);
    CHECK(g_sh.txp.reason == TXP_LINK && g_sh.txp.target == 54u && g_n.drv.fail_total >= 1u);        /* auch das Ruecklesen scheitert: Funk aus, dann mit der Grenze neu */
    g_s.bad_name = NULL;
    CHECK(until_online(120000) < 120000u); run(3000);
    CHECK(online() && g_sh.txp.state == TXP_IDLE && g_sh.txp.read == 54u);
    good();
    i = g_n.drv.fail_total;
    g_s.bad_at = g_s.requests + 1u;                                                                             /* nur das Setzen: Die Verbindung bleibt */
    CHECK(say_txp(2u, 40u, 0) == 1 && txp_is(TXP_IDLE, TXP_DRIVER, 54u) && online() && g_n.drv.fail_total == i && txp_told("\"reason\":\"driver\""));
    finish();
}
static void n15_modbus(void)
{
    static const uint8_t on0[] = { 5, 0, 0, 0xFF, 0 }, col[] = { 16, 0, 100, 0, 3, 6, 0, 1, 0, 2, 0, 3 }, badcol[] = { 16, 0, 100, 0, 3, 6, 0, 9, 1, 0, 0, 3 };
    const modbus_tcp_stats_t *st = modbus_tcp_stats();
    edge_config_t c = conf();
    uint8_t       q[700];
    uint32_t      i, k, n;

    world("Modbus und MQTT zugleich");
    c.options = CFG_OPT_MODBUS;
    g_sh.values.valid = MB_V_CLIMATE; g_sh.values.temp_tenth_c = 215;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    CHECK(st->listening && opened(0u, NS_OTHER) && st->conns == 1u && reads(0u) && g_a[2u + 9u] == 215u);
    CHECK(ask(0u, on0, 5u) == 5u && memcmp(g_a, on0, 5u) == 0 && ask(0u, col, 12u) == 5u);
    run(2000);
    CHECK(led_is(1, 0, 1u, 2u, 3u));                                                    /* Modbus -> MQTT */
    CHECK(say_led("rgb/set", "ON", 1) && say_led("user/set", "OFF", 1) && rd(0u, 1u, 0u, 2u) == 3u && g_a[2] == 2u);     /* MQTT -> Modbus */
    CHECK(say_led("farbe/set", "7,8,9", 1) && rd(0u, 3u, 100u, 3u) == 8u && g_a[3] == 7u && g_a[5] == 8u && g_a[7] == 9u);
    CHECK(ask(0u, badcol, 12u) == 2u && g_a[0] == 0x90u && g_a[1] == 3u && led_is(0, 1, 7u, 8u, 9u) && st->exceptions == 1u);
    run(60000);
    CHECK(reads(0u) && online() && g_l.connects == 1u && state_fresh());
    finish();

    world("nur Modbus");
    c = only_modbus();
    CHECK(start(&c) == 0);
    run(8000);
    CHECK(opened(0u, NS_BROKER) && reads(0u));
    run(100000);
    CHECK(reads(0u) && g_l.syns == 0u && g_l.dns_asks == 0u && g_l.pubs == 0u && net_mqtt_state(&g_n.net) == MQTT_ST_OFF && g_n.drv.fails == 0u);
    for (i = 1u; i < 14u; i++) { g_l.mc_split = i; CHECK(reads(0u) && ask(0u, col, 12u) == 5u && g_a[0] == 16u); }     /* zerstueckelt */
    g_l.mc_split = 0u;
    for (n = 0, k = 0; k < 4u; k++) { static const uint8_t r1[] = { 4, 0, 0, 0, 32 }; n += adu(q + n, r1, 5u); }         /* vier Anfragen in einem Segment */
    net_sim_mc_send(&g_l, 0u, q, n);
    run(500);
    for (k = 0; k < 4u; k++) CHECK(take(0u) == 66u && g_a[0] == 4u);
    CHECK(g_l.mc[0].in_n == 0u && g_l.mc[0].st == 2);

    /* Platzvergabe */
    CHECK(opened(1u, NS_OTHER) && reads(1u) && reads(0u) && st->conns == 2u);
    net_sim_mc_open(&g_l, 2u, NS_BROKER);
    run(1000);
    CHECK(g_l.mc[2].st == 9 && st->refused == 1u && reads(0u) && reads(1u));             /* beide in Benutzung: Dritte abgewiesen */
    run(6000); CHECK(reads(1u)); run(5000);                                             /* 0 seit elf Sekunden still, 1 seit fuenf */
    CHECK(opened(2u, NS_BROKER) && reads(2u) && g_l.mc[0].st == 9 && reads(1u) && st->conns == 2u && st->dropped == 1u);
    net_sim_mc_rst(&g_l, 1u); run(200); CHECK(st->conns == 1u);                         /* RST und FIN geben den Platz sofort frei */
    CHECK(opened(1u, NS_OTHER) && reads(1u));
    net_sim_mc_fin(&g_l, 1u); run(500); CHECK(st->conns == 1u && g_l.mc[1].st == 4 && g_l.mc[1].fin);
    g_l.mc[2].mute = 1;                                                                 /* verschwunden: hoechstens zwei Minuten */
    run(110000); CHECK(st->conns == 1u);
    run(12000);  CHECK(st->conns == 0u && st->dropped == 2u);
    CHECK(opened(0u, NS_BROKER));
    net_sim_mc_send(&g_l, 0u, q, 5u); run(4000); CHECK(st->conns == 1u);                /* halbe Anfrage: fuenf Sekunden */
    run(2000); CHECK(st->conns == 0u && g_l.mc[0].st == 9);
    for (k = 0; k < 5u; k++) {                                                          /* ungueltiger Kopf */
        static const uint8_t h[5][6] = { { 0, 1, 0, 1, 0, 6 }, { 0, 1, 1, 0, 0, 6 }, { 0, 1, 0, 0, 0, 0 }, { 0, 1, 0, 0, 0, 1 }, { 0, 1, 0, 0, 0, 255 } };
        CHECK(opened(0u, NS_BROKER));
        net_sim_mc_send(&g_l, 0u, h[k], 6u); run(300);
        CHECK(g_l.mc[0].st == 9 && st->conns == 0u);
    }
    CHECK(opened(0u, NS_BROKER));                                                       /* fragt immer weiter, bestaetigt nichts */
    g_l.mc[0].no_ack = 1;
    for (k = 0; k < 20u && g_l.mc[0].st == 2; k++) {
        static const uint8_t r1[] = { 3, 0, 0, 0, 32 };
        n = adu(q, r1, 5u); net_sim_mc_send(&g_l, 0u, q, n); run(100);
    }
    CHECK(g_l.mc[0].st == 9 && k > 3u && k < 12u && st->conns == 0u);
    CHECK(opened(0u, NS_BROKER) && reads(0u));
    chip_sim_lose(&g_s, 5u, 7u);                                                        /* WLAN weg: Platz frei, danach geht es weiter */
    run(1000); CHECK(st->conns == 0u);
    run(20000);
    CHECK(opened(1u, NS_BROKER) && reads(1u) && st->listening);
    CHECK(start(&c) == 0);                                                              /* neu gespeichert, mit offener Verbindung */
    run(8000);
    CHECK(opened(0u, NS_BROKER) && reads(0u) && st->accepted == 1u);
    finish();

    world("Modbus aus: Port geschlossen");
    c = conf();
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    net_sim_mc_open(&g_l, 0u, NS_BROKER); run(1000);
    CHECK(g_l.mc[0].st == 9 && !st->listening && online());
    c.options = CFG_OPT_MODBUS;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u && opened(0u, NS_BROKER) && reads(0u));
    c.options = 0u;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    net_sim_mc_open(&g_l, 1u, NS_BROKER); run(1000);
    CHECK(g_l.mc[1].st == 9);
    finish();

    world("Modbus mit Verlust");
    c = only_modbus();
    CHECK(start(&c) == 0);
    run(8000);
    CHECK(opened(0u, NS_BROKER));
    g_l.loss = 10u; g_l.dup = 5u;
    for (k = 0; k < 60u && g_l.mc[0].st == 2; k++) CHECK(reads(0u));
    CHECK(k == 60u);
    g_l.loss = g_l.dup = 0u;
    finish();

    world("Modbus feindlich");
    CHECK(start(&c) == 0);
    run(8000);
    for (k = 0; k < 300u; k++) {
        for (i = 0; i < 2u; i++) {
            if (g_l.mc[i].st != 2) { net_sim_mc_open(&g_l, i, i ? NS_BROKER : NS_OTHER); run(50); }
            n = 1u + edge_rand() % 600u;
            while (n-- != 0u) q[n] = (uint8_t)(edge_rand() >> 11);
            n = 1u + edge_rand() % 600u;
            if (k % 3u != 0u) { q[2] = q[3] = q[4] = 0u; q[5] = (uint8_t)(k % 3u == 1u ? 6u : 2u + q[5] % 253u); q[7] = (uint8_t)(1u + q[7] % 16u); }
            net_sim_mc_send(&g_l, i, q, n);
        }
        run(100);
        g_l.mc[0].in_n = g_l.mc[1].in_n = 0u;
    }
    CHECK(g_sh.led.user <= 1u && g_sh.led.rgb <= 1u);
    net_sim_mc_rst(&g_l, 0u); net_sim_mc_rst(&g_l, 1u);
    run(12000);
    CHECK(opened(2u, NS_BROKER) && reads(2u));
    finish();
}
/* Der wichtigste Fall: zwei Gegenstellen fragen ohne Pause, MQTT samt Discovery und Wiederverbindung bleibt ungestoert */
#define LL   "FE80::FF:FE43:362A"
static void a16(uint8_t *a, const char *hex) { uint32_t i; unsigned v; for (i = 0; i < 16u; i++) { (void)sscanf(hex + 2u * i, "%2x", &v); a[i] = (uint8_t)v; } }
static int open6(uint32_t i, const char *from, const uint8_t *prefix)
{
    uint8_t f[16], t[16];

    a16(f, from);
    net_sim_eui(&g_l, prefix, t);
    net_sim_mc_open6(&g_l, i, f, t);
    run(3000);
    return g_l.mc[i].st == 2;
}
static int pings6(const char *from, const uint8_t *prefix)
{
    uint8_t  f[16], t[16];
    uint32_t n = g_l.echoes;

    a16(f, from);
    net_sim_eui(&g_l, prefix, t);
    net_sim_ping6(&g_l, f, t);
    run(3000);
    return g_l.echoes == n + 1u;
}
static void net6(uint32_t prefixes)
{
    g_l.v6 = 1;
    g_l.prefixes = prefixes;
    a16(g_l.prefix[0], "20010db8000100000000000000000000");
    a16(g_l.prefix[1], "fd12345678900001" "0000000000000000");
}
/* Verstuemmelte IPv6-Rahmen mit richtiger Pruefsumme, damit sie bis in die Auswertung kommen */
static uint32_t csum(const uint8_t *f, uint32_t n, uint32_t next)
{
    uint32_t a = next + n, i;

    for (i = 0; i < 32u; i += 2u) a += (uint32_t)f[22u + i] << 8 | f[23u + i];
    for (i = 0; i < n; i++) a += i & 1u ? f[54u + i] : (uint32_t)f[54u + i] << 8;
    while (a >> 16) a = (a & 0xFFFFu) + (a >> 16);
    return ~a & 0xFFFFu;
}
static void fuzz6(uint32_t rounds)
{
    static const uint8_t type[] = { 134, 135, 136, 137, 2, 130, 131, 128, 1, 133 }, next[] = { 0, 6, 17, 43, 44, 58, 58, 58, 58, 60 };
    uint8_t  f[300];
    uint32_t r, i, n, c, o;

    for (r = 0; r < rounds; r++) {
        memset(f, 0, sizeof f);
        n = 8u + edge_rand() % 200u;
        for (i = 54; i < 54u + n; i++) f[i] = edge_rand() % 3u ? 0u : (uint8_t)(edge_rand() >> 7);
        memcpy(f, g_s.mac, 6u); f[6] = 2u; f[11] = (uint8_t)(edge_rand() % 5u);
        f[12] = 0x86u; f[13] = 0xDDu; f[14] = 0x60u;
        f[19] = (uint8_t)(edge_rand() % 8u ? n : edge_rand());
        f[20] = next[edge_rand() % sizeof next];
        f[21] = edge_rand() % 6u ? 255u : 1u;
        a16(f + 22, "fe800000000000000000000000000001");
        f[37] = f[11];
        if (edge_rand() % 6u == 0u) for (i = 22; i < 38u; i++) f[i] = (uint8_t)(edge_rand() >> 5);
        if (edge_rand() % 9u == 0u) memset(f + 22, 0, 16u);
        if (edge_rand() % 2u) net_sim_eui(&g_l, edge_rand() % 2u ? NULL : g_l.prefix[0], f + 38); else a16(f + 38, "ff020000000000000000000000000001");
        f[54] = type[edge_rand() % sizeof type]; f[55] = 0u;
        if (f[20] == 58u && edge_rand() % 4u) {                    /* Optionen, die meist stimmen */
            if (f[54] == 135u || f[54] == 136u) net_sim_eui(&g_l, edge_rand() % 2u ? NULL : g_l.prefix[0], f + 62);
            for (o = 54u + (f[54] == 134u ? 16u : 24u); o + 2u < 54u + n; o += f[o + 1u] ? 8u * f[o + 1u] : 8u) {
                f[o] = (uint8_t)(1u + edge_rand() % 6u); f[o + 1u] = (uint8_t)(edge_rand() % 7u ? (f[o] == 3u ? 4u : 1u) : edge_rand() % 9u);
                if (f[o] == 3u && o + 16u < sizeof f) f[o + 2u] = (uint8_t)(edge_rand() % 3u ? 64u : edge_rand());
            }
        }
        c = f[20] == 6u ? 16u : f[20] == 17u ? 6u : 2u;
        if (f[20] == 6u && n >= 20u) { f[54] = 0x90u; f[56] = 1u; f[57] = 0xF6u; f[66] = 0x50u; }
        if (c + 1u < n) { f[54u + c] = f[55u + c] = 0u; i = csum(f, n, f[20]); f[54u + c] = (uint8_t)(i >> 8); f[55u + c] = (uint8_t)i; }
        (void)chip_sim_eth(&g_s, f, 54u + n, 1u);
        run(edge_rand() % 50u ? 3u : 1500u);
    }
}
static void n23_ipv6(void)
{
    static const uint8_t all[6] = { 0x33, 0x33, 0, 0, 0, 1 };
    const modbus_tcp_stats_t *st = modbus_tcp_stats();
    edge_config_t c;
    uint32_t      i, n;
    uint8_t       a[16], b[16];
    struct { const char *from; int prefix; int ok; const char *what; } k[] = {
        { "fe80000000000000" "0000000000000099", -1, 1, "fe80 an fe80" },
        { "fd12345678900001" "0000000000000099",  1, 1, "eigenes ULA-Netz" },
        { "fd12345678900002" "0000000000000099",  1, 0, "ULA, anderes Subnetz" },
        { "fd99345678900001" "0000000000000099",  1, 0, "fremdes ULA-Netz" },
        { "20010db800010000" "0000000000000099",  0, 0, "oeffentlich, selbes Netz" },
        { "20010db800020000" "0000000000000099",  0, 0, "oeffentlich, Internet" },
        { "20010db800020000" "0000000000000099",  1, 0, "Internet an ULA" },
        { "fe80000000000001" "0000000000000099", -1, 0, "fe80 mit Bits ausserhalb /64" },
    };

    world("IPv6 aus");                                                         /* kein einziger IPv6-Rahmen, auch nicht auf Ansprache */
    c = conf(); c.options = CFG_OPT_MODBUS;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    net6(1u); g_l.v6 = 0;
    for (i = 0; i < 5u; i++) { net_sim_ra(&g_l, 1); net_sim_eui(&g_l, NULL, a); a16(b, k[0].from); net_sim_ping6(&g_l, b, a); run(3000); }
    good();
    CHECK(g_l.v6_frames == 0u && g_l.echoes == 0u && g_s.mcast_sets == 0u && g_n.drv.mcast == 0u && eth6(IP6_NONE) == IP6_ADDRS && ip_port_stats()->rx_dropped == 0u);
    finish();

    world("IPv6 ein");
    net6(2u);
    c = conf(); c.options = CFG_OPT_MODBUS | CFG_OPT_IPV6;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u);
    good();
    CHECK(g_n.drv.mcast == 1u && g_s.mcast_sets == 1u && g_s.mcast_n == 2u && memcmp(g_s.mcast, all, 6u) == 0);
    CHECK(g_s.mcast[6] == 0x33u && g_s.mcast[8] == 0xFFu && memcmp(g_s.mcast + 9, g_s.mac + 3, 3u) == 0);
    CHECK(addr6(0u, IP6_VALID, LL) && addr6(1u, IP6_VALID, "2001:DB8:1::FF:FE43:362A") && addr6(2u, IP6_VALID, "FD12:3456:7890:1:0:FF:FE43:362A") && eth6(IP6_NONE) == 1u);
    CHECK(g_l.rs >= 1u && g_l.dads == 3u && g_l.mlds >= 1u && g_l.mld_group[11] == 1u && g_l.mld_group[12] == 0xFFu && memcmp(g_l.mld_group + 13, g_s.mac + 3, 3u) == 0);
    CHECK(pings6(k[5].from, g_l.prefix[0]) && pings6(k[0].from, NULL));
    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        int ext;

        for (ext = 0; ext < 2; ext++) {                                       /* auch hinter einem Erweiterungskopf versteckt */
            n = st->blocked;
            g_l.mc[2].ext = ext;
            if (open6(2u, k[i].from, k[i].prefix < 0 ? NULL : g_l.prefix[k[i].prefix]) != k[i].ok) { printf("  %s, Kopf %d: %d\n", k[i].what, ext, g_l.mc[2].st); CHECK(0); }
            if (k[i].ok) { CHECK(reads(2u) && st->blocked == n); net_sim_mc_rst(&g_l, 2u); run(200); }
            else { CHECK(g_l.mc[2].st == 1 && st->blocked > n && st->conns == 0u); g_l.mc[2].st = 0; }      /* keine Antwort, auch kein RST */
        }
    }
    g_l.mc[2].ext = 0;
    CHECK(opened(0u, NS_OTHER) && reads(0u) && open6(1u, k[1].from, g_l.prefix[1]) && reads(1u) && reads(0u) && st->conns == 2u);       /* IPv4 und IPv6 zugleich */
    for (i = 0; i < 30u; i++) { run(4000); CHECK(reads(0u) && reads(1u)); }
    CHECK(online() && g_l.connects == 1u && state_fresh() && g_l.nas >= 1u);

    n = g_l.connects;                                                         /* WLAN weg und wieder da */
    chip_sim_lose(&g_s, 5u, 7u); run(300);
    CHECK(eth6(IP6_NONE) == IP6_ADDRS && st->conns == 0u);
    CHECK(until_online(60000) < 40000u); good();
    CHECK(g_l.connects > n && eth6(IP6_VALID) == 3u && open6(1u, k[0].from, NULL) && reads(1u));

    c.options = CFG_OPT_MODBUS;                                               /* abschalten */
    CHECK(start(&c) == 0 && until_online(60000) < 40000u);
    n = g_l.v6_frames; run(20000);
    CHECK(g_l.v6_frames == n && eth6(IP6_NONE) == IP6_ADDRS && online());
    finish();

    world("IPv6 ohne Router");
    net6(0u); g_l.ra_silent = 1;
    c.options = CFG_OPT_MODBUS | CFG_OPT_IPV6;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u); good(); run(30000);
    CHECK(addr6(0u, IP6_VALID, LL) && eth6(IP6_VALID) == 1u && g_l.rs >= 1u && g_l.rs <= 4u && open6(0u, k[0].from, NULL) && reads(0u));
    CHECK(!open6(1u, k[1].from, NULL) && st->blocked >= 1u);                  /* ohne eigene ULA-Adresse gibt es kein eigenes ULA-Netz */
    finish();

    world("IPv6 Adresse doppelt");
    net6(1u); g_l.v6_dup = 1;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u); good();
    CHECK(addr6(0u, IP6_DUPLICATE, LL) && eth6(IP6_VALID) == 0u && opened(0u, NS_OTHER) && reads(0u));
    finish();

    world("IPv6 Access Point schickt Multicast zurueck");
    net6(2u); g_l.v6_echo = 1;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u); good();
    CHECK(eth6(IP6_VALID) == 3u);
    finish();

    world("IPv6 Chip lehnt Multicast ab");
    net6(1u);
    g_s.bad_name = "mcast_list"; g_s.bad_status = 0xFFFFFFE9u;
    CHECK(start(&c) == 0 && until_online(20000) < 6000u); good();
    CHECK(g_n.drv.mcast == 2u && g_n.drv.fail_total == 0u && online() && opened(0u, NS_OTHER) && reads(0u));
    finish();

    world("IPv6 Praefix laeuft ab");
    net6(1u); g_l.ra_valid = 7300u; g_l.ra_pref = 7300u;                      /* RFC 4862: unter zwei Stunden wirkt eine Verkuerzung nicht */
    CHECK(start(&c) == 0 && until_online(20000) < 6000u); good();
    CHECK(eth6(IP6_VALID) == 2u);
    g_l.ra_silent = 1; g_state_ms = 0u;
    run(7400000u);
    CHECK(eth6(IP6_VALID) == 1u && online() && g_l.connects == 1u);
    finish();

    world("IPv6 verstuemmelte Rahmen");
    net6(2u);
    CHECK(start(&c) == 0 && until_online(20000) < 6000u); good();
    g_state_ms = 0u;
#ifdef __SANITIZE_ADDRESS__
    fuzz6(6000u);
#else
    fuzz6(20000u);
#endif
    g_state_ms = 5000u;
    if (g_l.violations != 0u) printf("  Folge der erfundenen Praefixe und Adressen, erwartet: %s\n", g_l.what);
    CHECK(strncmp(g_l.what, "IPv6", 4u) == 0 || strncmp(g_l.what, "NS", 2u) == 0 || g_l.violations == 0u);
    g_l.violations = 0u;
    CHECK(online() && g_l.connects == 1u && opened(0u, NS_OTHER) && reads(0u));      /* IPv4 laeuft unbeirrt */
    g_l.ra_silent = 0; chip_sim_lose(&g_s, 5u, 7u); run(300);                        /* nach dem naechsten Verbinden ist alles vergessen */
    CHECK(until_online(60000) < 40000u); good();
    CHECK(addr6(0u, IP6_VALID, LL) && eth6(IP6_VALID) == 3u);
    finish();

    world("IPv6 mit Verlust und Dopplung");
    net6(2u); g_l.loss = 10u; g_l.dup = 10u; g_l.seed = 6u;
    CHECK(start(&c) == 0 && until_online(120000) < 120000u); run(60000);
    CHECK(eth6(IP6_VALID) >= 1u && eth6(IP6_DUPLICATE) == 0u);
    g_l.loss = g_l.dup = 0u;
    CHECK(until_online(120000) < 120000u); good();
    finish();
}

static void n16_load(void)
{
    static const uint8_t r1[] = { 3, 0, 0, 0, 32 };
    edge_config_t c = conf();
    uint8_t       q[20];
    uint32_t      i, t, n, done[2] = { 0u, 0u }, heap = lwip_stats.mem.err, seg = lwip_stats.memp[MEMP_TCP_SEG]->err, pcb = lwip_stats.memp[MEMP_TCP_PCB]->err;
    uint32_t      pool = lwip_stats.memp[MEMP_PBUF_POOL]->err;

    world("Dauerlast");
    c.options = CFG_OPT_MODBUS | CFG_OPT_GAS | CFG_OPT_MGAS;                            /* laengste Discovery */
    CHECK(start(&c) == 0);
    run(4000);
    lwip_stats.mem.max = lwip_stats.mem.used;
    lwip_stats.memp[MEMP_PBUF_POOL]->max = lwip_stats.memp[MEMP_PBUF_POOL]->used;
    for (t = 0; t < 300000u; t++) {
        for (i = 0; i < 2u; i++) {
            if (g_l.mc[i].st != 1 && g_l.mc[i].st != 2) net_sim_mc_open(&g_l, i, i ? NS_BROKER : NS_OTHER);
            else if (g_l.mc[i].st == 2 && g_l.mc[i].out_n == 0u && (g_l.mc[i].in_n == 0u ? t % 500u == 0u || done[i] == 0u : take(i) == 66u)) {
                done[i]++;
                n = adu(q, r1, 5u);
                net_sim_mc_send(&g_l, i, q, n);
            }
        }
        if (t % 7000u == 3000u) (void)net_sim_publish(&g_l, LED "rgb/set", t % 14000u == 3000u ? "ON" : "OFF", t % 14000u == 3000u ? 2u : 3u, 1, 0);
        if (t == 100000u) net_sim_close(&g_l);
        run(1);
    }
    printf("  Dauerlast 300 s: %lu und %lu Anfragen, Heap hoechstens %lu von %d, Empfangspuffer hoechstens %lu von %d, verworfen %lu/%lu\n", (unsigned long)done[0],
           (unsigned long)done[1], (unsigned long)lwip_stats.mem.max, MEM_SIZE, (unsigned long)lwip_stats.memp[MEMP_PBUF_POOL]->max, PBUF_POOL_SIZE,
           (unsigned long)ip_port_stats()->rx_dropped, (unsigned long)ip_port_stats()->tx_dropped);
    CHECK(done[0] > 5000u && done[1] > 5000u && modbus_tcp_stats()->accepted == 2u && modbus_tcp_stats()->dropped == 0u);
    CHECK(online() && g_l.connects == 2u && state_fresh() && ip_port_stats()->cmd_ok >= 25u);
    CHECK(lwip_stats.mem.err == heap && lwip_stats.memp[MEMP_TCP_SEG]->err == seg && lwip_stats.memp[MEMP_TCP_PCB]->err == pcb && lwip_stats.memp[MEMP_PBUF_POOL]->err == pool);
    CHECK(ip_port_stats()->rx_dropped == 0u && ip_port_stats()->tx_dropped == 0u);
    finish();
}

/* Wie n16, aber gestapelte und zerstueckelte Anfragen bei knappem Guthaben des Chips: Rahmen duerfen verloren gehen, MQTT nicht */
static void n18_pressure(void)
{
    static const uint8_t r1[] = { 4, 0, 0, 0, 32 };
    edge_config_t c = conf();
    uint8_t       q[60];
    uint32_t      i, k, t, n, done = 0u, heap = lwip_stats.mem.err, seg = lwip_stats.memp[MEMP_TCP_SEG]->err;

    world("Dauerlast bei knappem Guthaben");
    c.options = CFG_OPT_MODBUS | CFG_OPT_GAS | CFG_OPT_MGAS;
    g_s.credit_window = 2u;
    CHECK(start(&c) == 0);
    run(5000);
    g_l.mc_split = 7u;
    lwip_stats.mem.max = lwip_stats.mem.used;
    lwip_stats.memp[MEMP_PBUF_POOL]->max = lwip_stats.memp[MEMP_PBUF_POOL]->used;
    for (t = 0; t < 120000u; t++) {
        for (i = 0; i < 2u; i++) {
            ns_client_t *m = &g_l.mc[i];
            if (m->st != 1 && m->st != 2) net_sim_mc_open(&g_l, i, i ? NS_BROKER : NS_OTHER);
            else if (m->st == 2 && m->out_n == 0u && m->in_n % (3u * 73u) == 0u && (t % 200u == 0u || m->in_n != 0u)) {
                done += m->in_n / 73u;
                m->in_n = 0u;
                for (n = 0, k = 0; k < 3u; k++) n += adu(q + n, r1, 5u);
                net_sim_mc_send(&g_l, i, q, n);
            }
        }
        run(1);
    }
    printf("  knappes Guthaben 120 s: %lu Anfragen, Heap hoechstens %lu von %d, Empfangspuffer hoechstens %lu von %d, verworfen %lu/%lu, wartend %lu\n", (unsigned long)done,
           (unsigned long)lwip_stats.mem.max, MEM_SIZE, (unsigned long)lwip_stats.memp[MEMP_PBUF_POOL]->max, PBUF_POOL_SIZE,
           (unsigned long)ip_port_stats()->rx_dropped, (unsigned long)ip_port_stats()->tx_dropped, (unsigned long)ip_port_stats()->tx_queued);
    CHECK(done > 200u);
    CHECK(online() && g_l.connects == 1u);
    CHECK(state_fresh());
    CHECK(announced());
    CHECK(lwip_stats.mem.err == heap && lwip_stats.memp[MEMP_TCP_SEG]->err == seg);
    finish();
}

/* Messreihe: Was geht verloren, wenn MQTT und Modbus zugleich laufen? Je Zeile 300 s mit einem Messwert alle 3 s, dazu alle 7 s
 * eine Farbe ueber MQTT. Verlust = Messwert nie beim Broker, Anfrage ohne richtige Antwort, Befehl nicht ausgefuehrt.
 * lossless = 1: Diese Bedingungen sichert die Doku zu (docs/modbus.md), hier darf nichts fehlen. */
static void n19_matrix(void)
{
    static const struct { const char *name; uint8_t clients, credit, loss, outage, lossless; uint16_t every; } k[] = {
        { "ohne Modbus",                   0, 0,  0, 0, 1,    0 }, { "1 Gegenstelle, 1 s",            1, 0,  0, 0, 1, 1000 },
        { "2 Gegenstellen, 1 s",           2, 0,  0, 0, 1, 1000 }, { "2 Gegenstellen, 100 ms",        2, 0,  0, 0, 1,  100 },
        { "2 Gegenstellen, 10 ms",         2, 0,  0, 0, 1,   10 }, { "ohne Modbus, 5 % Verlust",      0, 0,  5, 0, 0,    0 },
        { "2, 1 s, 5 % Verlust",           2, 0,  5, 0, 0, 1000 }, { "2, 100 ms, 5 % Verlust",        2, 0,  5, 0, 0,  100 },
        { "ohne Modbus, 20 % Verlust",     0, 0, 20, 0, 0,    0 }, { "2, 1 s, 20 % Verlust",          2, 0, 20, 0, 0, 1000 },
        { "ohne Modbus, Guthaben 2",       0, 2,  0, 0, 0,    0 }, { "2, 1 s, Guthaben 2",            2, 2,  0, 0, 0, 1000 },
        { "2, 100 ms, Guthaben 2",         2, 2,  0, 0, 0,  100 }, { "ohne Modbus, Broker 20 s weg",  0, 0,  0, 1, 0,    0 },
        { "2, 1 s, Broker 20 s weg",       2, 0,  0, 1, 0, 1000 },
    };
    static const uint8_t r1[] = { 3, 0, 0, 0, 32 };
    static uint8_t seen[200];
    uint32_t c, i, t, n, first, last, pubs, late, asked, good_n, lost, cmds, ok0, reopen, due[2], sent_at[2], slow;
    uint16_t tid[2];
    uint8_t  busy[2], q[20];
    char     text[12];

    printf("  %-30s %9s %8s %9s %9s %8s %9s %7s\n", "Messreihe, je 300 s", "Messwerte", "verloren", "spaet ms", "Anfragen", "verloren", "Antw. ms", "Befehle");
    for (c = 0; c < sizeof k / sizeof k[0]; c++) {
        edge_config_t cf = conf();

        world(k[c].name);
        cf.options = k[c].clients != 0u ? CFG_OPT_MODBUS : 0u;
        g_s.credit_window = k[c].credit;
        g_state_ms = 3000u;
        CHECK(start(&cf) == 0 && until_online(60000) < 60000u);
        run(5000);
        g_l.loss = k[c].loss;
        memset(seen, 0, sizeof seen);
        memset(busy, 0, sizeof busy);
        first = g_states; pubs = g_l.pubs; ok0 = ip_port_stats()->cmd_ok;
        late = asked = good_n = cmds = reopen = slow = 0u;
        due[0] = due[1] = g_now;
        for (t = 0; t < 320000u; t++) {
            if (t == 300000u) { g_state_ms = 0u; g_l.loss = 0u; }          /* Nachlauf: was unterwegs ist, darf ankommen */
            for (i = 0; i < k[c].clients; i++) {
                ns_client_t *m = &g_l.mc[i];

                if (m->st != 1 && m->st != 2) {
                    if (t >= 300000u) continue;
                    if (busy[i]) { busy[i] = 0u; reopen++; }
                    net_sim_mc_open(&g_l, i, i ? NS_BROKER : NS_OTHER);
                } else if (m->st == 2 && busy[i] && m->in_n >= 73u) {
                    if (((uint32_t)m->in[0] << 8 | m->in[1]) == tid[i] && take(i) == 66u) good_n++;
                    busy[i] = 0u;
                    if (g_now - sent_at[i] > slow) slow = g_now - sent_at[i];
                } else if (m->st == 2 && !busy[i] && t < 300000u && (int32_t)(g_now - due[i]) >= 0) {
                    n = adu(q, r1, 5u);
                    tid[i] = (uint16_t)g_tid;
                    busy[i] = 1u; asked++; sent_at[i] = g_now;
                    due[i] = g_now + k[c].every;
                    net_sim_mc_send(&g_l, i, q, n);
                }
            }
            if (t % 7000u == 3500u && t < 300000u && g_l.online && g_l.filter[0] != '\0') {
                cmds++;
                (void)snprintf(text, sizeof text, "%u,0,1", (unsigned)(cmds % 250u));
                (void)net_sim_publish(&g_l, LED "farbe/set", text, (uint32_t)strlen(text), 1, 0);
            }
            if (k[c].outage && t == 100000u) { net_sim_close(&g_l); g_l.tcp_reset = 1; }
            if (k[c].outage && t == 120000u) g_l.tcp_reset = 0;
            run(1);
            for (; pubs != g_l.pubs; pubs++) {
                i = pubs % NS_MSGS;
                if (strcmp(g_l.msg[i].topic, "homesphere/edge/edge-test1/telemetry") != 0) continue;
                n = (uint32_t)strtoul((const char *)g_l.msg[i].data + strlen("{\"v\":1,\"t\":21.5,\"h\":"), NULL, 10);
                if (n <= first || n - first >= sizeof seen) continue;
                seen[n - first]++;
                if (g_now - (g_t0 + n * 3000u) > late) late = g_now - (g_t0 + n * 3000u);
            }
        }
        last = g_states;
        for (lost = 0, n = first + 1u; n <= last; n++) if (seen[n - first] == 0u) lost++;
        printf("  %-30s %9lu %8lu %9lu %9lu %8lu %9lu %3lu/%-3lu Neuverbindungen MQTT %lu, Modbus %lu, Puffer ein/aus %lu/%lu, Heap %lu\n", k[c].name, (unsigned long)(last - first), (unsigned long)lost,
               (unsigned long)late, (unsigned long)asked, (unsigned long)(asked - good_n), (unsigned long)slow, (unsigned long)(ip_port_stats()->cmd_ok - ok0), (unsigned long)cmds, (unsigned long)(g_l.connects - 1u),
               (unsigned long)reopen, (unsigned long)ip_port_stats()->rx_dropped, (unsigned long)ip_port_stats()->tx_dropped, (unsigned long)lwip_stats.mem.max);
        CHECK(last - first >= 99u && online());
        if (k[c].lossless) {
            CHECK(lost == 0u && asked == good_n && cmds >= 42u && ip_port_stats()->cmd_ok - ok0 == cmds && late < 1000u && g_l.connects == 1u && reopen == 0u);
        }
        finish();
    }
}

/* Schlimmster Augenblick: Der Broker trennt zwoelfmal, und jedes Mal treffen alle Anmeldungen (beide Gassensoren), LED-Zustaende,
 * das Abo, fuenf LED-Befehle und Messwerte auf zwei Gegenstellen, die ohne Pause fragen. Verlust = etwas davon fehlt danach.
 * phase: 1 = die Anfragen beginnen im selben Takt wie die Messwerte; hung: eine Gegenstelle stellt je Verbindung 20 Anfragen auf einmal und nimmt keine Antwort ab */
static void n20_burst(void)
{
    static const struct { const char *name; int clients, phase, hung; uint32_t credit; } k[] = {
        { "ohne Modbus", 0, 0, 0, 0u }, { "2 Gegenstellen, versetzt", 2, 0, 0, 0u }, { "2 Gegenstellen, im selben Takt", 2, 1, 0, 0u },
        { "1 fragt, 1 haengt", 2, 1, 1, 0u }, { "1 fragt, 1 haengt, Guthaben 3", 2, 1, 1, 3u },
    };
    static const uint8_t r1[] = { 3, 0, 0, 0, 32 };
    uint32_t c, i, j, t, n, pubs, cycle, ok0, cmds, missing, late, asked, answered, reopen, from, states, slow, heap = lwip_stats.mem.err, seg = lwip_stats.memp[MEMP_TCP_SEG]->err;
    uint8_t  q[300], got[DISCOVERY_COUNT + 4u], busy[2];
    char     text[12], topic[65];

    printf("  %-32s %9s %9s %9s %9s %9s\n", "Schub, 12 Wiederverbindungen", "fehlend", "fertig ms", "Befehle", "Anfragen", "Antworten");
    for (c = 0; c < sizeof k / sizeof k[0]; c++) {
        edge_config_t cf = conf();

        world(k[c].name);
        cf.options = CFG_OPT_GAS | CFG_OPT_MGAS | (k[c].clients != 0 ? CFG_OPT_MODBUS : 0u);
        g_s.credit_window = (uint8_t)k[c].credit;
        g_state_ms = 3000u;
        CHECK(start(&cf) == 0 && until_online(60000) < 60000u);
        run(5000);
        ok0 = ip_port_stats()->cmd_ok;
        cmds = missing = late = asked = answered = reopen = slow = 0u;
        memset(busy, 0, sizeof busy);
        lwip_stats.mem.max = lwip_stats.mem.used;
        for (cycle = 0; cycle < 12u; cycle++) {
            const net_msg_t *m = discovery_messages(&g_n.disc);

            while ((g_now - g_t0) % 3000u != 1500u) run(1);     /* kein Messwert ist gerade unterwegs */
            net_sim_close(&g_l);
            pubs = g_l.pubs; memset(got, 0, sizeof got);
            from = states = 0u;
            for (t = 0; t < 20000u; t++) {
                for (i = 0; i < (uint32_t)k[c].clients; i++) {
                    ns_client_t *x = &g_l.mc[i];

                    x->no_ack = k[c].hung && i == 1u && x->st == 2;
                    if (x->st != 1 && x->st != 2) { if (busy[i]) reopen++; busy[i] = 0u; net_sim_mc_open(&g_l, i, i ? NS_BROKER : NS_OTHER); x->no_ack = 0; }
                    else if (x->st == 2 && x->no_ack && x->out_n == 0u) { for (n = 0, j = 0; j < 20u; j++) n += adu(q + n, r1, 5u); net_sim_mc_send(&g_l, i, q, n); x->in_n = 0u; }
                    else if (x->st == 2 && !x->no_ack && (!busy[i] || x->in_n >= 73u)) {
                        if (busy[i] && take(i) == 66u) answered++;
                        busy[i] = 0u;
                        if (k[c].phase && (g_now - g_t0) % 100u != 0u) continue;
                        n = adu(q, r1, 5u);
                        net_sim_mc_send(&g_l, i, q, n);
                        busy[i] = 1u; asked++;
                    }
                }
                if (from == 0u && g_l.connects == cycle + 2u && g_l.online && g_l.filter[0] != '\0') {      /* Abo steht: fuenf Befehle mitten in den Schub */
                    from = t + 1u;
                    for (j = 0; j < 5u; j++) {
                        cmds++;
                        (void)snprintf(text, sizeof text, "%u,%u,7", (unsigned)(cycle + 1u), (unsigned)j);
                        (void)net_sim_publish(&g_l, LED "farbe/set", text, (uint32_t)strlen(text), 1, 0);
                    }
                    states = g_states;
                }
                run(1);
                for (; pubs != g_l.pubs; pubs++) {
                    const char *tp = g_l.msg[pubs % NS_MSGS].topic;

                    for (j = 0; j < DISCOVERY_COUNT; j++) if (strcmp(tp, m[j].topic) == 0 && !got[j]) { got[j] = 1u; slow = t; }
                    for (j = 0; j < 3u; j++) { (void)snprintf(topic, sizeof topic, LED "%s", led_ctl_name((led_item_t)j)); if (strcmp(tp, topic) == 0) got[DISCOVERY_COUNT + j] = 1u; }
                    if (strstr(tp, "/availability") != NULL) got[DISCOVERY_COUNT + 3u] = 1u;
                }
            }
            for (j = 0; j < sizeof got; j++) missing += got[j] == 0u;
            if (slow > late) late = slow;
            missing += g_states - states < 3u || !state_fresh();
            (void)snprintf(text, sizeof text, "%u,4,7", (unsigned)(cycle + 1u));
            missing += !last_is(LED "farbe", text, 1);
        }
        printf("  %-32s %9lu %9lu %5lu/%-3lu %9lu %9lu  MQTT-Verbindungen %lu, Modbus getrennt %lu, Heap hoechstens %lu, Rahmen verworfen %lu/%lu\n", k[c].name, (unsigned long)missing, (unsigned long)late,
               (unsigned long)(ip_port_stats()->cmd_ok - ok0), (unsigned long)cmds, (unsigned long)asked, (unsigned long)answered, (unsigned long)g_l.connects,
               (unsigned long)modbus_tcp_stats()->dropped, (unsigned long)lwip_stats.mem.max, (unsigned long)ip_port_stats()->rx_dropped, (unsigned long)ip_port_stats()->tx_dropped);
        CHECK(missing == 0u && cmds == 60u && ip_port_stats()->cmd_ok - ok0 == cmds && g_l.connects == 13u && late < 10000u);
        CHECK(asked - answered <= 2u + reopen);
        for (i = 0; i < NS_MC; i++) g_l.mc[i].no_ack = 0;
        finish();
    }
    CHECK(lwip_stats.mem.err == heap && lwip_stats.memp[MEMP_TCP_SEG]->err == seg);
}

int main(void)
{
    uint32_t i;

    setvbuf(stdout, NULL, _IOLBF, 0);
    g_rnd = 0x43362u;
    for (i = 0; i < FW_LEN; i++) g_fw[i] = (uint8_t)(edge_rand() >> 9);
    for (i = 0; i < NV_LEN; i++) g_nv[i] = (uint8_t)(edge_rand() >> 9);
#ifdef EDGE_ONLY_V6                            /* gegenprobe_sys.py: nur diese Faelle */
    n12_queue();
    n23_ipv6();
    return g_fail != 0;
#endif
    n00_wrap();
    n01_start();
    n02_static();
    n03_refused();
    n04_blocked();
    n05_lost();
    n06_lockout();
    n07_reconfigure();
    n08_loss();
    n09_hostile();
    n10_credit();
    n11_long();
    n12_queue();
    n13_mac();
    n14_led();
    n21_restart();
    n22_txp();
    n15_modbus();
    n23_ipv6();
    n16_load();
    n17_split();
    n18_pressure();
    n19_matrix();
    n20_burst();
    printf("  lwIP-Speicher: Heap hoechstens %lu Byte, Empfangspuffer hoechstens %lu von %d\n", (unsigned long)lwip_stats.mem.max,
           (unsigned long)lwip_stats.memp[MEMP_PBUF_POOL]->max, PBUF_POOL_SIZE);
    printf("edge_net: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail != 0;
}
