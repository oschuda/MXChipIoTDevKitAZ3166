/*
 * test_net_step.c - Host-Tests fuer firmware/app/phase2/net_step.c.
 * Zwei Fake-Ports (WLAN und MQTT), simulierte Zeit. Kein Board, kein Netz, kein Broker.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "net_step.h"

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(name, cond) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL %s: %s (Zeile %d)\n", name, #cond, __LINE__); } \
} while (0)

/* ---- Fake-Ports mit Skript und Zaehlern ---- */
typedef struct {
    wifi_port_t wp;
    mqtt_port_t mp;
    int w_init_rc, w_start_rc, w_poll_rc, w_up;
    int m_start_rc, m_poll_rc, m_isc, m_pub_rc;
    uint32_t w_calls, m_calls;      /* je Port */
    uint32_t m_starts, m_pubs, m_closes;
    uint32_t calls;                 /* alle zusammen */
} fake_t;

static int wf_init(void *c) { fake_t *f = c; f->w_calls++; f->calls++; return f->w_init_rc; }
static int wf_start(void *c, const wifi_cred_t *cr)
{
    fake_t *f = c;
    f->w_calls++; f->calls++;
    (void)cr;
    return f->w_start_rc;
}
static int wf_poll(void *c) { fake_t *f = c; f->w_calls++; f->calls++; return f->w_poll_rc; }
static int wf_up(void *c) { fake_t *f = c; f->w_calls++; f->calls++; return f->w_up; }
static void wf_leave(void *c) { fake_t *f = c; f->w_calls++; f->calls++; }

static int mf_start(void *c, const mqtt_broker_t *b)
{
    fake_t *f = c;
    f->m_calls++; f->calls++; f->m_starts++;
    (void)b;
    return f->m_start_rc;
}
static int mf_poll(void *c) { fake_t *f = c; f->m_calls++; f->calls++; return f->m_poll_rc; }
static int mf_isc(void *c) { fake_t *f = c; f->m_calls++; f->calls++; return f->m_isc; }
static int mf_pub(void *c, const char *topic, const uint8_t *pl, uint32_t len, int retain)
{
    fake_t *f = c;
    f->m_calls++; f->calls++; f->m_pubs++;
    (void)topic; (void)pl; (void)len; (void)retain;
    return f->m_pub_rc;
}
static void mf_close(void *c) { fake_t *f = c; f->m_calls++; f->calls++; f->m_closes++; }

static void fake_init(fake_t *f)
{
    memset(f, 0, sizeof *f);
    f->w_init_rc = 0; f->w_start_rc = 0; f->w_poll_rc = WIFI_JOIN_OK; f->w_up = 1;
    f->m_start_rc = 0; f->m_poll_rc = MQTT_CONN_OK; f->m_isc = 1; f->m_pub_rc = 0;
    f->wp.ctx = f; f->wp.init = wf_init; f->wp.join_start = wf_start;
    f->wp.join_poll = wf_poll; f->wp.is_up = wf_up; f->wp.leave = wf_leave;
    f->mp.ctx = f; f->mp.connect_start = mf_start; f->mp.connect_poll = mf_poll;
    f->mp.is_connected = mf_isc; f->mp.publish = mf_pub; f->mp.close = mf_close;
}

static uint32_t g_max_per_tick = 0u;

/* Ein Tick mit Zaehlung der Port-Aufrufe in genau diesem Tick. */
static void tick(net_t *n, fake_t *f, uint32_t t)
{
    uint32_t before = f->calls;
    net_tick(n, t, &f->wp, &f->mp);
    if (f->calls - before > g_max_per_tick) {
        g_max_per_tick = f->calls - before;
    }
}

/* Laeuft ab t0 in 100-ms-Schritten, n Ticks. Liefert die naechste Zeit. */
static uint32_t run(net_t *n, fake_t *f, uint32_t t0, uint32_t ticks)
{
    uint32_t i;
    uint32_t t = t0;
    for (i = 0u; i < ticks; i++) {
        tick(n, f, t);
        t += NET_TICK_MS;
    }
    return t;
}

static void setup(net_t *n)
{
    net_init(n);
    (void)net_set_wifi_credentials(n, "net-example", "passphrase-example");
    (void)net_set_mqtt_broker(n, "broker.example", 1883u, "devices/edge/avail");
    net_enable(n);
}

static void t01_init_no_calls(void)
{
    net_t n;
    fake_t f;
    fake_init(&f);
    net_init(&n);
    tick(&n, &f, 0u);
    CHECK("T01 WLAN DISABLED", net_wifi_state(&n) == WIFI_ST_DISABLED);
    CHECK("T01 MQTT OFF", net_mqtt_state(&n) == MQTT_ST_OFF);
    CHECK("T01 ohne Einschalten keine Aufrufe", f.calls == 0u);
}

