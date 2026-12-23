/*
 * test_port_contract.c - Port-Vertragstests fuer Adapter und Zustandsautomaten (C99).
 * Testimplementierung des Shim mit Skript und Zaehlern. Kein Board, kein Netz, kein Broker.
 * Zugangsdaten sind synthetische Testwerte.
 */
#include <stdio.h>
#include <string.h>
#include "port_adapter.h"
#include "net_step.h"

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(name, cond) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL %s: %s (Zeile %d)\n", name, #cond, __LINE__); } \
} while (0)

/* ---- Fake-Shim ---- */
typedef struct {
    int init_rc, start_rc, poll_rc, up;
    int mstart_rc, mpoll_rc, misc, mpub_rc;
    uint32_t calls;          /* alle Shim-Aufrufe */
    uint32_t w_calls;        /* nur WLAN-Aufrufe */
    uint32_t m_calls;        /* nur MQTT-Aufrufe */
    uint32_t leaves;
    uint32_t joins;          /* Aufrufe von join_start */
    uint32_t leaves_at_join; /* Zahl der leave()-Aufrufe zum Zeitpunkt des letzten join_start */
    uint32_t mcloses;        /* Aufrufe von mq_close */
    uint32_t mpubs;
    uint32_t pub_disc;       /* gesendete Discovery-Nachrichten */
    uint32_t pub_online;     /* gesendete retained "online"-Nachrichten */
    char     last_ssid[64];
    char     last_psk[64];
} fake_t;

static fake_t *g;            /* aktive Fake-Instanz fuer die statischen Funktionen */

static int s_init(void)            { g->calls++; g->w_calls++; return g->init_rc; }
static int s_join_start(const char *ssid, const char *psk)
{
    g->calls++; g->w_calls++;
    g->joins++;
    g->leaves_at_join = g->leaves;
    strncpy(g->last_ssid, ssid, sizeof g->last_ssid - 1u);
    strncpy(g->last_psk, psk, sizeof g->last_psk - 1u);
    return g->start_rc;
}
static int s_join_poll(void)       { g->calls++; g->w_calls++; return g->poll_rc; }
static int s_is_up(void)           { g->calls++; g->w_calls++; return g->up; }
static void s_leave(void)          { g->calls++; g->w_calls++; g->leaves++; }
static int s_mstart(const char *h, uint16_t p, const char *t, const char *pl)
{
    (void)h; (void)p; (void)t; (void)pl;
    g->calls++; g->m_calls++;
    return g->mstart_rc;
}
static int s_mpoll(void)           { g->calls++; g->m_calls++; return g->mpoll_rc; }
static int s_misc(void)            { g->calls++; g->m_calls++; return g->misc; }
#define T_DISC  "homeassistant/test/config"
#define T_AVAIL "test/avail"

static int s_mpub(const char *t, const uint8_t *p, uint32_t l, int r)
{
    (void)p; (void)l;
    g->calls++; g->m_calls++;
    if (g->mpub_rc != 0) {
        return g->mpub_rc;
    }
    g->mpubs++;
    if (strcmp(t, T_DISC) == 0) {
        g->pub_disc++;
    }
    if (strcmp(t, T_AVAIL) == 0 && r == 1) {
        g->pub_online++;
    }
    return 0;
}
static void s_mclose(void)         { g->calls++; g->m_calls++; g->mcloses++; }

static void fake_setup(fake_t *f, wlan_shim_t *s)
{
    memset(f, 0, sizeof *f);
    memset(s, 0, sizeof *s);
    f->up = 1;
    f->misc = 1;
    s->init = s_init;
    s->join_start = s_join_start;
    s->join_poll = s_join_poll;
    s->is_up = s_is_up;
    s->leave = s_leave;
    s->mq_connect_start = s_mstart;
    s->mq_connect_poll = s_mpoll;
    s->mq_is_connected = s_misc;
    s->mq_publish = s_mpub;
    s->mq_close = s_mclose;
    g = f;
}

/* Gueltige Zugangsdaten fuer alle WLAN-Tests (synthetisch, keine echten Werte). */
static void set_creds(wifi_t *w)
{
    CHECK("cred gueltig", wifi_set_credentials(w, "TESTNETZ", "testpass123") == 0);
}

