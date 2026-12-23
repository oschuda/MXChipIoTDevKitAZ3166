/*
 * test_mqtt_step.c - Host-Tests fuer firmware/app/phase2/mqtt_step.c.
 * Simulierte Zeit, Fake-Port mit Skript. Kein Board, kein Netz, kein MQTT-Broker.
 * Nachweis der Zustandslogik, kein Nachweis einer Verbindung.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "mqtt_step.h"

static int g_fail = 0;
static int g_pass = 0;
static uint32_t g_max_step = 0u;   /* groesste Zahl von Port-Aufrufen in einem Schritt */

#define CHECK(name, cond) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL %s: %s (Zeile %d)\n", name, #cond, __LINE__); } \
} while (0)

/* ---- Fake-Port: Ergebnisse werden per Skript gesetzt, Aufrufe gezaehlt ---- */
typedef struct {
    mqtt_port_t port;
    int start_rc;       /* Rueckgabe von connect_start */
    int poll_rc;        /* Rueckgabe von connect_poll (MQTT_CONN_*) */
    int connected;      /* Rueckgabe von is_connected */
    int publish_rc;     /* Rueckgabe von publish */
    int broker_ok;      /* connect_start hat gueltige Broker-Daten gesehen */
    uint32_t last_len;  /* Laenge der letzten Nachricht */
    uint8_t  last_first;/* erstes Byte der letzten Nachricht */
    /* Protokoll der angenommenen Publikationen (Reihenfolge, Topic, Retain, Laenge) */
    int      log_n;
    char     log_topic[12][MQTT_TOPIC_MAX + 1u];
    int      log_retain[12];
    uint32_t log_len[12];
    uint8_t  log_first[12];
    int      last_will_ok;   /* connect_start hat Will = Availability-Topic gesehen */
    uint32_t n_start;
    uint32_t n_poll;
    uint32_t n_isc;
    uint32_t n_pub;
    uint32_t n_close;
    uint32_t n_calls;   /* alle Port-Aufrufe zusammen */
} fake_t;

static int f_start(void *c, const mqtt_broker_t *b)
{
    fake_t *f = (fake_t *)c;
    f->n_start++; f->n_calls++;
    f->broker_ok = (b != NULL && b->host[0] != '\0' && b->avail[0] != '\0' && b->port != 0u);
    f->last_will_ok = (b != NULL && strcmp(b->avail, "devices/edge/avail") == 0);
    return f->start_rc;
}
static int f_poll(void *c)
{
    fake_t *f = (fake_t *)c;
    f->n_poll++; f->n_calls++;
    return f->poll_rc;
}
static int f_isc(void *c)
{
    fake_t *f = (fake_t *)c;
    f->n_isc++; f->n_calls++;
    return f->connected;
}
static int f_pub(void *c, const char *topic, const uint8_t *payload, uint32_t len, int retain)
{
    fake_t *f = (fake_t *)c;
    f->n_pub++; f->n_calls++;
    if (topic != NULL && payload != NULL && len > 0u) {
        f->last_len = len;
        f->last_first = payload[0];
    }
    if (f->publish_rc == 0 && topic != NULL && f->log_n < 12) {
        size_t lt = strlen(topic);
        if (lt > MQTT_TOPIC_MAX) {
            lt = MQTT_TOPIC_MAX;
        }
        memcpy(f->log_topic[f->log_n], topic, lt);
        f->log_topic[f->log_n][lt] = '\0';
        f->log_retain[f->log_n] = retain;
        f->log_len[f->log_n] = len;
        f->log_first[f->log_n] = (payload != NULL && len > 0u) ? payload[0] : 0u;
        f->log_n++;
    }
    return f->publish_rc;
}
static void f_close(void *c)
{
    fake_t *f = (fake_t *)c;
    f->n_close++; f->n_calls++;
}

static void fake_init(fake_t *f)
{
    memset(f, 0, sizeof *f);
    f->start_rc = 0;
    f->poll_rc = MQTT_CONN_OK;
    f->connected = 1;
    f->publish_rc = 0;
    f->port.ctx = f;
    f->port.connect_start = f_start;
    f->port.connect_poll = f_poll;
    f->port.is_connected = f_isc;
    f->port.publish = f_pub;
    f->port.close = f_close;
}

