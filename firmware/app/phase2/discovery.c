/*
 * discovery.c - Home-Assistant-Discovery: feste, kompakte Configs (C99). Siehe discovery.h.
 */
#include "discovery.h"

#define CONFIG_TOPIC(entity) "homeassistant/sensor/" DISCOVERY_NODE "/" entity "/config"

#define CONFIG_JSON(name, entity, key, unit, dev_class)                 \
    "{\"name\":\"" name "\","                                           \
    "\"uniq_id\":\"" DISCOVERY_NODE "_" entity "\","                    \
    "\"stat_t\":\"" DISCOVERY_STATE_TOPIC "\","                         \
    "\"val_tpl\":\"{{value_json." key "}}\","                           \
    "\"unit_of_meas\":\"" unit "\","                                    \
    "\"dev_cla\":\"" dev_class "\","                                    \
    "\"stat_cla\":\"measurement\","                                     \
    "\"avty_t\":\"" DISCOVERY_AVAIL_TOPIC "\","                         \
    "\"dev\":{\"ids\":\"" DISCOVERY_NODE "\"}}"

/* Gradzeichen als UTF-8 (2 Byte). Home Assistant verlangt fuer "temperature" eine gueltige Einheit. */
static const char kTemp[] = CONFIG_JSON("Temperatur", "hts_temp", "t", "\xC2\xB0" "C", "temperature");
static const char kHum[]  = CONFIG_JSON("Luftfeuchte", "hts_hum", "h", "%", "humidity");

/* Zu lange Configs brechen den Bau ab (negative Feldgroesse). */
typedef char temp_fits[(sizeof kTemp - 1u <= MQTT_PAYLOAD_MAX) ? 1 : -1];
typedef char hum_fits[(sizeof kHum - 1u <= MQTT_PAYLOAD_MAX) ? 1 : -1];
typedef char fifo_fits[(DISCOVERY_COUNT + 1u <= MQTT_OUTBOX_N) ? 1 : -1];

static const net_msg_t kMsgs[DISCOVERY_COUNT] = {
    { CONFIG_TOPIC("hts_temp"), (const uint8_t *)kTemp, (uint32_t)(sizeof kTemp - 1u), 1 },
    { CONFIG_TOPIC("hts_hum"),  (const uint8_t *)kHum,  (uint32_t)(sizeof kHum - 1u),  1 }
};

const net_msg_t *discovery_messages(void)
{
    return kMsgs;
}