/* T1: join_start schlaegt fehl -> BACKOFF mit 1 s Wartezeit. */
static void t1_join_start_fail(void)
{
    fake_t f; wlan_shim_t s; wifi_port_t p; wifi_adapter_t wa; wifi_t w;
    fake_setup(&f, &s);
    f.start_rc = -1;
    adapter_wifi_port(&p, &wa, &s);
    wifi_init(&w);
    set_creds(&w);
    wifi_enable(&w);
    wifi_step(&w, 0u, &p);                 /* INIT -> START */
    wifi_step(&w, 100u, &p);               /* START: join_start schlaegt fehl */
    CHECK("T1 Zustand BACKOFF", wifi_state(&w) == WIFI_ST_BACKOFF);
    CHECK("T1 Fehler gezaehlt", w.errors == 1u);
    CHECK("T1 erste Wartezeit 1 s", w.backoff_ms == WIFI_BACKOFF_MIN_MS);
    CHECK("T1 kein Verbinden gemeldet", wifi_state(&w) != WIFI_ST_CONNECTED);
}

/* T2: join_poll bleibt auf PENDING -> nach 15 s Timeout: leave() genau einmal, BACKOFF. */
static void t2_join_timeout(void)
{
    fake_t f; wlan_shim_t s; wifi_port_t p; wifi_adapter_t wa; wifi_t w;
    fake_setup(&f, &s);
    f.poll_rc = 1;                          /* laeuft noch */
    adapter_wifi_port(&p, &wa, &s);
    wifi_init(&w);
    set_creds(&w);
    wifi_enable(&w);
    wifi_step(&w, 0u, &p);                  /* INIT -> START */
    wifi_step(&w, 100u, &p);                /* START -> JOINING, t_mark = 100 */
    wifi_step(&w, 14900u, &p);              /* noch innerhalb 15 s */
    CHECK("T2 noch JOINING vor Timeout", wifi_state(&w) == WIFI_ST_JOINING);
    CHECK("T2 kein leave vor Timeout", f.leaves == 0u);
    wifi_step(&w, 15100u, &p);              /* Timeout */
    CHECK("T2 BACKOFF nach Timeout", wifi_state(&w) == WIFI_ST_BACKOFF);
    CHECK("T2 leave genau einmal", f.leaves == 1u);
}

/* T3: Verbindung steht, dann faellt is_up auf 0 -> BACKOFF, Fehler gezaehlt. */
static void t3_link_drop(void)
{
    fake_t f; wlan_shim_t s; wifi_port_t p; wifi_adapter_t wa; wifi_t w;
    fake_setup(&f, &s);
    adapter_wifi_port(&p, &wa, &s);
    wifi_init(&w);
    set_creds(&w);
    wifi_enable(&w);
    wifi_step(&w, 0u, &p);                  /* INIT -> START */
    wifi_step(&w, 100u, &p);                /* START -> JOINING */
    wifi_step(&w, 200u, &p);                /* JOINING: poll OK -> CONNECTED */
    CHECK("T3 CONNECTED", wifi_state(&w) == WIFI_ST_CONNECTED);
    f.up = 0;
    wifi_step(&w, 300u, &p);                /* CONNECTED: is_up 0 -> BACKOFF */
    CHECK("T3 BACKOFF nach Abbruch", wifi_state(&w) == WIFI_ST_BACKOFF);
    CHECK("T3 Fehler gezaehlt", w.errors == 1u);
}

/* T4: MQTT-publish schlaegt fehl -> BACKOFF, Nachricht als verloren gezaehlt (nicht still verworfen). */
static void t4_publish_fail(void)
{
    fake_t f; wlan_shim_t s; mqtt_port_t p; mqtt_t m;
    uint32_t t;
    int i;
    fake_setup(&f, &s);
    adapter_mqtt_port(&p, &s);
    mqtt_init(&m);
    CHECK("T4 broker gesetzt", mqtt_set_broker(&m, "broker.test", 1883u, "test/avail") == 0);
    CHECK("T4 enable", mqtt_enable(&m) == 0);
    t = 0u;
    for (i = 0; i < 30 && mqtt_state(&m) != MQTT_ST_CONNECTED; i++) {
        mqtt_step(&m, t, 1, &p);
        t += 1000u;
    }
    CHECK("T4 CONNECTED erreicht", mqtt_state(&m) == MQTT_ST_CONNECTED);
    CHECK("T4 online in FIFO", mqtt_outbox_count(&m) == 1u);
    f.mpub_rc = -1;                          /* publish schlaegt fehl */
    for (i = 0; i < 30 && mqtt_state(&m) == MQTT_ST_CONNECTED; i++) {
        mqtt_step(&m, t, 1, &p);
        t += 1000u;
    }
    CHECK("T4 BACKOFF nach fehlgeschlagenem publish", mqtt_state(&m) == MQTT_ST_BACKOFF);
    CHECK("T4 nichts als gesendet gezaehlt", mqtt_published(&m) == 0u);
    CHECK("T4 Nachricht als verloren gezaehlt", mqtt_lost(&m) >= 1u);
}

