/*
 * port_adapter.c - Adapter von wlan_shim_t auf wifi_port_t und mqtt_port_t (C99).
 * Siehe port_adapter.h.
 */
#include <stddef.h>
#include "port_adapter.h"

/* ---- WLAN ---- */

static int w_init(void *ctx)
{
    const wlan_shim_t *s = ((const wifi_adapter_t *)ctx)->shim;
    if (s->init == NULL) {
        return -1;
    }
    return s->init();
}

static int w_join_start(void *ctx, const wifi_cred_t *cred)
{
    wifi_adapter_t *a = ctx;
    const wlan_shim_t *s = a->shim;
    if (s->join_start == NULL || cred == NULL) {
        return -1;
    }
    /* Aufraeumen: Nach einem Linkabbruch ohne leave() des Automaten erst den Treiber
     * trennen, dann neu verbinden. Genau einmal je Abbruch. */
    if (a->link_lost) {
        a->link_lost = 0u;
        if (s->leave != NULL) {
            s->leave();
        }
    }
    return s->join_start(cred->ssid, cred->psk);
}

static int w_join_poll(void *ctx)
{
    const wlan_shim_t *s = ((const wifi_adapter_t *)ctx)->shim;
    int rc;
    if (s->join_poll == NULL) {
        return WIFI_JOIN_FAIL;
    }
    rc = s->join_poll();
    if (rc == 0) {
        return WIFI_JOIN_OK;
    }
    if (rc == 1) {
        return WIFI_JOIN_PENDING;
    }
    return WIFI_JOIN_FAIL;
}

static int w_is_up(void *ctx)
{
    wifi_adapter_t *a = ctx;
    int up = (a->shim->is_up != NULL) ? a->shim->is_up() : 0;
    if (up == 0) {
        a->link_lost = 1u;
    }
    return up;
}

static void w_leave(void *ctx)
{
    wifi_adapter_t *a = ctx;
    a->link_lost = 0u;
    if (a->shim->leave != NULL) {
        a->shim->leave();
    }
}

void adapter_wifi_port(wifi_port_t *out, wifi_adapter_t *a, const wlan_shim_t *shim)
{
    if (out == NULL || a == NULL) {
        return;
    }
    a->shim = shim;
    a->link_lost = 0u;
    out->ctx = a;
    out->init = w_init;
    out->join_start = w_join_start;
    out->join_poll = w_join_poll;
    out->is_up = w_is_up;
    out->leave = w_leave;
}

/* ---- MQTT ---- */

static int m_connect_start(void *ctx, const mqtt_broker_t *b)
{
    const wlan_shim_t *s = ctx;
    if (s->mq_connect_start == NULL || b == NULL) {
        return -1;
    }
    /* Last Will: Availability-Topic, Payload "offline", retained (siehe mqtt_step.h). */
    return s->mq_connect_start(b->host, b->port, b->avail, "offline");
}

static int m_connect_poll(void *ctx)
{
    const wlan_shim_t *s = ctx;
    int rc;
    if (s->mq_connect_poll == NULL) {
        return MQTT_CONN_FAIL;
    }
    rc = s->mq_connect_poll();
    if (rc == 0) {
        return MQTT_CONN_OK;
    }
    if (rc == 1) {
        return MQTT_CONN_PENDING;
    }
    return MQTT_CONN_FAIL;
}

static int m_is_connected(void *ctx)
{
    const wlan_shim_t *s = ctx;
    return (s->mq_is_connected != NULL) ? s->mq_is_connected() : 0;
}

static int m_publish(void *ctx, const char *topic, const uint8_t *payload, uint32_t len, int retain)
{
    const wlan_shim_t *s = ctx;
    if (s->mq_publish == NULL) {
        return -1;
    }
    return s->mq_publish(topic, payload, len, retain);
}

static void m_close(void *ctx)
{
    const wlan_shim_t *s = ctx;
    if (s->mq_close != NULL) {
        s->mq_close();
    }
}

void adapter_mqtt_port(mqtt_port_t *out, const wlan_shim_t *shim)
{
    if (out == NULL) {
        return;
    }
    out->ctx = (void *)shim;
    out->connect_start = m_connect_start;
    out->connect_poll = m_connect_poll;
    out->is_connected = m_is_connected;
    out->publish = m_publish;
    out->close = m_close;
}
