/*
 * test_discovery.c - Host-Tests fuer firmware/app/phase2/discovery.c samt Einreihung.
 * Fake-Ports, simulierte Zeit. Kein Board, kein Netz, kein Broker.
 * Der Aufbau "net_tick, dann net_announce_pending" entspricht phase2_main.cpp.
 */
#include <stdio.h>
#include <string.h>
#include "discovery.h"

#define TEST_NODE "edge-test1"
static discovery_t g_d;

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
    CHECK("setup broker", net_set_mqtt_broker(n, "broker.test", 1883u, g_d.avail_topic) == 0);
    net_enable(n);
}

static void run(net_t *n, uint32_t *seen, uint32_t *t, uint32_t ticks)
{
    uint32_t i;
    for (i = 0u; i < ticks; i++) {
        net_tick(n, *t, &WP, &MP);
        (void)net_announce_pending(n, seen, discovery_messages(&g_d), DISCOVERY_BASE);
        *t += NET_TICK_MS;
    }
}

/* online und die vier Basis-Entitaeten in dieser Reihenfolge, alle retained, ab Eintrag from */
static void check_series(const char *name, uint32_t from)
{
    const net_msg_t *m = discovery_messages(&g_d);
    uint32_t i;
    CHECK(name, g_n == from + 1u + DISCOVERY_BASE);
    CHECK(name, strcmp(g_topic[from], "homesphere/edge/" TEST_NODE "/availability") == 0 && strcmp(g_pl[from], "online") == 0);
    for (i = 0u; i < DISCOVERY_BASE; i++) CHECK(name, strcmp(g_topic[from + 1u + i], m[i].topic) == 0 && g_retain[from + 1u + i] == 1);
    CHECK(name, g_retain[from] == 1);
}

/* D1: Laengen, Topics und Pflichtfelder */
static void d1_content(void)
{
    static const char *const keys[] = {
        "\"name\":", "\"uniq_id\":", "\"stat_t\":\"homesphere/edge/" TEST_NODE "/telemetry\"", "\"val_tpl\":",
        "\"unit_of_meas\":", "\"dev_cla\":", "\"stat_cla\":", "\"avty_t\":\"homesphere/edge/" TEST_NODE "/availability\"",
        "\"dev\":{\"ids\":\"" TEST_NODE "\",\"name\":\"EdgeNode " TEST_NODE "\"}",
        "\"uniq_id\":\"" TEST_NODE "_"
    };
    const net_msg_t *m = discovery_messages(&g_d);
    uint32_t i;
    size_t k;

    for (i = 0u; i < DISCOVERY_BASE; i++) {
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
    CHECK("D1 Topic Temperatur", strcmp(m[0].topic, "homeassistant/sensor/" TEST_NODE "/hts_temp/config") == 0);
    CHECK("D1 Topic Feuchte", strcmp(m[1].topic, "homeassistant/sensor/" TEST_NODE "/hts_hum/config") == 0);
    CHECK("D1 Luftdruck", strcmp(m[2].topic, "homeassistant/sensor/" TEST_NODE "/lps_press/config") == 0 && strstr((const char *)m[2].payload, "value_json.p}}") != NULL &&
          strstr((const char *)m[2].payload, "\"unit_of_meas\":\"hPa\"") != NULL && strstr((const char *)m[2].payload, "\"dev_cla\":\"atmospheric_pressure\"") != NULL);
    CHECK("D1 Empfangspegel", strcmp(m[3].topic, "homeassistant/sensor/" TEST_NODE "/wlan_rssi/config") == 0 && strstr((const char *)m[3].payload, "value_json.rssi}}") != NULL &&
          strstr((const char *)m[3].payload, "\"unit_of_meas\":\"dBm\"") != NULL && strstr((const char *)m[3].payload, "\"dev_cla\":\"signal_strength\"") != NULL);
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
    CHECK("D3 nichts gesendet ohne WLAN", g_n == 1u + DISCOVERY_BASE);
    g_up = 1;
    g_join = WIFI_JOIN_OK;
    run(&n, &seen, &t, 100u);
    check_series("D3 Serie erneut", 1u + DISCOVERY_BASE);
}

/* D4: publish-Fehler mitten in der Serie (Option a): FIFO geleert, nach Neuaufbau vollstaendig */
static void d4_publish_fail(void)
{
    net_t n; uint32_t seen = 0u; uint32_t t = 0u;
    setup(&n);
    g_fail_at = 1;                  /* "online" geht, die erste Config scheitert */
    run(&n, &seen, &t, 100u);
    CHECK("D4 Verlust gezaehlt", mqtt_lost(&n.mqtt) == DISCOVERY_BASE);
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
        CHECK("D5 ohne Wirkung", net_announce_pending(&n, &seen, discovery_messages(&g_d), DISCOVERY_BASE) == 0);
    }
    CHECK("D5 FIFO leer", mqtt_outbox_count(&n.mqtt) == 0u && seen == 0u);
}