/* Ein Schritt mit Zaehlung der Port-Aufrufe. */
static mqtt_state_t step(mqtt_t *m, fake_t *f, uint32_t t, int net)
{
    uint32_t before = f->n_calls;
    mqtt_state_t s = mqtt_step(m, t, net, &f->port);
    if (f->n_calls - before > g_max_step) {
        g_max_step = f->n_calls - before;
    }
    return s;
}

/* Konfigurierter, eingeschalteter Automat. */
static void setup(mqtt_t *m)
{
    mqtt_init(m);
    (void)mqtt_set_broker(m, "broker.example", 1883u, "devices/edge/avail");
    (void)mqtt_enable(m);
}

/* Bringt den Automaten ab WAIT_NET in CONNECTED. Ergebnis: Zeit t ist der Zeitpunkt der Verbindung. */
static uint32_t connect_now(mqtt_t *m, fake_t *f, uint32_t t)
{
    (void)step(m, f, t, 1);            /* WAIT_NET -> CONNECTING */
    (void)step(m, f, t, 1);            /* connect_poll -> OK, FIFO: "online" */
    (void)step(m, f, t + 1u, 1);       /* "online" wird gesendet (FIFO vor State) */
    return t;
}

static void t01_initial_off(void)
{
    mqtt_t m;
    fake_t f;
    fake_init(&f);
    mqtt_init(&m);
    CHECK("T01 Start OFF", mqtt_state(&m) == MQTT_ST_OFF);
    CHECK("T01 OFF: Schritt tut nichts", step(&m, &f, 0u, 1) == MQTT_ST_OFF && f.n_calls == 0u);
    CHECK("T01 enable ohne Broker abgelehnt", mqtt_enable(&m) == -1);
    CHECK("T01 bleibt OFF ohne Broker", mqtt_state(&m) == MQTT_ST_OFF);
}

static void t02_broker_validation(void)
{
    mqtt_t m;
    char longhost[MQTT_HOST_MAX + 2u];
    char longtopic[MQTT_TOPIC_MAX + 2u];
    mqtt_init(&m);
    memset(longhost, 'h', sizeof longhost - 1u);
    longhost[sizeof longhost - 1u] = '\0';
    memset(longtopic, 't', sizeof longtopic - 1u);
    longtopic[sizeof longtopic - 1u] = '\0';

    CHECK("T02 Host NULL", mqtt_set_broker(&m, NULL, 1883u, "x") == -1);
    CHECK("T02 Topic NULL", mqtt_set_broker(&m, "h", 1883u, NULL) == -1);
    CHECK("T02 Host leer", mqtt_set_broker(&m, "", 1883u, "x") == -1);
    CHECK("T02 Host 64 Zeichen", mqtt_set_broker(&m, longhost, 1883u, "x") == -1);
    CHECK("T02 Port 0", mqtt_set_broker(&m, "h", 0u, "x") == -1);
    CHECK("T02 Topic leer", mqtt_set_broker(&m, "h", 1883u, "") == -1);
    CHECK("T02 Topic 65 Zeichen", mqtt_set_broker(&m, "h", 1883u, longtopic) == -1);
    CHECK("T02 gueltig", mqtt_set_broker(&m, "broker.example", 1883u, "devices/edge") == 0);
    CHECK("T02 enable mit Broker", mqtt_enable(&m) == 0);
    CHECK("T02 enable zweimal abgelehnt", mqtt_enable(&m) == -1);
    CHECK("T02 Broker nach enable gesperrt", mqtt_set_broker(&m, "h", 1883u, "x") == -1);
    CHECK("T02 Zustand WAIT_NET", mqtt_state(&m) == MQTT_ST_WAIT_NET);
}