/* T5: Port unvollstaendig (Funktionszeiger NULL) -> NO_PORT, keinerlei Port-Aufruf. */
static void t5_incomplete_port(void)
{
    fake_t f; wlan_shim_t s; wifi_port_t p; wifi_adapter_t wa; wifi_t w;
    fake_setup(&f, &s);
    adapter_wifi_port(&p, &wa, &s);
    p.join_poll = NULL;                     /* unvollstaendig */
    wifi_init(&w);
    set_creds(&w);
    wifi_enable(&w);
    wifi_step(&w, 0u, &p);
    CHECK("T5 Zustand NO_PORT", wifi_state(&w) == WIFI_ST_NO_PORT);
    CHECK("T5 kein Shim-Aufruf", f.calls == 0u);
}

/* T6: ungueltige Zugangsdaten -> abgelehnt, kein join_start-Aufruf. */
static void t6_invalid_creds(void)
{
    fake_t f; wlan_shim_t s; wifi_port_t p; wifi_adapter_t wa; wifi_t w;
    char long_ssid[40];
    fake_setup(&f, &s);
    adapter_wifi_port(&p, &wa, &s);
    wifi_init(&w);
    memset(long_ssid, 'a', sizeof long_ssid - 1u);
    long_ssid[sizeof long_ssid - 1u] = '\0';
    CHECK("T6 PSK 7 Zeichen abgelehnt", wifi_set_credentials(&w, "TESTNETZ", "1234567") == -1);
    CHECK("T6 PSK 64 Zeichen abgelehnt",
          wifi_set_credentials(&w, "TESTNETZ", "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijkl") == -1);
    CHECK("T6 SSID 39 Zeichen abgelehnt", wifi_set_credentials(&w, long_ssid, "testpass123") == -1);
    CHECK("T6 SSID leer abgelehnt", wifi_set_credentials(&w, "", "testpass123") == -1);
    wifi_enable(&w);
    wifi_step(&w, 0u, &p);
    wifi_step(&w, 100u, &p);
    CHECK("T6 kein Verbindungsversuch", f.w_calls == 0u);
    CHECK("T6 Zustand NO_CRED", wifi_state(&w) == WIFI_ST_NO_CRED);
}

/* T7: net_tick() laeuft nur alle 100 ms; gerade Ticks rufen nur WLAN, ungerade nur MQTT,
 * und hoechstens ein Port-Aufruf je Tick. Nach 4 s sind WLAN und MQTT verbunden. */
static void t7_net_tick_alternation(void)
{
    fake_t f; wlan_shim_t s; wifi_port_t wp; wifi_adapter_t wa; mqtt_port_t mp; net_t n;
    uint32_t wb, mb, before;
    uint32_t bad_parity = 0u;
    uint32_t over_one = 0u;
    uint32_t i;

    fake_setup(&f, &s);
    adapter_wifi_port(&wp, &wa, &s);
    adapter_mqtt_port(&mp, &s);
    net_init(&n);
    CHECK("T7 Zugangsdaten", net_set_wifi_credentials(&n, "TESTNETZ", "testpass123") == 0);
    CHECK("T7 Broker", net_set_mqtt_broker(&n, "broker.test", 1883u, "test/avail") == 0);
    net_enable(&n);

    net_tick(&n, 0u, &wp, &mp);             /* Tick 0 (gerade) */
    before = f.calls;
    net_tick(&n, 50u, &wp, &mp);            /* weniger als 100 ms: ohne Wirkung */
    CHECK("T7 Tick unter 100 ms ohne Port-Aufruf", f.calls == before);

    for (i = 1u; i <= 40u; i++) {
        wb = f.w_calls;
        mb = f.m_calls;
        net_tick(&n, i * 100u, &wp, &mp);
        {
            uint32_t wd = f.w_calls - wb;
            uint32_t md = f.m_calls - mb;
            if ((wd + md) > 1u) {
                over_one++;
            }
            if (((i & 1u) == 0u && md > 0u) || ((i & 1u) == 1u && wd > 0u)) {
                bad_parity++;
            }
        }
    }
    CHECK("T7 gerade/ungerade Ticks getrennt (WLAN/MQTT)", bad_parity == 0u);
    CHECK("T7 hoechstens ein Port-Aufruf je Tick", over_one == 0u);
    CHECK("T7 WLAN verbunden", net_wifi_state(&n) == WIFI_ST_CONNECTED);
    CHECK("T7 MQTT verbunden", net_mqtt_state(&n) == MQTT_ST_CONNECTED);
}

