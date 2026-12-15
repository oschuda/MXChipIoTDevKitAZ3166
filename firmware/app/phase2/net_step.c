/*
 * net_step.c - Verbindungsschicht fuer die Hauptschleife (C99). Siehe net_step.h.
 */
#include <stddef.h>
#include <string.h>
#include "net_step.h"

void net_init(net_t *n)
{
    if (n == NULL) {
        return;
    }
    wifi_init(&n->wifi);
    mqtt_init(&n->mqtt);
    n->t_last = 0u;
    n->tick = 0u;
    n->has_t = 0u;
}

int net_set_wifi_credentials(net_t *n, const char *ssid, const char *psk)
{
    if (n == NULL) {
        return -1;
    }
    return wifi_set_credentials(&n->wifi, ssid, psk);
}

int net_set_mqtt_broker(net_t *n, const char *host, uint16_t port, const char *avail_topic)
{
    if (n == NULL) {
        return -1;
    }
    return mqtt_set_broker(&n->mqtt, host, port, avail_topic);
}

void net_enable(net_t *n)
{
    if (n == NULL) {
        return;
    }
    wifi_enable(&n->wifi);
    (void)mqtt_enable(&n->mqtt);   /* -1 ohne Broker: MQTT bleibt aus */
}

void net_disable(net_t *n, const wifi_port_t *wp, const mqtt_port_t *mp)
{
    if (n == NULL) {
        return;
    }
    mqtt_disable(&n->mqtt, mp);
    wifi_disable(&n->wifi, wp);
}

int net_queue(net_t *n, const char *topic, const uint8_t *payload, uint32_t len)
{
    if (n == NULL) {
        return -1;
    }
    return mqtt_queue(&n->mqtt, topic, payload, len);
}

void net_tick(net_t *n, uint32_t now_ms, const wifi_port_t *wp, const mqtt_port_t *mp)
{
    int net_up;

    if (n == NULL) {
        return;
    }
    if (n->has_t && (uint32_t)(now_ms - n->t_last) < NET_TICK_MS) {
        return;
    }
    n->has_t = 1u;
    n->t_last = now_ms;

    if ((n->tick & 1u) == 0u) {
        (void)wifi_step(&n->wifi, now_ms, wp);
    } else {
        net_up = (wifi_state(&n->wifi) == WIFI_ST_CONNECTED);
        (void)mqtt_step(&n->mqtt, now_ms, net_up, mp);
    }
    n->tick++;
}

wifi_state_t net_wifi_state(const net_t *n)
{
    return (n == NULL) ? WIFI_ST_DISABLED : wifi_state(&n->wifi);
}

mqtt_state_t net_mqtt_state(const net_t *n)
{
    return (n == NULL) ? MQTT_ST_OFF : mqtt_state(&n->mqtt);
}

char net_wifi_code(wifi_state_t s)
{
    switch (s) {
    case WIFI_ST_NO_CRED:  return 'K';
    case WIFI_ST_NO_PORT:  return 'P';
    case WIFI_ST_INIT:
    case WIFI_ST_START:
    case WIFI_ST_JOINING:  return 'S';
    case WIFI_ST_CONNECTED: return 'V';
    case WIFI_ST_BACKOFF:  return 'B';
    case WIFI_ST_DISABLED:
    default:               return 'A';
    }
}

char net_mqtt_code(mqtt_state_t s)
{
    switch (s) {
    case MQTT_ST_NO_PORT:   return 'P';
    case MQTT_ST_WAIT_NET:  return 'W';
    case MQTT_ST_CONNECTING: return 'S';
    case MQTT_ST_CONNECTED: return 'V';
    case MQTT_ST_BACKOFF:   return 'B';
    case MQTT_ST_OFF:
    default:                return 'A';
    }
}

int net_enqueue(net_t *n, const char *topic, const uint8_t *payload, uint32_t len, int retain)
{
    if (n == NULL) {
        return -1;
    }
    return mqtt_enqueue(&n->mqtt, topic, payload, len, retain);
}

uint32_t net_mqtt_connects(const net_t *n)
{
    return (n == NULL) ? 0u : mqtt_connects(&n->mqtt);
}