static void t03_queue_latest_wins(void)
{
    mqtt_t m;
    uint8_t p1[4] = {1u, 2u, 3u, 4u};
    uint8_t p2[2] = {9u, 8u};
    uint8_t big[MQTT_PAYLOAD_MAX + 1u];
    memset(big, 0, sizeof big);
    mqtt_init(&m);
    CHECK("T03 NULL", mqtt_queue(&m, "t/s", NULL, 4u) == -1);
    CHECK("T03 Laenge 0", mqtt_queue(&m, "t/s", p1, 0u) == -1);
    CHECK("T03 zu lang", mqtt_queue(&m, "t/s", big, MQTT_PAYLOAD_MAX + 1u) == -1);
    CHECK("T03 gueltig", mqtt_queue(&m, "t/s", p1, 4u) == 0);
    CHECK("T03 noch nichts verworfen", mqtt_dropped(&m) == 0u);
    CHECK("T03 neue ersetzt alte", mqtt_queue(&m, "t/s", p2, 2u) == 0);
    CHECK("T03 eine verworfen", mqtt_dropped(&m) == 1u);
}

static void t04_wait_net_no_calls(void)
{
    mqtt_t m;
    fake_t f;
    uint32_t t;
    fake_init(&f);
    setup(&m);
    for (t = 0u; t < 50u; t++) {
        (void)step(&m, &f, t * 10u, 0);
    }
    CHECK("T04 ohne Netz: WAIT_NET", mqtt_state(&m) == MQTT_ST_WAIT_NET);
    CHECK("T04 ohne Netz: keine Port-Aufrufe", f.n_calls == 0u);
}

static void t05_happy_path(void)
{
    mqtt_t m;
    fake_t f;
    fake_init(&f);
    setup(&m);
    f.poll_rc = MQTT_CONN_PENDING;
    CHECK("T05 Netz da: CONNECTING", step(&m, &f, 0u, 1) == MQTT_ST_CONNECTING);
    CHECK("T05 connect_start genau einmal", f.n_start == 1u);
    CHECK("T05 Broker-Daten uebergeben", f.broker_ok == 1);
    CHECK("T05 pending: bleibt CONNECTING", step(&m, &f, 10u, 1) == MQTT_ST_CONNECTING);
    CHECK("T05 pending: bleibt CONNECTING 2", step(&m, &f, 20u, 1) == MQTT_ST_CONNECTING);
    f.poll_rc = MQTT_CONN_OK;
    CHECK("T05 OK: CONNECTED", step(&m, &f, 30u, 1) == MQTT_ST_CONNECTED);
    CHECK("T05 Abfragen gezaehlt", f.n_poll == 3u);
}

static void t06_publish_and_retry(void)
{
    mqtt_t m;
    fake_t f;
    uint8_t pl[3] = {0x5Au, 0x01u, 0x02u};
    fake_init(&f);
    setup(&m);
    (void)connect_now(&m, &f, 0u);
    (void)mqtt_queue(&m, "t/s", pl, 3u);
    CHECK("T06 Versand: CONNECTED bleibt", step(&m, &f, 100u, 1) == MQTT_ST_CONNECTED);
    CHECK("T06 online plus eine Nachricht", f.n_pub == 2u);
    CHECK("T06 Laenge uebergeben", f.last_len == 3u && f.last_first == 0x5Au);
    CHECK("T06 published gezaehlt (online + State)", mqtt_published(&m) == 2u);

    /* Fehlschlag: Nachricht bleibt gemerkt, Neuaufbau, danach erneut senden. */
    (void)mqtt_queue(&m, "t/s", pl, 3u);
    f.publish_rc = -1;
    CHECK("T06 Fehler: BACKOFF", step(&m, &f, 200u, 1) == MQTT_ST_BACKOFF);
    CHECK("T06 close steht aus, wird im naechsten Schritt gerufen", f.n_close == 0u);
    CHECK("T06 close im BACKOFF-Schritt", step(&m, &f, 201u, 1) == MQTT_ST_BACKOFF && f.n_close == 1u);
    CHECK("T06 vor Ablauf 1 s: BACKOFF", step(&m, &f, 1000u, 1) == MQTT_ST_BACKOFF);
    CHECK("T06 nach 1 s: WAIT_NET", step(&m, &f, 1200u, 1) == MQTT_ST_WAIT_NET);
    f.publish_rc = 0;
    (void)connect_now(&m, &f, 1300u);
    CHECK("T06 nach Neuaufbau erneut gesendet", step(&m, &f, 1400u, 1) == MQTT_ST_CONNECTED);
    CHECK("T06 published jetzt 4 (online x2, State x2)", mqtt_published(&m) == 4u);
    CHECK("T06 keine Nachricht verloren", mqtt_dropped(&m) == 0u);
}