/* T8: Neuaufbau nach Abbruch. Ein Abbruch leert die FIFO (mit Zaehler). Die Anwendung
 * reiht Discovery ueber net_announce_pending() nach jedem neuen Verbindungsaufbau ein;
 * "online" (retained) setzt der Automat selbst. Der Abbruch passiert direkt nach dem ersten
 * CONNECTED, bevor etwas gesendet wurde. Der zweite Aufbau muss beides nachholen. */
static void tick_once(net_t *n, uint32_t *t, const wifi_port_t *wp, const mqtt_port_t *mp)
{
    net_tick(n, *t, wp, mp);
    *t += NET_TICK_MS;
}

static void t8_reconnect_discovery(void)
{
    fake_t f; wlan_shim_t s; wifi_port_t wp; wifi_adapter_t wa; mqtt_port_t mp; net_t n;
    static const uint8_t disc[] = "{}";
    net_msg_t msgs[1];
    uint32_t seen = 0u;
    uint32_t t = 0u;
    uint32_t i;
    int rc;
    int rc_bad = 0;
    int dropped = 0;

    fake_setup(&f, &s);
    adapter_wifi_port(&wp, &wa, &s);
    adapter_mqtt_port(&mp, &s);
    net_init(&n);
    msgs[0].topic = T_DISC;
    msgs[0].payload = disc;
    msgs[0].len = 2u;
    msgs[0].retain = 1;
    CHECK("T8 Zugangsdaten", net_set_wifi_credentials(&n, "TESTNETZ", "testpass123") == 0);
    CHECK("T8 Broker", net_set_mqtt_broker(&n, "broker.test", 1883u, T_AVAIL) == 0);
    net_enable(&n);

    /* Erster Aufbau: sobald CONNECTED erreicht ist, Link abschalten, bevor gesendet wird. */
    for (i = 0u; i < 200u && !dropped; i++) {
        tick_once(&n, &t, &wp, &mp);
        rc = net_announce_pending(&n, &seen, msgs, 1u);
        if (rc == -2) {
            rc_bad++;
        }
        if (net_mqtt_state(&n) == MQTT_ST_CONNECTED) {
            f.up = 0;
            dropped = 1;
        }
    }
    CHECK("T8 erster Aufbau erreicht", dropped == 1);
    CHECK("T8 vor Abbruch nichts gesendet", f.pub_disc == 0u && f.pub_online == 0u);

    /* Abbruch abwarten: MQTT geht in BACKOFF, FIFO wird geleert und gezaehlt. */
    for (i = 0u; i < 50u && net_mqtt_state(&n) != MQTT_ST_BACKOFF; i++) {
        tick_once(&n, &t, &wp, &mp);
        rc = net_announce_pending(&n, &seen, msgs, 1u);
        if (rc == -2) {
            rc_bad++;
        }
    }
    CHECK("T8 MQTT nach Abbruch in BACKOFF", net_mqtt_state(&n) == MQTT_ST_BACKOFF);
    CHECK("T8 Abbruch zaehlt Verlust (online und Discovery)", mqtt_lost(&n.mqtt) >= 2u);
    f.up = 1;

    /* Zweiter Aufbau: Discovery und online muessen nachgeholt werden. */
    for (i = 0u; i < 300u && (mqtt_connects(&n.mqtt) < 2u || mqtt_outbox_count(&n.mqtt) > 0u); i++) {
        tick_once(&n, &t, &wp, &mp);
        rc = net_announce_pending(&n, &seen, msgs, 1u);
        if (rc == -2) {
            rc_bad++;
        }
    }
    CHECK("T8 zweiter Aufbau", mqtt_connects(&n.mqtt) == 2u);
    CHECK("T8 Discovery nach Neuaufbau gesendet", f.pub_disc == 1u);
    CHECK("T8 online nach Neuaufbau gesendet", f.pub_online == 1u);
    CHECK("T8 FIFO leer nach Neuaufbau", mqtt_outbox_count(&n.mqtt) == 0u);
    CHECK("T8 Verbindungsmerker nachgezogen", seen == 2u);
    CHECK("T8 keine ungueltigen Argumente", rc_bad == 0);
}

