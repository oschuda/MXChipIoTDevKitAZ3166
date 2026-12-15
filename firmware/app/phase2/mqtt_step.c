/*
 * mqtt_step.c - Nicht blockierender MQTT-Zustandsautomat (C99).
 * Siehe mqtt_step.h. Keine Hardwarezeiger, kein Logging, keine Geheimnisse im Code.
 */
#include <stddef.h>
#include <string.h>
#include "mqtt_step.h"

static const uint8_t kOnline[] = "online";    /* 6 Byte, ohne Nullbyte */

/* Laenge bis zum Nullbyte, hoechstens max+1 gezaehlt. Ergebnis > max bedeutet zu lang. */
static size_t bounded_len(const char *s, size_t max)
{
    size_t n = 0u;
    while (n <= max && s[n] != '\0') {
        n++;
    }
    return n;
}

static int topic_ok(const char *t)
{
    size_t lt = bounded_len(t, MQTT_TOPIC_MAX);
    return lt >= 1u && lt <= MQTT_TOPIC_MAX;
}

static int port_complete(const mqtt_port_t *p)
{
    return p != NULL && p->connect_start != NULL && p->connect_poll != NULL &&
           p->is_connected != NULL && p->publish != NULL && p->close != NULL;
}

/* Leert die FIFO. Geleerte Eintraege werden gezaehlt. */
static void clear_outbox(mqtt_t *m)
{
    m->lost += m->ob_count;
    m->ob_count = 0u;
    m->ob_head = 0u;
}

/* Wartezeit: 1 s, dann verdoppelt, gedeckelt bei 60 s (wie der WLAN-Automat).
 * Der Eintritt in BACKOFF merkt sich, dass close() noch aufgerufen werden muss.
 * Die FIFO wird geleert; die Anwendung reiht Discovery nach dem naechsten Verbinden neu ein. */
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
    clear_outbox(m);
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

int mqtt_set_broker(mqtt_t *m, const char *host, uint16_t port, const char *avail_topic)
{
    size_t lh;

    if (m == NULL || host == NULL || avail_topic == NULL) {
        return -1;
    }
    if (m->state != MQTT_ST_OFF || port == 0u) {
        return -1;
    }
    lh = bounded_len(host, MQTT_HOST_MAX);
    if (lh < 1u || lh > MQTT_HOST_MAX || !topic_ok(avail_topic)) {
        return -1;
    }
    memcpy(m->broker.host, host, lh);
    m->broker.host[lh] = '\0';
    memcpy(m->broker.avail, avail_topic, bounded_len(avail_topic, MQTT_TOPIC_MAX));
    m->broker.avail[bounded_len(avail_topic, MQTT_TOPIC_MAX)] = '\0';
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
    clear_outbox(m);
    m->state = MQTT_ST_OFF;
    m->need_close = 0u;
    m->pending = 0u;
    m->errors = 0u;
    m->backoff_ms = 0u;
}

int mqtt_enqueue(mqtt_t *m, const char *topic, const uint8_t *payload, uint32_t len, int retain)
{
    mqtt_msg_t *e;
    uint8_t idx;
    size_t lt;

    if (m == NULL || topic == NULL || payload == NULL || len == 0u || len > MQTT_PAYLOAD_MAX) {
        return -1;
    }
    if (!topic_ok(topic) || m->ob_count >= MQTT_OUTBOX_N) {
        return -1;
    }
    idx = (uint8_t)((m->ob_head + m->ob_count) % MQTT_OUTBOX_N);
    e = &m->outbox[idx];
    lt = bounded_len(topic, MQTT_TOPIC_MAX);
    memcpy(e->topic, topic, lt);
    e->topic[lt] = '\0';
    memcpy(e->payload, payload, len);
    e->len = len;
    e->retain = (retain != 0) ? 1u : 0u;
    m->ob_count++;
    return 0;
}

int mqtt_queue(mqtt_t *m, const char *topic, const uint8_t *payload, uint32_t len)
{
    size_t lt;

    if (m == NULL || topic == NULL || payload == NULL || len == 0u || len > MQTT_PAYLOAD_MAX) {
        return -1;
    }
    if (!topic_ok(topic)) {
        return -1;
    }
    if (m->pending) {
        m->dropped++;
    }
    lt = bounded_len(topic, MQTT_TOPIC_MAX);
    memcpy(m->state_topic, topic, lt);
    m->state_topic[lt] = '\0';
    memcpy(m->payload, payload, len);
    m->payload_len = len;
    m->pending = 1u;
    return 0;
}

mqtt_state_t mqtt_step(mqtt_t *m, uint32_t now_ms, int net_up, const mqtt_port_t *p)
{
    mqtt_msg_t *head;
    int rc;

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
        clear_outbox(m);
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
            rc = p->connect_poll(p->ctx);
            if (rc == MQTT_CONN_OK) {
                m->state = MQTT_ST_CONNECTED;
                m->backoff_ms = 0u;
                m->errors = 0u;
                m->t_check = now_ms;
                m->connects++;
                /* Frische FIFO: "online" (retained) als erste Nachricht. */
                clear_outbox(m);
                (void)mqtt_enqueue(m, m->broker.avail, kOnline, (uint32_t)sizeof kOnline - 1u, 1);
            } else if (rc == MQTT_CONN_FAIL) {
                enter_backoff(m, now_ms);
            }
            /* MQTT_CONN_PENDING: nichts tun, der naechste Schritt fragt wieder ab. */
        }
        break;

    case MQTT_ST_CONNECTED:
        if (!net_up) {
            enter_backoff(m, now_ms);
        } else if (m->ob_count > 0u) {
            /* FIFO zuerst: Konfigurations- und Availability-Nachrichten. */
            head = &m->outbox[m->ob_head];
            if (p->publish(p->ctx, head->topic, head->payload, head->len, head->retain) == 0) {
                m->ob_head = (uint8_t)((m->ob_head + 1u) % MQTT_OUTBOX_N);
                m->ob_count--;
                m->published++;
            } else {
                enter_backoff(m, now_ms);
            }
        } else if (m->pending) {
            if (p->publish(p->ctx, m->state_topic, m->payload, m->payload_len, 0) == 0) {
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

uint32_t mqtt_lost(const mqtt_t *m)
{
    return (m == NULL) ? 0u : m->lost;
}

uint32_t mqtt_connects(const mqtt_t *m)
{
    return (m == NULL) ? 0u : m->connects;
}

uint32_t mqtt_outbox_count(const mqtt_t *m)
{
    return (m == NULL) ? 0u : m->ob_count;
}
