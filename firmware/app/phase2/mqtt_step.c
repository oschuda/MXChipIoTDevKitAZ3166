/*
 * mqtt_step.c - Nicht blockierender MQTT-Zustandsautomat (C99).
 * Siehe mqtt_step.h. Keine Hardwarezeiger, kein Logging, keine Geheimnisse im Code.
 */
#include <stddef.h>
#include <string.h>
#include "mqtt_step.h"

/* Laenge bis zum Nullbyte, hoechstens max+1 gezaehlt. Ergebnis > max bedeutet zu lang. */
static size_t bounded_len(const char *s, size_t max)
{
    size_t n = 0u;
    while (n <= max && s[n] != '\0') {
        n++;
    }
    return n;
}

static int port_complete(const mqtt_port_t *p)
{
    return p != NULL && p->connect_start != NULL && p->connect_poll != NULL &&
           p->is_connected != NULL && p->publish != NULL && p->close != NULL;
}

/* Wartezeit: 1 s, dann verdoppelt, gedeckelt bei 60 s (wie der WLAN-Automat).
 * Der Eintritt in BACKOFF merkt sich, dass close() noch aufgerufen werden muss. */
static void enter_backoff(mqtt_t *m, uint32_t now_ms)
{
    if (m->backoff_ms == 0u) {
        m->backoff_ms = MQTT_BACKOFF_MIN_MS;
    } else if (m->backoff_ms < MQTT_BACKOFF_MAX_MS / 2u) {
        m->backoff_ms *= 2u;
    } else {
        m->backoff_ms = MQTT_BACKOFF_MAX_MS;
    }
    m->errors++;
    m->t_mark = now_ms;
    m->need_close = 1u;
    m->state = MQTT_ST_BACKOFF;
}

void mqtt_init(mqtt_t *m)
{
    if (m == NULL) {
        return;
    }
    memset(m, 0, sizeof *m);
    m->state = MQTT_ST_OFF;
}

int mqtt_set_broker(mqtt_t *m, const char *host, uint16_t port, const char *topic)
{
    size_t lh;
    size_t lt;

    if (m == NULL || host == NULL || topic == NULL) {
        return -1;
    }
    if (m->state != MQTT_ST_OFF || port == 0u) {
        return -1;
    }
    lh = bounded_len(host, MQTT_HOST_MAX);
    lt = bounded_len(topic, MQTT_TOPIC_MAX);
    if (lh < 1u || lh > MQTT_HOST_MAX || lt < 1u || lt > MQTT_TOPIC_MAX) {
        return -1;
    }
    memcpy(m->broker.host, host, lh);
    m->broker.host[lh] = '\0';
    memcpy(m->broker.topic, topic, lt);
    m->broker.topic[lt] = '\0';
    m->broker.port = port;
    m->has_broker = 1u;
    return 0;
}

int mqtt_enable(mqtt_t *m)
{
    if (m == NULL || m->state != MQTT_ST_OFF || !m->has_broker) {
        return -1;
    }
    m->state = MQTT_ST_WAIT_NET;
    m->errors = 0u;
    m->backoff_ms = 0u;
    m->need_close = 0u;
    return 0;
}

void mqtt_disable(mqtt_t *m, const mqtt_port_t *p)
{
    if (m == NULL) {
        return;
    }
    if ((m->need_close || m->state == MQTT_ST_CONNECTING || m->state == MQTT_ST_CONNECTED) &&
        p != NULL && p->close != NULL) {
        p->close(p->ctx);
    }
    m->state = MQTT_ST_OFF;
    m->need_close = 0u;
    m->pending = 0u;
    m->errors = 0u;
    m->backoff_ms = 0u;
}

int mqtt_queue(mqtt_t *m, const uint8_t *payload, uint32_t len)
{
    if (m == NULL || payload == NULL || len == 0u || len > MQTT_PAYLOAD_MAX) {
        return -1;
    }
    if (m->pending) {
        m->dropped++;
    }
    memcpy(m->payload, payload, len);
    m->payload_len = len;
    m->pending = 1u;
    return 0;
}

mqtt_state_t mqtt_step(mqtt_t *m, uint32_t now_ms, int net_up, const mqtt_port_t *p)
{
    if (m == NULL) {
        return MQTT_ST_OFF;
    }
    if (m->state == MQTT_ST_OFF) {
        return m->state;
    }
    if (!port_complete(p)) {
        m->state = MQTT_ST_NO_PORT;
        return m->state;
    }
    if (m->state == MQTT_ST_NO_PORT) {
        /* Port ist wieder vollstaendig. Offene Verbindung wurde nicht geschlossen,
         * daher wird hier kein close() nachgeholt; der Neuaufbau beginnt sauber. */
        m->need_close = 0u;
        m->state = MQTT_ST_WAIT_NET;
    }

    /* Hoechstens ein Port-Aufruf pro Schritt. */
    switch (m->state) {
    case MQTT_ST_WAIT_NET:
        if (net_up) {
            if (p->connect_start(p->ctx, &m->broker) == 0) {
                m->state = MQTT_ST_CONNECTING;
                m->t_mark = now_ms;
            } else {
                enter_backoff(m, now_ms);
            }
        }
        break;

    case MQTT_ST_CONNECTING:
        if (!net_up || (uint32_t)(now_ms - m->t_mark) >= MQTT_CONNECT_TIMEOUT_MS) {
            enter_backoff(m, now_ms);
        } else {
            int rc = p->connect_poll(p->ctx);
            if (rc == MQTT_CONN_OK) {
                m->state = MQTT_ST_CONNECTED;
                m->backoff_ms = 0u;
                m->errors = 0u;
                m->t_check = now_ms;
            } else if (rc == MQTT_CONN_FAIL) {
                enter_backoff(m, now_ms);
            }
            /* MQTT_CONN_PENDING: nichts tun, der naechste Schritt fragt wieder ab. */
        }
        break;

    case MQTT_ST_CONNECTED:
        if (!net_up) {
            enter_backoff(m, now_ms);
        } else if (m->pending) {
            if (p->publish(p->ctx, m->broker.topic, m->payload, m->payload_len) == 0) {
                m->pending = 0u;
                m->published++;
            } else {
                /* Nachricht bleibt gemerkt und wird nach dem Neuaufbau gesendet. */
                enter_backoff(m, now_ms);
            }
        } else if ((uint32_t)(now_ms - m->t_check) >= MQTT_LINK_CHECK_MS) {
            m->t_check = now_ms;
            if (p->is_connected(p->ctx) == 0) {
                enter_backoff(m, now_ms);
            }
        }
        break;

    case MQTT_ST_BACKOFF:
        if (m->need_close) {
            m->need_close = 0u;
            p->close(p->ctx);
        } else if ((uint32_t)(now_ms - m->t_mark) >= m->backoff_ms) {
            m->state = MQTT_ST_WAIT_NET;
        }
        break;

    default:
        m->state = MQTT_ST_OFF;
        break;
    }
    return m->state;
}

mqtt_state_t mqtt_state(const mqtt_t *m)
{
    return (m == NULL) ? MQTT_ST_OFF : m->state;
}

uint32_t mqtt_published(const mqtt_t *m)
{
    return (m == NULL) ? 0u : m->published;
}

uint32_t mqtt_dropped(const mqtt_t *m)
{
    return (m == NULL) ? 0u : m->dropped;
}