/* T9: Grenzfaelle von net_announce_pending(). */
static void t9_announce_edges(void)
{
    net_t n;
    net_msg_t bad_topic[1];
    net_msg_t ok[1];
    static const uint8_t p[] = "x";
    uint32_t seen = 0u;
    uint32_t k;
    int rc;

    net_init(&n);
    ok[0].topic = T_DISC;
    ok[0].payload = p;
    ok[0].len = 1u;
    ok[0].retain = 1;
    bad_topic[0] = ok[0];
    bad_topic[0].topic = "";

    CHECK("T9 NULL-Zeiger -> -2", net_announce_pending(NULL, &seen, ok, 1u) == -2);
    CHECK("T9 NULL-seen -> -2", net_announce_pending(&n, NULL, ok, 1u) == -2);
    CHECK("T9 count>0 ohne msgs -> -2", net_announce_pending(&n, &seen, NULL, 1u) == -2);
    seen = 99u;                       /* != Verbindungszaehler (0): Pruefung der Nachrichten laeuft */
    CHECK("T9 leerer Topic -> -2", net_announce_pending(&n, &seen, bad_topic, 1u) == -2);
    CHECK("T9 ungueltiger Eingang laesst seen unveraendert", seen == 99u);
    CHECK("T9 ungueltiger Eingang reiht nichts ein", mqtt_outbox_count(&n.mqtt) == 0u);
    seen = 0u;

    /* FIFO voll: MQTT_OUTBOX_N Eintraege, dann ein neuer Verbindungsaufbau gemeldet -> -1, seen bleibt. */
    for (k = 0u; k < MQTT_OUTBOX_N; k++) {
        CHECK("T9 FIFO fuellen", mqtt_enqueue(&n.mqtt, T_DISC, p, 1u, 0) == 0);
    }
    seen = 99u;                       /* != Verbindungszaehler (0): neuer Aufbau gemeldet */
    rc = net_announce_pending(&n, &seen, ok, 1u);
    CHECK("T9 FIFO voll -> -1", rc == -1);
    CHECK("T9 seen bleibt bei -1", seen == 99u);
    CHECK("T9 nichts eingereiht bei -1", mqtt_outbox_count(&n.mqtt) == MQTT_OUTBOX_N);
}

/* T10: WLAN bricht im verbundenen Zustand ab. MQTT geht ueber net_up = 0 in BACKOFF, leert die
 * FIFO (mqtt_lost) und ruft close() genau einmal auf. Solange WLAN aus ist, gibt es keine
 * publish- und keine Verbindungsaufrufe. Nach dem Wiederherstellen verbindet MQTT erneut. */