/* D6: Knotenkennung pruefen, laengste Kennung passt in alle Grenzen, nichts bleibt nach einem Fehler stehen */
static void d6_node(void)
{
    static const char *const bad[] = { "", "Edge", "a b", "a/b", "a+b", "a#b", "ae\xC3\xA4", "abcdefghijklmnopq", "a\"b", "a\\b", "." };
    static const char *const good[] = { "a", "edge1", "edge-test1", "a_b-9", "0123456789abcdef", "----------------" };
    discovery_t d;
    uint32_t    i, k;

    for (i = 0u; i < sizeof bad / sizeof bad[0]; i++) {
        memset(&d, 0x55, sizeof d);
        CHECK("D6 abgelehnt", discovery_build(&d, bad[i]) == -1);
        CHECK("D6 genullt", d.node[0] == '\0' && d.state_topic[0] == '\0' && d.avail_topic[0] == '\0' && d.msgs[0].topic == NULL);
    }
    CHECK("D6 NULL", discovery_build(&d, NULL) == -1);
    for (i = 0u; i < sizeof good / sizeof good[0]; i++) {
        CHECK("D6 angenommen", discovery_build(&d, good[i]) == 0 && strcmp(d.node, good[i]) == 0);
        CHECK("D6 Topics", strlen(d.state_topic) <= MQTT_TOPIC_MAX && strlen(d.avail_topic) <= MQTT_TOPIC_MAX);
        CHECK("D6 Schema", strncmp(d.state_topic, "homesphere/edge/", 16u) == 0 && strstr(d.state_topic, good[i]) != NULL);
        for (k = 0u; k < DISCOVERY_BASE; k++) {
            const net_msg_t *m = &discovery_messages(&d)[k];
            CHECK("D6 Config", m->len > 0u && m->len <= MQTT_PAYLOAD_MAX && strlen(m->topic) <= MQTT_TOPIC_MAX && m->retain == 1);
            CHECK("D6 Ende", m->payload[m->len - 1u] == '}' && m->payload[m->len] == 0u);
            CHECK("D6 Kennung", strstr((const char *)m->payload, good[i]) != NULL && strstr(m->topic, good[i]) != NULL);
            if (i == 4u) printf("discovery: laengste Kennung, %s = %u Byte\n", m->topic, (unsigned)m->len);
        }
    }
    CHECK("D6 andere Kennung, andere Topics", discovery_build(&d, "zweiter") == 0 && strstr(d.state_topic, "zweiter") != NULL &&
          strstr(d.state_topic, TEST_NODE) == NULL);
}