static void t07_connect_timeout(void)
{
    mqtt_t m;
    fake_t f;
    fake_init(&f);
    setup(&m);
    f.poll_rc = MQTT_CONN_PENDING;
    (void)step(&m, &f, 0u, 1);                       /* CONNECTING, t_mark = 0 */
    CHECK("T07 knapp unter Timeout: CONNECTING", step(&m, &f, 9999u, 1) == MQTT_ST_CONNECTING);
    CHECK("T07 Timeout: BACKOFF", step(&m, &f, 10000u, 1) == MQTT_ST_BACKOFF);
    CHECK("T07 close nach Timeout", step(&m, &f, 10001u, 1) == MQTT_ST_BACKOFF && f.n_close == 1u);
    CHECK("T07 WAIT_NET nach 1 s", step(&m, &f, 11001u, 1) == MQTT_ST_WAIT_NET);
}

/* Erwartete Wartezeiten ueber mehrere Fehlschlaege: 1, 2, 4, 8, 16, 32, 60, 60 s. */
static void t08_backoff_doubling_and_cap(void)
{
    static const uint32_t expect[8] = {1000u, 2000u, 4000u, 8000u, 16000u, 32000u, 60000u, 60000u};
    mqtt_t m;
    fake_t f;
    uint32_t t = 0u;
    uint32_t c;
    fake_init(&f);
    f.start_rc = -1;
    setup(&m);
    for (c = 0u; c < 8u; c++) {
        uint32_t t_enter = t;
        uint32_t dur = 0u;
        (void)step(&m, &f, t, 1);                     /* WAIT_NET -> start schlaegt fehl -> BACKOFF */
        (void)step(&m, &f, t, 1);                     /* BACKOFF: close */
        while (mqtt_state(&m) != MQTT_ST_WAIT_NET && t - t_enter < 70000u) {
            t++;
            (void)step(&m, &f, t, 1);
        }
        dur = t - t_enter;
        CHECK("T08 Wartezeit wie erwartet", dur == expect[c]);
    }
    CHECK("T08 Fehlschlaege gezaehlt", m.errors == 8u);
    CHECK("T08 Deckel 60 s", m.backoff_ms == MQTT_BACKOFF_MAX_MS);
}

static void t09_link_check(void)
{
    mqtt_t m;
    fake_t f;
    fake_init(&f);
    setup(&m);
    (void)connect_now(&m, &f, 0u);                   /* t_check = 0 */
    f.connected = 0;
    CHECK("T09 vor Pruefabstand: keine Abfrage", step(&m, &f, 999u, 1) == MQTT_ST_CONNECTED && f.n_isc == 0u);
    CHECK("T09 nach 1 s: Abfrage, nicht verbunden", step(&m, &f, 1000u, 1) == MQTT_ST_BACKOFF);
    CHECK("T09 eine Abfrage", f.n_isc == 1u);
}

static void t10_net_loss(void)
{
    mqtt_t m;
    fake_t f;
    uint32_t t;
    fake_init(&f);
    setup(&m);
    (void)connect_now(&m, &f, 0u);
    CHECK("T10 Netzverlust: BACKOFF", step(&m, &f, 100u, 0) == MQTT_ST_BACKOFF);
    (void)step(&m, &f, 101u, 0);                     /* close */
    for (t = 200u; t < 1200u; t += 10u) {
        (void)step(&m, &f, t, 0);
    }
    CHECK("T10 Netz weg: WAIT_NET ohne Port-Aufruf", mqtt_state(&m) == MQTT_ST_WAIT_NET);
    CHECK("T10 keine connect_start-Aufrufe ohne Netz", f.n_start == 1u);
}