static void t02_rate_limit(void)
{
    net_t n;
    fake_t f;
    fake_init(&f);
    setup(&n);
    tick(&n, &f, 0u);                                /* WLAN: INIT -> START */
    CHECK("T02 erster Tick: ein Aufruf", f.calls == 1u);
    tick(&n, &f, 50u);                               /* zu frueh */
    tick(&n, &f, 99u);
    CHECK("T02 innerhalb 100 ms: keine Aufrufe", f.calls == 1u);
    tick(&n, &f, 100u);                              /* MQTT-Seite, WLAN nicht verbunden */
    CHECK("T02 bei 100 ms: Tick ausgefuehrt, MQTT ohne Netz", f.calls == 1u && f.m_calls == 0u);
    CHECK("T02 WLAN jetzt in START", net_wifi_state(&n) == WIFI_ST_START);
}

static void t03_happy_path(void)
{
    net_t n;
    fake_t f;
    uint8_t pl[2] = {0x10u, 0x20u};
    uint32_t t;
    fake_init(&f);
    setup(&n);
    t = run(&n, &f, 0u, 30u);                        /* 3 s */
    CHECK("T03 WLAN verbunden", net_wifi_state(&n) == WIFI_ST_CONNECTED);
    CHECK("T03 MQTT verbunden", net_mqtt_state(&n) == MQTT_ST_CONNECTED);
    CHECK("T03 nur 'online' gesendet", f.m_pubs == 1u);
    CHECK("T03 ein Verbindungsaufbau", net_mqtt_connects(&n) == 1u);
    CHECK("T03 queue ok", net_queue(&n, "edge/edge1/state", pl, 2u) == 0);
    (void)run(&n, &f, t, 10u);                       /* 1 s */
    CHECK("T03 Nachricht gesendet", f.m_pubs == 2u);
    CHECK("T03 published gezaehlt (online + State)", mqtt_published(&n.mqtt) == 2u);
}

static void t04_at_most_one_call_per_tick(void)
{
    net_t n;
    fake_t f;
    uint32_t t;
    uint8_t pl[1] = {0x01u};
    fake_init(&f);
    setup(&n);
    g_max_per_tick = 0u;
    f.w_poll_rc = WIFI_JOIN_PENDING;
    f.m_poll_rc = MQTT_CONN_PENDING;
    t = run(&n, &f, 0u, 20u);
    (void)net_queue(&n, "edge/edge1/state", pl, 1u);
    f.w_poll_rc = WIFI_JOIN_OK;
    f.m_poll_rc = MQTT_CONN_OK;
    f.m_pub_rc = -1;
    t = run(&n, &f, t, 40u);
    f.w_up = 0;
    f.m_isc = 0;
    f.w_start_rc = -1;
    (void)run(&n, &f, t, 80u);
    CHECK("T04 hoechstens ein Port-Aufruf je Tick", g_max_per_tick <= 1u);
}

static void t05_mqtt_waits_for_wifi(void)
{
    net_t n;
    fake_t f;
    uint32_t t;
    fake_init(&f);
    setup(&n);
    f.w_start_rc = -1;                               /* WLAN kommt nicht hoch */
    t = run(&n, &f, 0u, 100u);                       /* 10 s */
    CHECK("T05 WLAN nicht verbunden", net_wifi_state(&n) != WIFI_ST_CONNECTED);
    CHECK("T05 MQTT ohne WLAN: keine Verbindungsversuche", f.m_starts == 0u);
    CHECK("T05 MQTT ohne WLAN: nicht verbunden", net_mqtt_state(&n) != MQTT_ST_CONNECTED);
    (void)t;
}

static void t06_wifi_loss_closes_mqtt(void)
{
    net_t n;
    fake_t f;
    uint32_t t;
    fake_init(&f);
    setup(&n);
    t = run(&n, &f, 0u, 30u);
    CHECK("T06 vor Verlust beide verbunden",
          net_wifi_state(&n) == WIFI_ST_CONNECTED && net_mqtt_state(&n) == MQTT_ST_CONNECTED);
    f.w_up = 0;                                      /* WLAN faellt aus */
    t = run(&n, &f, t, 40u);
    CHECK("T06 WLAN im Backoff oder Neuaufbau", net_wifi_state(&n) != WIFI_ST_CONNECTED);
    CHECK("T06 MQTT nicht mehr verbunden", net_mqtt_state(&n) != MQTT_ST_CONNECTED);
    CHECK("T06 MQTT hat geschlossen", f.m_closes >= 1u);
}

static void t07_disable_closes_active_connections(void)
{
    net_t n;
    fake_t f;
    fake_init(&f);
    setup(&n);
    (void)run(&n, &f, 0u, 30u);
    net_disable(&n, &f.wp, &f.mp);
    CHECK("T07 WLAN DISABLED", net_wifi_state(&n) == WIFI_ST_DISABLED);
    CHECK("T07 MQTT OFF", net_mqtt_state(&n) == MQTT_ST_OFF);
    CHECK("T07 MQTT geschlossen", f.m_closes == 1u);
    CHECK("T07 WLAN verlassen", f.w_calls > 0u);
}