/* D7: Gassensoren stehen zwischen den Basis-Entitaeten und den LEDs, laengste Kennung passt, FIFO fasst online plus alle Eintraege */
static void d7_gas(void)
{
    discovery_t d;
    net_t       n;
    uint32_t    seen = 0u, k;
    const net_msg_t *m;

    CHECK("D7 ohne Gas acht", discovery_build_ex(&d, TEST_NODE, 0u) == 0 && d.count == DISCOVERY_BASE + DISCOVERY_LED + DISCOVERY_KEYS);
    CHECK("D7 ohne Gas gleich discovery_build", discovery_build(&g_d, TEST_NODE) == 0 && g_d.count == DISCOVERY_BASE + DISCOVERY_LED + DISCOVERY_KEYS);
    CHECK("D7 mit Gas zehn", discovery_build_ex(&d, TEST_NODE, DISC_OPT_SGP30) == 0 && d.count == DISCOVERY_BASE + DISCOVERY_SGP30 + DISCOVERY_LED + DISCOVERY_KEYS);
    m = discovery_messages(&d);
    CHECK("D7 Topic eCO2", strcmp(m[4].topic, "homeassistant/sensor/" TEST_NODE "/sgp30_eco2/config") == 0);
    CHECK("D7 Topic TVOC", strcmp(m[5].topic, "homeassistant/sensor/" TEST_NODE "/sgp30_tvoc/config") == 0);
    CHECK("D7 eCO2 Schluessel und Einheit", strstr((const char *)m[4].payload, "value_json.c}}") != NULL &&
          strstr((const char *)m[4].payload, "\"unit_of_meas\":\"ppm\"") != NULL && strstr((const char *)m[4].payload, "carbon_dioxide") != NULL);
    CHECK("D7 TVOC Schluessel und Einheit", strstr((const char *)m[5].payload, "value_json.o}}") != NULL &&
          strstr((const char *)m[5].payload, "\"unit_of_meas\":\"ppb\"") != NULL);
    for (k = 0u; k < d.count; k++) {
        const char *s = (const char *)m[k].payload;
        CHECK("D7 Ende", m[k].len == strlen(s) && s[m[k].len - 1u] == '}' && m[k].len <= MQTT_PAYLOAD_MAX && m[k].retain == 1);
    }
    CHECK("D7 laengste Kennung", discovery_build_ex(&d, "0123456789abcdef", DISC_OPT_SGP30 | DISC_OPT_MGAS) == 0 && d.count == DISCOVERY_COUNT);
    m = discovery_messages(&d);
    for (k = 0u; k < d.count; k++) {
        printf("discovery: laengste Kennung mit Gas, %s = %u Byte (Grenze %u)\n", m[k].topic, (unsigned)m[k].len, (unsigned)MQTT_PAYLOAD_MAX);
        CHECK("D7 Grenze", m[k].len <= MQTT_PAYLOAD_MAX && strlen(m[k].topic) <= MQTT_TOPIC_MAX);
    }
    /* Multichannel allein: Basis plus vier Rohwerte, ohne Geraeteklasse */
    CHECK("D7 nur Multigas zwoelf", discovery_build_ex(&d, TEST_NODE, DISC_OPT_MGAS) == 0 && d.count == DISCOVERY_BASE + DISCOVERY_MGAS + DISCOVERY_LED + DISCOVERY_KEYS);
    m = discovery_messages(&d);
    CHECK("D7 Multigas Topics", strstr(m[4].topic, "/mgas_no2/") != NULL && strstr(m[5].topic, "/mgas_eth/") != NULL &&
          strstr(m[6].topic, "/mgas_voc/") != NULL && strstr(m[7].topic, "/mgas_co/") != NULL);
    CHECK("D7 Multigas Schluessel", strstr((const char *)m[4].payload, "value_json.no2}}") != NULL && strstr((const char *)m[7].payload, "value_json.co}}") != NULL);
    CHECK("D7 Multigas ohne Geraeteklasse", strstr((const char *)m[4].payload, "dev_cla") == NULL && strstr((const char *)m[4].payload, "\"unit_of_meas\":\"ADC\"") != NULL);
    CHECK("D7 beide: vierzehn", discovery_build_ex(&d, TEST_NODE, DISC_OPT_SGP30 | DISC_OPT_MGAS) == 0 && d.count == 14u && DISCOVERY_COUNT == 14u);
    /* FIFO: online (vom Verbindungsaufbau) plus alle Configs muessen zusammen hineinpassen */
    net_init(&n);
    CHECK("D7 FIFO gross genug", MQTT_OUTBOX_N >= 1u + DISCOVERY_COUNT);
    (void)seen;
}