static void t10_wlan_abort_mqtt(void)
{
    fake_t f; wlan_shim_t s; wifi_port_t wp; wifi_adapter_t wa; mqtt_port_t mp; net_t n;
    uint8_t pl[1] = { 'x' };
    uint32_t t = 0u;
    uint32_t mcalls_before;
    uint32_t pubs_before;
    uint32_t i;
    int connected = 0;

    fake_setup(&f, &s);
    adapter_wifi_port(&wp, &wa, &s);
    adapter_mqtt_port(&mp, &s);
    net_init(&n);
    CHECK("T10 Zugangsdaten", net_set_wifi_credentials(&n, "TESTNETZ", "testpass123") == 0);
    CHECK("T10 Broker", net_set_mqtt_broker(&n, "broker.test", 1883u, T_AVAIL) == 0);
    net_enable(&n);

    for (i = 0u; i < 200u && !connected; i++) {
        tick_once(&n, &t, &wp, &mp);
        if (net_mqtt_state(&n) == MQTT_ST_CONNECTED) {
            connected = 1;
        }
    }
    CHECK("T10 vor Abbruch verbunden", connected == 1);

    /* WLAN faellt, direkt nach CONNECTED. Eine Nachricht liegt in der FIFO.
     * Der Join bleibt waehrend des Ausfalls offen (poll = laeuft), sonst meldet der Fake
     * einen Erfolg bei is_up = 0, was kein Treiber tut. */
    f.up = 0;
    f.poll_rc = 1;
    CHECK("T10 Nachricht eingereiht", mqtt_enqueue(&n.mqtt, T_DISC, pl, 1u, 1) == 0);
    mcalls_before = f.m_calls;
    pubs_before = f.mpubs;
    for (i = 0u; i < 60u; i++) {
        tick_once(&n, &t, &wp, &mp);
    }
    CHECK("T10 MQTT in WAIT_NET (WLAN aus)", net_mqtt_state(&n) == MQTT_ST_WAIT_NET);
    CHECK("T10 kein publish bei WLAN aus", f.mpubs == pubs_before);
    CHECK("T10 genau ein close(), sonst keine MQTT-Aufrufe", f.m_calls - mcalls_before == 1u);
    CHECK("T10 close() genau einmal", f.mcloses == 1u);
    CHECK("T10 FIFO geleert", mqtt_outbox_count(&n.mqtt) == 0u);
    CHECK("T10 Verlust gezaehlt (online und Nachricht)", mqtt_lost(&n.mqtt) >= 2u);

    /* WLAN wieder da: MQTT verbindet erneut, FIFO bleibt leer (Discovery kommt aus der Anwendung). */
    f.up = 1;
    f.poll_rc = 0;
    for (i = 0u; i < 300u && net_mqtt_state(&n) != MQTT_ST_CONNECTED; i++) {
        tick_once(&n, &t, &wp, &mp);
    }
    CHECK("T10 nach Wiederherstellung verbunden", net_mqtt_state(&n) == MQTT_ST_CONNECTED);
    CHECK("T10 zweiter Verbindungsaufbau gezaehlt", mqtt_connects(&n.mqtt) == 2u);
}

/* T11: Linkabbruch ohne leave() des Automaten. Der Adapter muss vor dem naechsten join_start
 * genau einmal leave() des Shim aufrufen. Beim ersten Join ist kein leave() faellig. */
static void t11_join_after_link_loss(void)
{
    fake_t f; wlan_shim_t s; wifi_port_t wp; wifi_adapter_t wa; wifi_t w;
    uint32_t t;
    int ok = 0;

    fake_setup(&f, &s);
    adapter_wifi_port(&wp, &wa, &s);
    wifi_init(&w);
    CHECK("T11 Zugangsdaten", wifi_set_credentials(&w, "TESTNETZ", "testpass123") == 0);
    wifi_enable(&w);

    wifi_step(&w, 0u, &wp);                 /* INIT -> START */
    wifi_step(&w, 100u, &wp);               /* START -> JOINING, erster join_start */
    wifi_step(&w, 200u, &wp);               /* JOINING: OK -> CONNECTED */
    CHECK("T11 erster Join verbunden", wifi_state(&w) == WIFI_ST_CONNECTED);
    CHECK("T11 erster Join ohne vorheriges leave()", f.leaves_at_join == 0u && f.joins == 1u);

    f.up = 0;
    wifi_step(&w, 300u, &wp);               /* CONNECTED: is_up 0 -> BACKOFF, kein leave() des Automaten */
    CHECK("T11 BACKOFF nach Linkabbruch", wifi_state(&w) == WIFI_ST_BACKOFF);
    CHECK("T11 Automat hat selbst kein leave() gerufen", f.leaves == 0u);

    f.up = 1;
    for (t = 400u; t <= 6000u; t += 100u) {
        wifi_step(&w, t, &wp);
        if (f.joins == 2u) {
            ok = 1;
            break;
        }
    }
    CHECK("T11 zweiter join_start erreicht", ok == 1);
    CHECK("T11 vor zweitem join_start genau ein leave() des Shim", f.leaves_at_join == 1u);
    CHECK("T11 insgesamt genau ein leave()", f.leaves == 1u);
}

int main(void)
{
    t1_join_start_fail();
    t2_join_timeout();
    t3_link_drop();
    t4_publish_fail();
    t5_incomplete_port();
    t6_invalid_creds();
    t7_net_tick_alternation();
    t8_reconnect_discovery();
    t9_announce_edges();
    t10_wlan_abort_mqtt();
    t11_join_after_link_loss();
    printf("port_contract: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