static void t08_no_broker_keeps_mqtt_off(void)
{
    net_t n;
    fake_t f;
    fake_init(&f);
    net_init(&n);
    (void)net_set_wifi_credentials(&n, "net-example", "passphrase-example");
    net_enable(&n);
    (void)run(&n, &f, 0u, 30u);
    CHECK("T08 WLAN verbunden", net_wifi_state(&n) == WIFI_ST_CONNECTED);
    CHECK("T08 ohne Broker: MQTT OFF", net_mqtt_state(&n) == MQTT_ST_OFF);
    CHECK("T08 ohne Broker: keine MQTT-Aufrufe", f.m_calls == 0u);
}

static void t09_random_bounded(void)
{
    net_t n;
    fake_t f;
    uint32_t t = 0u;
    uint32_t i;
    uint32_t seed = 4242u;
    uint8_t pl[3] = {1u, 2u, 3u};
    fake_init(&f);
    setup(&n);
    g_max_per_tick = 0u;
    for (i = 0u; i < 5000u; i++) {
        seed = seed * 1103515245u + 12345u;
        t += 1u + ((seed >> 16) & 0x7Fu);            /* 1 bis 128 ms */
        switch ((seed >> 8) & 7u) {
        case 0: f.w_start_rc = (seed & 1u) ? 0 : -1; break;
        case 1: f.w_poll_rc = (int)((seed >> 4) % 3u) - 1; break;
        case 2: f.w_up = (int)((seed >> 4) & 1u); break;
        case 3: f.m_start_rc = (seed & 3u) ? 0 : -1; break;
        case 4: f.m_poll_rc = (int)((seed >> 4) % 3u) - 1; break;
        case 5: f.m_isc = (int)((seed >> 4) & 1u); break;
        case 6: f.m_pub_rc = (seed & 3u) ? 0 : -1; break;
        default: (void)net_queue(&n, "edge/edge1/state", pl, 3u); break;
        }
        tick(&n, &f, t);
    }
    CHECK("T09 hoechstens ein Port-Aufruf je Tick", g_max_per_tick <= 1u);
    CHECK("T09 WLAN wurde aufgebaut", f.w_calls > 0u);
    CHECK("T09 MQTT wurde versucht", f.m_starts > 0u);
}

static void t10_null_safety(void)
{
    net_t n;
    net_init(NULL);
    net_enable(NULL);
    net_tick(NULL, 0u, NULL, NULL);
    CHECK("T10 set_wifi(NULL)", net_set_wifi_credentials(NULL, "a", "bbbbbbbb") == -1);
    CHECK("T10 set_mqtt(NULL)", net_set_mqtt_broker(NULL, "h", 1u, "t") == -1);
    CHECK("T10 queue(NULL)", net_queue(NULL, NULL, NULL, 1u) == -1);
    CHECK("T10 wifi_state(NULL)", net_wifi_state(NULL) == WIFI_ST_DISABLED);
    CHECK("T10 mqtt_state(NULL)", net_mqtt_state(NULL) == MQTT_ST_OFF);
    net_init(&n);
    net_disable(&n, NULL, NULL);
    CHECK("T10 disable ohne Ports sicher", net_wifi_state(&n) == WIFI_ST_DISABLED);
}

static void t11_display_codes(void)
{
    CHECK("T11 WLAN DISABLED=A", net_wifi_code(WIFI_ST_DISABLED) == 'A');
    CHECK("T11 WLAN NO_CRED=K", net_wifi_code(WIFI_ST_NO_CRED) == 'K');
    CHECK("T11 WLAN NO_PORT=P", net_wifi_code(WIFI_ST_NO_PORT) == 'P');
    CHECK("T11 WLAN INIT=S", net_wifi_code(WIFI_ST_INIT) == 'S');
    CHECK("T11 WLAN START=S", net_wifi_code(WIFI_ST_START) == 'S');
    CHECK("T11 WLAN JOINING=S", net_wifi_code(WIFI_ST_JOINING) == 'S');
    CHECK("T11 WLAN CONNECTED=V", net_wifi_code(WIFI_ST_CONNECTED) == 'V');
    CHECK("T11 WLAN BACKOFF=B", net_wifi_code(WIFI_ST_BACKOFF) == 'B');
    CHECK("T11 MQTT OFF=A", net_mqtt_code(MQTT_ST_OFF) == 'A');
    CHECK("T11 MQTT NO_PORT=P", net_mqtt_code(MQTT_ST_NO_PORT) == 'P');
    CHECK("T11 MQTT WAIT_NET=W", net_mqtt_code(MQTT_ST_WAIT_NET) == 'W');
    CHECK("T11 MQTT CONNECTING=S", net_mqtt_code(MQTT_ST_CONNECTING) == 'S');
    CHECK("T11 MQTT CONNECTED=V", net_mqtt_code(MQTT_ST_CONNECTED) == 'V');
    CHECK("T11 MQTT BACKOFF=B", net_mqtt_code(MQTT_ST_BACKOFF) == 'B');
}

int main(void)
{
    t01_init_no_calls();
    t02_rate_limit();
    t03_happy_path();
    t04_at_most_one_call_per_tick();
    t05_mqtt_waits_for_wifi();
    t06_wifi_loss_closes_mqtt();
    t07_disable_closes_active_connections();
    t08_no_broker_keeps_mqtt_off();
    t09_random_bounded();
    t10_null_safety();
    t11_display_codes();
    printf("ERGEBNIS: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