static void t11_disable(void)
{
    mqtt_t m;
    fake_t f;
    fake_init(&f);
    setup(&m);
    mqtt_disable(&m, &f.port);                       /* aus WAIT_NET: kein close */
    CHECK("T11 aus WAIT_NET: kein close", f.n_close == 0u);
    CHECK("T11 OFF", mqtt_state(&m) == MQTT_ST_OFF);
    CHECK("T11 OFF: keine Aufrufe", step(&m, &f, 5u, 1) == MQTT_ST_OFF && f.n_calls == 0u);

    setup(&m);
    (void)connect_now(&m, &f, 0u);
    mqtt_disable(&m, &f.port);                       /* aus CONNECTED: close */
    CHECK("T11 aus CONNECTED: close genau einmal", f.n_close == 1u);
    CHECK("T11 nach Disable OFF", mqtt_state(&m) == MQTT_ST_OFF);
}

static void t12_time_wrap(void)
{
    mqtt_t m;
    fake_t f;
    uint32_t t0 = 0xFFFFFF00u;
    fake_init(&f);
    setup(&m);
    f.poll_rc = MQTT_CONN_PENDING;
    CHECK("T12 CONNECTING vor Wrap", step(&m, &f, t0, 1) == MQTT_ST_CONNECTING);
    CHECK("T12 Timeout ueber Wrap erkannt", step(&m, &f, t0 + 10000u, 1) == MQTT_ST_BACKOFF);
}

static void t13_missing_port(void)
{
    mqtt_t m;
    fake_t f;
    mqtt_port_t bad;
    fake_init(&f);
    setup(&m);
    bad = f.port;
    bad.publish = NULL;
    CHECK("T13 Port unvollstaendig: NO_PORT", mqtt_step(&m, 0u, 1, &bad) == MQTT_ST_NO_PORT);
    CHECK("T13 NULL-Port: NO_PORT", mqtt_step(&m, 0u, 1, NULL) == MQTT_ST_NO_PORT);
    CHECK("T13 keine Aufrufe", f.n_calls == 0u);
    CHECK("T13 vollstaendig, Netz aus: WAIT_NET", mqtt_step(&m, 0u, 0, &f.port) == MQTT_ST_WAIT_NET);
}

/* Nachricht wird waehrend Backoff gehalten und nach Neuaufbau gesendet; Ersatz wird gezaehlt. */
static void t14_pending_survives_backoff(void)
{
    mqtt_t m;
    fake_t f;
    uint8_t a[1] = {0xAAu};
    uint8_t b[1] = {0xBBu};
    fake_init(&f);
    setup(&m);
    (void)connect_now(&m, &f, 0u);
    (void)mqtt_queue(&m, "t/s", a, 1u);
    f.publish_rc = -1;
    (void)step(&m, &f, 10u, 1);                      /* Fehlschlag, BACKOFF */
    (void)mqtt_queue(&m, "t/s", b, 1u);                     /* ersetzt A, zaehlt 1 */
    CHECK("T14 Ersatz gezaehlt", mqtt_dropped(&m) == 1u);
    f.publish_rc = 0;
    (void)step(&m, &f, 11u, 1);                      /* close */
    (void)step(&m, &f, 1011u, 1);                    /* WAIT_NET */
    (void)connect_now(&m, &f, 1100u);
    (void)step(&m, &f, 1200u, 1);
    CHECK("T14 neueste Nachricht gesendet", f.last_first == 0xBBu && f.last_len == 1u);
    CHECK("T14 online x2 plus State nach Ersatz", mqtt_published(&m) == 3u);
}

