/*
 * discovery.c - Home-Assistant-Discovery zur Laufzeit bauen (C99). Siehe discovery.h.
 */
#include <string.h>
#include "discovery.h"

typedef struct {
    char    *p;
    uint32_t n, cap;
    int      bad;
} sb_t;

static void put(sb_t *b, const char *s)
{
    uint32_t l = (uint32_t)strlen(s);

    if (b->bad || l > b->cap - b->n) {
        b->bad = 1;
        return;
    }
    memcpy(b->p + b->n, s, l);
    b->n += l;
}

typedef struct {
    const char *name, *entity, *key, *unit, *dev_class;   /* dev_class leer: keine Geraeteklasse */
    unsigned    option;                                   /* 0 = immer, sonst DISC_OPT_* */
} entity_t;

/* Gradzeichen als UTF-8 (2 Byte). Home Assistant verlangt fuer "temperature" eine gueltige Einheit. */
static const entity_t kEnt[DISCOVERY_COUNT - DISCOVERY_LED - DISCOVERY_KEYS] = {
    { "Temperatur", "hts_temp", "t", "\xC2\xB0" "C", "temperature", 0u },
    { "Luftfeuchte", "hts_hum", "h", "%", "humidity", 0u },
    { "Luftdruck", "lps_press", "p", "hPa", "atmospheric_pressure", 0u },
    { "Empfangspegel", "wlan_rssi", "rssi", "dBm", "signal_strength", 0u },
    { "eCO2", "sgp30_eco2", "c", "ppm", "carbon_dioxide", DISC_OPT_SGP30 },
    { "TVOC", "sgp30_tvoc", "o", "ppb", "volatile_organic_compounds_parts", DISC_OPT_SGP30 },
    /* Multichannel: nur Rohwerte des Wandlers (die Bibliothek des Herstellers rechnet nicht in ppm um), daher "ADC" ohne Geraeteklasse */
    { "Gas NO2 (Rohwert)", "mgas_no2", "no2", "ADC", "", DISC_OPT_MGAS },
    { "Gas Ethanol (Rohwert)", "mgas_eth", "eth", "ADC", "", DISC_OPT_MGAS },
    { "Gas VOC (Rohwert)", "mgas_voc", "voc", "ADC", "", DISC_OPT_MGAS },
    { "Gas CO (Rohwert)", "mgas_co", "co", "ADC", "", DISC_OPT_MGAS }
};

static int node_ok(const char *s)
{
    uint32_t n = 0u;

    for (; s[n] != '\0'; n++) {
        char c = s[n];

        if (n >= DISCOVERY_NODE_MAX || (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '-' && c != '_')) {
            return 0;
        }
    }
    return n != 0u;
}

static int topic(char *dst, const char *a, const char *node, const char *b, const char *c)
{
    sb_t s = { dst, 0u, MQTT_TOPIC_MAX, 0 };

    put(&s, a); put(&s, node); put(&s, b); put(&s, c);
    dst[s.bad ? 0 : s.n] = '\0';
    return s.bad ? -1 : 0;
}

/* Topic und Eintrag zur fertigen Config i mit n Byte */
static int entry(discovery_t *d, uint32_t i, uint32_t n, const char *kind, const char *entity)
{
    if (topic(d->cfg_topic[i], kind, d->node, "/", entity) != 0 || strlen(d->cfg_topic[i]) + 7u > MQTT_TOPIC_MAX) {
        return -1;
    }
    strcat(d->cfg_topic[i], "/config");
    d->msgs[i].topic = d->cfg_topic[i];
    d->msgs[i].payload = d->cfg_json[i];
    d->msgs[i].len = n;
    d->msgs[i].retain = 1;
    return 0;
}

static int config(discovery_t *d, uint32_t i, const entity_t *e)
{
    char           *p = (char *)d->cfg_json[i];
    sb_t            s = { p, 0u, MQTT_PAYLOAD_MAX, 0 };

    put(&s, "{\"name\":\""); put(&s, e->name);
    put(&s, "\",\"uniq_id\":\""); put(&s, d->node); put(&s, "_"); put(&s, e->entity);
    put(&s, "\",\"stat_t\":\""); put(&s, d->state_topic);
    put(&s, "\",\"val_tpl\":\"{{value_json."); put(&s, e->key);
    put(&s, "}}\",\"unit_of_meas\":\""); put(&s, e->unit);
    if (e->dev_class[0] != '\0') {
        put(&s, "\",\"dev_cla\":\""); put(&s, e->dev_class);
    }
    put(&s, "\",\"stat_cla\":\"measurement\",\"avty_t\":\""); put(&s, d->avail_topic);
    put(&s, "\",\"dev\":{\"ids\":\""); put(&s, d->node);
    put(&s, "\",\"name\":\"EdgeNode "); put(&s, d->node);
    put(&s, "\"}}");
    return s.bad ? -1 : entry(d, i, s.n, "homeassistant/sensor/", e->entity);
}

