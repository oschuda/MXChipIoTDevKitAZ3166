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
#include "lwip/stats.h"
#include "net_sim.h"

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
static net_sim_t   g_l;
static edge_net_t  g_n;
static uint32_t    g_now, g_t0, g_rnd, g_states;
static uint32_t    g_secret;        /* Rahmen mit WLAN-Kennwort, oder Broker-Kennwort ausserhalb von CONNECT */
static uint32_t    g_state_ms;      /* so oft meldet die Anwendung Messwerte, 0 = nie */

uint32_t edge_rand(void)
{
    g_rnd ^= g_rnd << 13; g_rnd ^= g_rnd >> 17; g_rnd ^= g_rnd << 5;
    return g_rnd * 0x9E3779B1u;
}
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

    return edge_net_start(&g_n, &b, &blob, c);
}
/* Neuer Lauf: frischer Chip, frisches Netz. lwIP selbst laeuft ueber alle Faelle hinweg weiter, wie im Dauerbetrieb. */
static void world(const char *name)
{
    g_case = name;
    edge_net_stop(&g_n);
    chip_sim_init(&g_s);
    g_s.fw = g_fw; g_s.fw_len = FW_LEN; g_s.nvram = g_nv; g_s.nvram_len = NV_LEN; g_s.ap_ssid = SSID; g_s.ap_psk = PSK;
    net_sim_init(&g_l, to_chip, &g_s, g_s.mac);
    g_l.user = "edge"; g_l.pass = BPW;
    g_s.on_eth = from_chip; g_s.eth_ctx = &g_l;
    g_secret = g_states = 0u;
    g_state_ms = 5000u;
    chip_sim_time(&g_s, g_now);
    net_sim_time(&g_l, g_now);
    g_t0 = g_now;
}
static void run(uint32_t ms)        /* 1 ms je Durchlauf, solange etwas unterwegs ist, sonst 10 ms */
{
    uint32_t end = g_now + ms, i, dt;
    char     j[40];

    while (g_now != end) {
        dt = g_s.q_n != 0u || g_l.c.out_n != 0u || g_n.drv.cmd != 0u || (g_n.drv.state >= BCM_ST_BOOT && g_n.drv.state <= BCM_ST_CONFIG) ? 1u : 10u - (g_now - g_t0) % 10u;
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
static int online(void) { return net_mqtt_state(&g_n.net) == MQTT_ST_CONNECTED && g_l.online; }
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
/* Sucht in allen statischen Daten ausser denen der beiden Simulatoren, also auch in lwIP und seinem Heap. */
extern char __data_start, _end;
#if defined(__SANITIZE_ADDRESS__)
__attribute__((no_sanitize("address"), no_sanitize("undefined")))      /* liest mit Absicht ueber Objektgrenzen */
#endif
static int left_in_ram(const char *s)
{
    const volatile char *p = &__data_start, *e = &_end;
    uint32_t i;

    for (; p < e; p++) {
        if ((p >= (char *)&g_s && p < (char *)(&g_s + 1)) || (p >= (char *)&g_l && p < (char *)(&g_l + 1))) continue;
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
}
static void good(void)
{
    run(8000);
    CHECK(online() && announced() && state_fresh());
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
        { "falsche Adresse im DNS", IP_MQTT_TCP }, { "CONNACK byteweise", IP_MQTT_TCP }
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
        case 11: g_l.dns_addr = NS_OTHER; g_l.tcp_reset = 1; break;
        default: g_l.split = 1u; break;         /* lwIP verwirft ein zerteiltes CONNACK */
        }
        CHECK(start(&c) == 0);
        for (j = 0, seen = 0; j < 100u; j++) { run(1000); seen |= 1u << ip_port_stats()->mqtt_err; CHECK(net_mqtt_state(&g_n.net) != MQTT_ST_CONNECTED); }
        CHECK((seen & 1u << k[i].e) != 0u && (seen & ~(1u | 1u << k[i].e)) == 0u);      /* genau dieser Grund */
        CHECK(bcm_drv_is_up(&g_n.drv) && g_s.boots == 1u && g_l.pubs == 0u && g_l.connects <= 10u && g_l.syns <= 60u);
        g_l.dhcp_silent = g_l.dhcp_nak = g_l.arp_silent = g_l.dns_silent = g_l.dns_fail = g_l.tcp_silent = g_l.tcp_reset = g_l.connack_silent = 0;
        g_l.connack = 0u; g_l.pass = BPW; g_l.dns_addr = NS_BROKER; g_l.split = 0u;
        CHECK(until_online(200000) < 140000u);
        good(); finish();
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

int main(void)
{
    uint32_t i;

    setvbuf(stdout, NULL, _IOLBF, 0);
    g_rnd = 0x43362u;
    for (i = 0; i < FW_LEN; i++) g_fw[i] = (uint8_t)(edge_rand() >> 9);
    for (i = 0; i < NV_LEN; i++) g_nv[i] = (uint8_t)(edge_rand() >> 9);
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
    printf("  lwIP-Speicher: Heap hoechstens %lu Byte, Empfangspuffer hoechstens %lu von %d\n", (unsigned long)lwip_stats.mem.max,
           (unsigned long)lwip_stats.memp[MEMP_PBUF_POOL]->max, PBUF_POOL_SIZE);
    printf("edge_net: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail != 0;
}