/* Pseudozufaellige Folge aus Netz, Ergebnissen und Nachrichten; prueft die Obergrenze je Schritt. */
static void t15_bounded_calls_random(void)
{
    mqtt_t m;
    fake_t f;
    uint32_t t = 0u;
    uint32_t i;
    uint32_t seed = 12345u;
    uint8_t pl[2] = {1u, 2u};
    int bad_state = 0;
    fake_init(&f);
    setup(&m);
    for (i = 0u; i < 20000u; i++) {
        seed = seed * 1103515245u + 12345u;
        t += 1u + ((seed >> 16) & 0x3Fu);
        switch ((seed >> 8) & 0x7u) {
        case 0: f.start_rc = (seed & 1u) ? 0 : -1; break;
        case 1: f.poll_rc = (int)((seed >> 4) % 3u) - 1; break;   /* -1, 0, 1 */
        case 2: f.connected = (int)((seed >> 4) & 1u); break;
        case 3: f.publish_rc = (seed & 3u) ? 0 : -1; break;
        case 4: (void)mqtt_queue(&m, "t/s", pl, 2u); break;
        default: break;
        }
        {
            int net = ((seed >> 20) % 10u) != 0u;   /* 90 % Netz da */
            mqtt_state_t s = step(&m, &f, t, net);
            if ((int)s < (int)MQTT_ST_OFF || (int)s > (int)MQTT_ST_BACKOFF) {
                bad_state = 1;
            }
        }
    }
    CHECK("T15 hoechstens ein Port-Aufruf je Schritt", g_max_step <= 1u);
    CHECK("T15 nur gueltige Zustaende", bad_state == 0);
    CHECK("T15 Verbindungen versucht", f.n_start > 0u);
    CHECK("T15 Nachrichten gesendet", mqtt_published(&m) > 0u);
}

static void t16_null_safety(void)
{
    mqtt_t m;
    mqtt_init(NULL);
    CHECK("T16 set_broker(NULL)", mqtt_set_broker(NULL, "h", 1u, "t") == -1);
    CHECK("T16 enable(NULL)", mqtt_enable(NULL) == -1);
    CHECK("T16 queue(NULL)", mqtt_queue(NULL, NULL, NULL, 1u) == -1);
    CHECK("T16 step(NULL)", mqtt_step(NULL, 0u, 1, NULL) == MQTT_ST_OFF);
    CHECK("T16 state(NULL)", mqtt_state(NULL) == MQTT_ST_OFF);
    CHECK("T16 published(NULL)", mqtt_published(NULL) == 0u);
    CHECK("T16 dropped(NULL)", mqtt_dropped(NULL) == 0u);
    mqtt_disable(NULL, NULL);
    mqtt_init(&m);
    mqtt_disable(&m, NULL);
    CHECK("T16 disable ohne Port sicher", mqtt_state(&m) == MQTT_ST_OFF);
}

/* FIFO: Kapazitaet und Argumentpruefung. */
static void t17_fifo_capacity(void)
{
    mqtt_t m;
    mqtt_t m2;
    fake_t f;
    uint8_t pl[4] = {1u, 2u, 3u, 4u};
    uint32_t i;
    uint32_t ok = 0u;
    fake_init(&f);
    setup(&m);
    for (i = 0u; i < MQTT_OUTBOX_N; i++) {
        if (mqtt_enqueue(&m, "homeassistant/sensor/edge1/x/config", pl, 4u, 1) == 0) {
            ok++;
        }
    }
    CHECK("T17 N Eintraege angenommen", ok == MQTT_OUTBOX_N);
    CHECK("T17 voll: abgelehnt", mqtt_enqueue(&m, "t/x", pl, 4u, 1) == -1);
    CHECK("T17 Zaehler gleich N", mqtt_outbox_count(&m) == MQTT_OUTBOX_N);

    mqtt_init(&m2);
    CHECK("T17 topic NULL", mqtt_enqueue(&m2, NULL, pl, 4u, 1) == -1);
    CHECK("T17 payload NULL", mqtt_enqueue(&m2, "t/x", NULL, 4u, 1) == -1);
    CHECK("T17 Laenge 0", mqtt_enqueue(&m2, "t/x", pl, 0u, 1) == -1);
    CHECK("T17 Laenge zu gross", mqtt_enqueue(&m2, "t/x", pl, MQTT_PAYLOAD_MAX + 1u, 1) == -1);
    CHECK("T17 Topic leer", mqtt_enqueue(&m2, "", pl, 4u, 1) == -1);
    CHECK("T17 Topic zu lang", mqtt_enqueue(&m2, "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopq", pl, 4u, 1) == -1);
    CHECK("T17 nach Fehlern leer", mqtt_outbox_count(&m2) == 0u);
}

