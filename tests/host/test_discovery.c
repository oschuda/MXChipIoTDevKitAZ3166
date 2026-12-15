/*
 * test_discovery.c - Host-Tests fuer firmware/app/phase2/discovery.c samt Einreihung.
 * Fake-Ports, simulierte Zeit. Kein Board, kein Netz, kein Broker.
 * Der Aufbau "net_tick, dann net_announce_pending" entspricht phase2_main.cpp.
 */
#include <stdio.h>
#include <string.h>
#include "discovery.h"

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(name, cond) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL %s: %s (Zeile %d)\n", name, #cond, __LINE__); } \
} while (0)

#define LOG_MAX 16u
static char     g_topic[LOG_MAX][MQTT_TOPIC_MAX + 1u];
static char     g_pl[LOG_MAX][MQTT_PAYLOAD_MAX + 1u];
static int      g_retain[LOG_MAX];
static uint32_t g_n;
static int      g_up = 1;
static int      g_join = WIFI_JOIN_OK;
static int      g_fail_at = -1;      /* publish-Nummer, die einmal fehlschlaegt */

static int  w_ok(void *c) { (void)c; return 0; }
static int  w_start(void *c, const wifi_cred_t *cr) { (void)c; (void)cr; return 0; }
static int  w_poll(void *c) { (void)c; return g_join; }
static int  w_up(void *c) { (void)c; return g_up; }
static void w_leave(void *c) { (void)c; }
static int  m_start(void *c, const mqtt_broker_t *b) { (void)c; (void)b; return 0; }
static int  m_one(void *c) { (void)c; return 1; }
static int  m_pub(void *c, const char *t, const uint8_t *p, uint32_t len, int retain)
{
    (void)c;
    if (g_fail_at == (int)g_n) {
        g_fail_at = -1;
        return -1;
    }
    if (g_n < LOG_MAX && len <= MQTT_PAYLOAD_MAX) {
        strcpy(g_topic[g_n], t);
        memcpy(g_pl[g_n], p, len);
        g_pl[g_n][len] = '\0';
        g_retain[g_n] = retain;
        g_n++;
    }
    return 0;
}

static const wifi_port_t WP = { NULL, w_ok, w_start, w_poll, w_up, w_leave };
static const mqtt_port_t MP = { NULL, m_start, w_ok, m_one, m_pub, w_leave };

static void setup(net_t *n)
{
    g_n = 0u;
    g_up = 1;
    g_join = WIFI_JOIN_OK;
    g_fail_at = -1;
    net_init(n);
    CHECK("setup cred", net_set_wifi_credentials(n, "TESTNETZ", "testpass123") == 0);
    CHECK("setup broker", net_set_mqtt_broker(n, "broker.test", 1883u, DISCOVERY_AVAIL_TOPIC) == 0);
    net_enable(n);
}

static void run(net_t *n, uint32_t *seen, uint32_t *t, uint32_t ticks)
{
    uint32_t i;
    for (i = 0u; i < ticks; i++) {
        net_tick(n, *t, &WP, &MP);
        (void)net_announce_pending(n, seen, discovery_messages(), DISCOVERY_COUNT);
        *t += NET_TICK_MS;
    }
}

/* online, Temperatur, Luftfeuchte in dieser Reihenfolge, alle retained, ab Eintrag from */
static void check_series(const char *name, uint32_t from)
{
    const net_msg_t *m = discovery_messages();
    CHECK(name, g_n == from + 3u);
    CHECK(name, strcmp(g_topic[from], DISCOVERY_AVAIL_TOPIC) == 0 && strcmp(g_pl[from], "online") == 0);
    CHECK(name, strcmp(g_topic[from + 1u], m[0].topic) == 0);
    CHECK(name, strcmp(g_topic[from + 2u], m[1].topic) == 0);
    CHECK(name, g_retain[from] == 1 && g_retain[from + 1u] == 1 && g_retain[from + 2u] == 1);
}