/* D8: zwei Lichter vor den Tasten, Schema basic, genau diese Schluessel; am Ende die Tasten als Geraeteausloeser */
static void d8_leds(void)
{
    static const char *const user =
        "{\"~\":\"homesphere/edge/" TEST_NODE "\",\"name\":\"LED gelb\",\"uniq_id\":\"" TEST_NODE "_led_user\",\"cmd_t\":\"~/led/user/set\","
        "\"stat_t\":\"~/led/user\",\"avty_t\":\"~/availability\",\"dev\":{\"ids\":\"" TEST_NODE "\",\"name\":\"EdgeNode " TEST_NODE "\"}}";
    static const char *const rgb =
        "{\"~\":\"homesphere/edge/" TEST_NODE "\",\"name\":\"LED RGB\",\"uniq_id\":\"" TEST_NODE "_led_rgb\",\"cmd_t\":\"~/led/rgb/set\","
        "\"stat_t\":\"~/led/rgb\",\"rgb_cmd_t\":\"~/led/farbe/set\",\"rgb_stat_t\":\"~/led/farbe\",\"avty_t\":\"~/availability\","
        "\"dev\":{\"ids\":\"" TEST_NODE "\",\"name\":\"EdgeNode " TEST_NODE "\"}}";
    static const char *const taste =
        "{\"atype\":\"trigger\",\"type\":\"button_short_press\",\"stype\":\"button_a\",\"t\":\"homesphere/edge/" TEST_NODE "/button/a\",\"pl\":\"press\","
        "\"dev\":{\"ids\":\"" TEST_NODE "\",\"name\":\"EdgeNode " TEST_NODE "\"}}";
    discovery_t      d;
    const net_msg_t *m;
    unsigned         o;

    for (o = 0u; o < 4u; o++) {
        CHECK("D8 Aufbau", discovery_build_ex(&d, TEST_NODE, o) == 0);
        m = discovery_messages(&d);
        CHECK("D8 Topics", strcmp(m[d.count - 4u].topic, "homeassistant/light/" TEST_NODE "/led_user/config") == 0 &&
              strcmp(m[d.count - 3u].topic, "homeassistant/light/" TEST_NODE "/led_rgb/config") == 0);
        CHECK("D8 gelb", m[d.count - 4u].len == strlen(user) && memcmp(m[d.count - 4u].payload, user, strlen(user)) == 0);
        CHECK("D8 RGB", m[d.count - 3u].len == strlen(rgb) && memcmp(m[d.count - 3u].payload, rgb, strlen(rgb)) == 0);
        CHECK("D8 retained", m[d.count - 3u].retain == 1 && m[d.count - 4u].retain == 1);
        CHECK("D8 Tasten", strcmp(m[d.count - 2u].topic, "homeassistant/device_automation/" TEST_NODE "/button_a/config") == 0 &&
              strcmp(m[d.count - 1u].topic, "homeassistant/device_automation/" TEST_NODE "/button_b/config") == 0);
        CHECK("D8 Taste A", m[d.count - 2u].len == strlen(taste) && memcmp(m[d.count - 2u].payload, taste, strlen(taste)) == 0 && m[d.count - 2u].retain == 1);
        CHECK("D8 Taste B", m[d.count - 1u].len == strlen(taste) && strstr((const char *)m[d.count - 1u].payload, "/button/b\"") != NULL &&
              strstr((const char *)m[d.count - 1u].payload, "\"stype\":\"button_b\"") != NULL && m[d.count - 1u].retain == 1);
    }
    CHECK("D8 Stamm", strcmp(d.led_base, "homesphere/edge/" TEST_NODE "/led/") == 0);
}

int main(void)
{
    CHECK("Aufbau", discovery_build(&g_d, TEST_NODE) == 0);
    d1_content();
    d2_once();
    d3_reconnect();
    d4_publish_fail();
    d5_no_port();
    d6_node();
    d7_gas();
    d8_leds();
    printf("discovery: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