/* Discovery: kompakt 232 Byte passt, Standardform 282 Byte passt nicht in 256. */
static void t18_discovery_sizes(void)
{
    mqtt_t m;
    uint8_t pl[500];
    memset(pl, 'x', sizeof pl);
    mqtt_init(&m);
    CHECK("T18 Grenze 384 Byte", MQTT_PAYLOAD_MAX == 384u);
    CHECK("T18 232 Byte angenommen", mqtt_enqueue(&m, "homeassistant/sensor/edge1/hts_temp/config", pl, 232u, 1) == 0);
    CHECK("T18 384 Byte angenommen", mqtt_enqueue(&m, "homeassistant/sensor/edge1/hts_hum/config", pl, 384u, 1) == 0);
    CHECK("T18 385 Byte abgelehnt", mqtt_enqueue(&m, "t/x", pl, 385u, 1) == -1);
    CHECK("T18 500 Byte abgelehnt", mqtt_enqueue(&m, "t/x", pl, 500u, 1) == -1);
    CHECK("T18 State 384 Byte angenommen", mqtt_queue(&m, "homesphere/edge/edge1/telemetry", pl, 384u) == 0);
    CHECK("T18 State 385 Byte abgelehnt", mqtt_queue(&m, "homesphere/edge/edge1/telemetry", pl, 385u) == -1);
}

/* Reihenfolge nach dem Verbinden: "online" (retained), dann FIFO, dann State (nicht retained). */
static void t19_order_online_fifo_state(void)
{
    mqtt_t m;
    fake_t f;
    uint8_t a[3] = {1u, 2u, 3u};
    uint8_t b[2] = {4u, 5u};
    uint8_t s[1] = {9u};
    fake_init(&f);
    setup(&m);
    connect_now(&m, &f, 0u);
    CHECK("T19 online gesendet", f.log_n == 1);
    (void)mqtt_enqueue(&m, "homeassistant/sensor/edge1/a/config", a, 3u, 1);
    (void)mqtt_enqueue(&m, "homeassistant/sensor/edge1/b/config", b, 2u, 1);
    (void)mqtt_queue(&m, "edge/edge1/state", s, 1u);
    (void)step(&m, &f, 100u, 1);
    (void)step(&m, &f, 300u, 1);
    (void)step(&m, &f, 500u, 1);
    CHECK("T19 Anzahl Publikationen", f.log_n == 4);
    CHECK("T19 online zuerst, retained", strcmp(f.log_topic[0], "devices/edge/avail") == 0 &&
          f.log_retain[0] == 1 && f.log_first[0] == 'o');
    CHECK("T19 Discovery A danach, retained", strcmp(f.log_topic[1], "homeassistant/sensor/edge1/a/config") == 0 &&
          f.log_retain[1] == 1);
    CHECK("T19 Discovery B danach, retained", strcmp(f.log_topic[2], "homeassistant/sensor/edge1/b/config") == 0 &&
          f.log_retain[2] == 1);
    CHECK("T19 State zuletzt, nicht retained", strcmp(f.log_topic[3], "edge/edge1/state") == 0 &&
          f.log_retain[3] == 0 && f.log_first[3] == 9u);
    CHECK("T19 FIFO leer", mqtt_outbox_count(&m) == 0u);
    CHECK("T19 keine Nachricht verloren", mqtt_lost(&m) == 0u && mqtt_dropped(&m) == 0u);
}

/* Discovery geht nicht verloren, wenn der State-Platz ersetzt wird. */
static void t20_state_replacement_keeps_fifo(void)
{
    mqtt_t m;
    fake_t f;
    uint8_t a[2] = {7u, 7u};
    uint8_t s1[1] = {1u};
    uint8_t s2[1] = {2u};
    fake_init(&f);
    setup(&m);
    connect_now(&m, &f, 0u);
    (void)mqtt_enqueue(&m, "homeassistant/sensor/edge1/a/config", a, 2u, 1);
    (void)mqtt_queue(&m, "edge/edge1/state", s1, 1u);
    (void)mqtt_queue(&m, "edge/edge1/state", s2, 1u);
    CHECK("T20 eine State-Nachricht ersetzt", mqtt_dropped(&m) == 1u);
    (void)step(&m, &f, 100u, 1);
    (void)step(&m, &f, 300u, 1);
    CHECK("T20 Discovery gesendet", strcmp(f.log_topic[f.log_n - 2], "homeassistant/sensor/edge1/a/config") == 0);
    CHECK("T20 neueste State-Nachricht gesendet", f.log_first[f.log_n - 1] == 2u);
    CHECK("T20 keine FIFO-Verluste", mqtt_lost(&m) == 0u);
}