/* D1: Laengen, Topics und Pflichtfelder */
static void d1_content(void)
{
    static const char *const keys[] = {
        "\"name\":", "\"uniq_id\":", "\"stat_t\":\"" DISCOVERY_STATE_TOPIC "\"", "\"val_tpl\":",
        "\"unit_of_meas\":", "\"dev_cla\":", "\"stat_cla\":", "\"avty_t\":\"" DISCOVERY_AVAIL_TOPIC "\"",
        "\"dev\":{\"ids\":"
    };
    const net_msg_t *m = discovery_messages();
    uint32_t i;
    size_t k;

    for (i = 0u; i < DISCOVERY_COUNT; i++) {
        const char *s = (const char *)m[i].payload;
        uint32_t quotes = 0u;
        int depth = 0;
        printf("discovery: %s = %u Byte\n", m[i].topic, (unsigned)m[i].len);
        CHECK("D1 Laenge", m[i].len == strlen(s) && m[i].len <= MQTT_PAYLOAD_MAX);
        CHECK("D1 Topic", strlen(m[i].topic) <= MQTT_TOPIC_MAX);
        CHECK("D1 retained", m[i].retain == 1);
        for (k = 0u; k < sizeof keys / sizeof keys[0]; k++) {
            CHECK("D1 Feld", strstr(s, keys[k]) != NULL);
        }
        for (k = 0u; k < m[i].len; k++) {
            if (s[k] == '"') { quotes++; }
            if (s[k] == '{') { depth++; }
            if (s[k] == '}') { depth--; }
        }
        CHECK("D1 Klammern und Anfuehrungszeichen", depth == 0 && (quotes % 2u) == 0u);
    }
    CHECK("D1 eindeutige Topics", strcmp(m[0].topic, m[1].topic) != 0);
    CHECK("D1 Temperatur-Einheit", strstr((const char *)m[0].payload, "\xC2\xB0" "C") != NULL);
}

/* D2: Erster Aufbau sendet die Serie genau einmal */
static void d2_once(void)
{
    net_t n; uint32_t seen = 0u; uint32_t t = 0u;
    setup(&n);
    run(&n, &seen, &t, 100u);
    check_series("D2 Serie", 0u);
}

/* D3: WLAN-Abbruch und Neuaufbau senden die Serie erneut */
static void d3_reconnect(void)
{
    net_t n; uint32_t seen = 0u; uint32_t t = 0u;
    setup(&n);
    run(&n, &seen, &t, 100u);
    g_up = 0;
    g_join = WIFI_JOIN_PENDING;
    run(&n, &seen, &t, 20u);
    CHECK("D3 nichts gesendet ohne WLAN", g_n == 3u);
    g_up = 1;
    g_join = WIFI_JOIN_OK;
    run(&n, &seen, &t, 100u);
    check_series("D3 Serie erneut", 3u);
}

/* D4: publish-Fehler mitten in der Serie (Option a): FIFO geleert, nach Neuaufbau vollstaendig */
static void d4_publish_fail(void)
{
    net_t n; uint32_t seen = 0u; uint32_t t = 0u;
    setup(&n);
    g_fail_at = 1;                  /* "online" geht, die erste Config scheitert */
    run(&n, &seen, &t, 100u);
    CHECK("D4 Verlust gezaehlt", mqtt_lost(&n.mqtt) == 2u);
    CHECK("D4 zwei Verbindungsaufbauten", net_mqtt_connects(&n) == 2u);
    check_series("D4 Serie vollstaendig", 1u);
}

/* D5: ohne Port (Stand phase2_main.cpp) passiert nichts */
static void d5_no_port(void)
{
    net_t n; uint32_t seen = 0u; uint32_t i;
    setup(&n);
    for (i = 0u; i < 50u; i++) {
        net_tick(&n, i * NET_TICK_MS, NULL, NULL);
        CHECK("D5 ohne Wirkung", net_announce_pending(&n, &seen, discovery_messages(), DISCOVERY_COUNT) == 0);
    }
    CHECK("D5 FIFO leer", mqtt_outbox_count(&n.mqtt) == 0u && seen == 0u);
}

int main(void)
{
    d1_content();
    d2_once();
    d3_reconnect();
    d4_publish_fail();
    d5_no_port();
    printf("discovery: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
