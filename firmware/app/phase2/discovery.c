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
    const char *name, *entity, *key, *unit, *dev_class;
} entity_t;

/* Gradzeichen als UTF-8 (2 Byte). Home Assistant verlangt fuer "temperature" eine gueltige Einheit. */
static const entity_t kEnt[DISCOVERY_COUNT] = {
    { "Temperatur", "hts_temp", "t", "\xC2\xB0" "C", "temperature" },
    { "Luftfeuchte", "hts_hum", "h", "%", "humidity" },
    { "eCO2", "sgp30_eco2", "c", "ppm", "carbon_dioxide" },
    { "TVOC", "sgp30_tvoc", "o", "ppb", "volatile_organic_compounds_parts" }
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

static int config(discovery_t *d, uint32_t i)
{
    const entity_t *e = &kEnt[i];
    char           *p = (char *)d->cfg_json[i];
    sb_t            s = { p, 0u, MQTT_PAYLOAD_MAX, 0 };

    put(&s, "{\"name\":\""); put(&s, e->name);
    put(&s, "\",\"uniq_id\":\""); put(&s, d->node); put(&s, "_"); put(&s, e->entity);
    put(&s, "\",\"stat_t\":\""); put(&s, d->state_topic);
    put(&s, "\",\"val_tpl\":\"{{value_json."); put(&s, e->key);
    put(&s, "}}\",\"unit_of_meas\":\""); put(&s, e->unit);
    put(&s, "\",\"dev_cla\":\""); put(&s, e->dev_class);
    put(&s, "\",\"stat_cla\":\"measurement\",\"avty_t\":\""); put(&s, d->avail_topic);
    put(&s, "\",\"dev\":{\"ids\":\""); put(&s, d->node);
    put(&s, "\",\"name\":\"EdgeNode "); put(&s, d->node);
    put(&s, "\"}}");
    if (s.bad || topic(d->cfg_topic[i], "homeassistant/sensor/", d->node, "/", e->entity) != 0 ||
        strlen(d->cfg_topic[i]) + 7u > MQTT_TOPIC_MAX) {
        return -1;
    }
    strcat(d->cfg_topic[i], "/config");
    d->msgs[i].topic = d->cfg_topic[i];
    d->msgs[i].payload = d->cfg_json[i];
    d->msgs[i].len = s.n;
    d->msgs[i].retain = 1;
    return 0;
}

int discovery_build(discovery_t *d, const char *node)
{
    return discovery_build_ex(d, node, 0);
}

int discovery_build_ex(discovery_t *d, const char *node, int gas)
{
    uint32_t i;

    memset(d, 0, sizeof *d);
    if (node == NULL || !node_ok(node)) {
        return -1;
    }
    strcpy(d->node, node);
    if (topic(d->state_topic, "homesphere/edge/", node, "/telemetry", "") != 0 ||
        topic(d->avail_topic, "homesphere/edge/", node, "/availability", "") != 0) {
        memset(d, 0, sizeof *d);
        return -1;
    }
    d->count = gas != 0 ? DISCOVERY_COUNT : DISCOVERY_BASE;
    for (i = 0u; i < d->count; i++) {
        if (config(d, i) != 0) {
            memset(d, 0, sizeof *d);
            return -1;
        }
    }
    return 0;
}

const net_msg_t *discovery_messages(const discovery_t *d)
{
    return d->msgs;
}