/* Verbindungsabbruch leert die FIFO und zaehlt die Eintraege. */
static void t21_disconnect_clears_fifo(void)
{
    mqtt_t m;
    fake_t f;
    uint8_t a[2] = {1u, 2u};
    fake_init(&f);
    setup(&m);
    connect_now(&m, &f, 0u);
    (void)mqtt_enqueue(&m, "t/a", a, 2u, 1);
    (void)mqtt_enqueue(&m, "t/b", a, 2u, 1);
    CHECK("T21 zwei eingereiht", mqtt_outbox_count(&m) == 2u);
    CHECK("T21 Netz weg: BACKOFF", step(&m, &f, 100u, 0) == MQTT_ST_BACKOFF);
    CHECK("T21 FIFO geleert", mqtt_outbox_count(&m) == 0u);
    CHECK("T21 zwei gezaehlt als verloren", mqtt_lost(&m) == 2u);
}

/* Fehlschlag einer FIFO-Nachricht: Backoff, Eintrag bleibt nicht im Puffer. */
static void t22_fifo_publish_failure(void)
{
    mqtt_t m;
    fake_t f;
    uint8_t a[2] = {1u, 2u};
    fake_init(&f);
    setup(&m);
    connect_now(&m, &f, 0u);
    (void)mqtt_enqueue(&m, "t/a", a, 2u, 1);
    f.publish_rc = -1;
    CHECK("T22 Fehlschlag: BACKOFF", step(&m, &f, 100u, 1) == MQTT_ST_BACKOFF);
    CHECK("T22 Eintrag verworfen und gezaehlt", mqtt_lost(&m) == 1u && mqtt_outbox_count(&m) == 0u);
}

/* Last Will ist das Availability-Topic; Verbindungszaehler steigt je Aufbau. */
static void t23_last_will_and_connects(void)
{
    mqtt_t m;
    fake_t f;
    uint32_t t;
    fake_init(&f);
    setup(&m);
    CHECK("T23 Verbindungszaehler 0 vor Verbinden", mqtt_connects(&m) == 0u);
    connect_now(&m, &f, 0u);
    CHECK("T23 Last Will = Availability-Topic", f.last_will_ok == 1);
    CHECK("T23 Zaehler 1 nach erstem Verbinden", mqtt_connects(&m) == 1u);
    (void)step(&m, &f, 100u, 0);                     /* Netz weg: BACKOFF */
    (void)step(&m, &f, 101u, 0);                     /* close */
    t = 1101u;
    (void)step(&m, &f, t, 0);                        /* Backoff 1 s abgelaufen: WAIT_NET */
    connect_now(&m, &f, t + 100u);
    CHECK("T23 Zaehler 2 nach zweitem Verbinden", mqtt_connects(&m) == 2u);
}

int main(void)
{
    t17_fifo_capacity();
    t18_discovery_sizes();
    t19_order_online_fifo_state();
    t20_state_replacement_keeps_fifo();
    t21_disconnect_clears_fifo();
    t22_fifo_publish_failure();
    t23_last_will_and_connects();
    t01_initial_off();
    t02_broker_validation();
    t03_queue_latest_wins();
    t04_wait_net_no_calls();
    t05_happy_path();
    t06_publish_and_retry();
    t07_connect_timeout();
    t08_backoff_doubling_and_cap();
    t09_link_check();
    t10_net_loss();
    t11_disable();
    t12_time_wrap();
    t13_missing_port();
    t14_pending_survives_backoff();
    t15_bounded_calls_random();
    t16_null_safety();
    printf("ERGEBNIS: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