/* Licht im Schema "basic". Ohne Helligkeits-Topic: Home Assistant rechnet die Helligkeit dann in die Farbe ein. */
static int light(discovery_t *d, uint32_t i, const char *name, const char *led, int color)
{
    char entity[9] = "led_";
    sb_t s = { (char *)d->cfg_json[i], 0u, MQTT_PAYLOAD_MAX, 0 };

    strcat(entity, led);
    put(&s, "{\"~\":\"homesphere/edge/"); put(&s, d->node);
    put(&s, "\",\"name\":\""); put(&s, name);
    put(&s, "\",\"uniq_id\":\""); put(&s, d->node); put(&s, "_"); put(&s, entity);
    put(&s, "\",\"cmd_t\":\"~/led/"); put(&s, led);
    put(&s, "/set\",\"stat_t\":\"~/led/"); put(&s, led);
    if (color) {
        put(&s, "\",\"rgb_cmd_t\":\"~/led/farbe/set\",\"rgb_stat_t\":\"~/led/farbe");
    }
    put(&s, "\",\"avty_t\":\"~/availability\",\"dev\":{\"ids\":\""); put(&s, d->node);
    put(&s, "\",\"name\":\"EdgeNode "); put(&s, d->node);
    put(&s, "\"}}");
    return s.bad ? -1 : entry(d, i, s.n, "homeassistant/light/", entity);
}

/* Taste als Geraeteausloeser: Ein Tastendruck ist ein Ereignis, kein Zustand */
static int key(discovery_t *d, uint32_t i, const char *k)
{
    char entity[9] = "button_";
    sb_t s = { (char *)d->cfg_json[i], 0u, MQTT_PAYLOAD_MAX, 0 };

    strcat(entity, k);
    put(&s, "{\"atype\":\"trigger\",\"type\":\"button_short_press\",\"stype\":\""); put(&s, entity);
    put(&s, "\",\"t\":\"homesphere/edge/"); put(&s, d->node); put(&s, "/button/"); put(&s, k);
    put(&s, "\",\"pl\":\"press\",\"dev\":{\"ids\":\""); put(&s, d->node);
    put(&s, "\",\"name\":\"EdgeNode "); put(&s, d->node);
    put(&s, "\"}}");
    return s.bad ? -1 : entry(d, i, s.n, "homeassistant/device_automation/", entity);
}

int discovery_build(discovery_t *d, const char *node)
{
    return discovery_build_ex(d, node, 0u);
}

int discovery_build_ex(discovery_t *d, const char *node, unsigned options)
{
    uint32_t i, n = 0u;

    memset(d, 0, sizeof *d);
    if (node == NULL || !node_ok(node)) {
        return -1;
    }
    strcpy(d->node, node);
    if (topic(d->state_topic, "homesphere/edge/", node, "/telemetry", "") != 0 ||
        topic(d->avail_topic, "homesphere/edge/", node, "/availability", "") != 0 ||
        topic(d->led_base, "homesphere/edge/", node, "/led/", "") != 0) {
        memset(d, 0, sizeof *d);
        return -1;
    }
    for (i = 0u; i < sizeof kEnt / sizeof kEnt[0]; i++) {
        if (kEnt[i].option != 0u && (options & kEnt[i].option) == 0u) {
            continue;
        }
        if (config(d, n, &kEnt[i]) != 0) {
            memset(d, 0, sizeof *d);
            return -1;
        }
        n++;
    }
    if (light(d, n, "LED gelb", "user", 0) != 0 || light(d, n + 1u, "LED RGB", "rgb", 1) != 0 ||
        key(d, n + 2u, "a") != 0 || key(d, n + 3u, "b") != 0) {
        memset(d, 0, sizeof *d);
        return -1;
    }
    d->count = n + DISCOVERY_LED + DISCOVERY_KEYS;
    return 0;
}

const net_msg_t *discovery_messages(const discovery_t *d)
{
    return d->msgs;
}
