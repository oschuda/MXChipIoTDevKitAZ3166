/*
 * test_wifi_step.c - Host-Tests fuer firmware/app/phase2/wifi_step.c.
 * Simulierte Zeit, Fake-Port mit Skript. Kein Board, kein WLAN-Treiber, kein Netz.
 * Nachweis der Zustandslogik, kein Funknachweis.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "wifi_step.h"

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(name, cond) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL %s: %s (Zeile %d)\n", name, #cond, __LINE__); } \
} while (0)

/* ---- Fake-Port: Ergebnisse werden per Skript gesetzt, Aufrufe gezaehlt ---- */
typedef struct {
    int init_rc;        /* Rueckgabe von init */
    int start_rc;       /* Rueckgabe von join_start */
    int poll_rc;        /* Rueckgabe von join_poll (WIFI_JOIN_*) */
    int up;             /* Rueckgabe von is_up */
    uint32_t n_init;
    uint32_t n_start;
    uint32_t n_poll;
    uint32_t n_up;
    uint32_t n_leave;
    uint32_t n_calls;   /* alle Port-Aufrufe zusammen */
    int last_cred_ok;   /* join_start hat gueltige Zugangsdaten gesehen */
} fake_t;

static int f_init(void *c)
{
    fake_t *f = (fake_t *)c;
    f->n_init++; f->n_calls++;
    return f->init_rc;
}
static int f_start(void *c, const wifi_cred_t *cred)
{
    fake_t *f = (fake_t *)c;
    f->n_start++; f->n_calls++;
    f->last_cred_ok = (cred != NULL && cred->ssid[0] != '\0' && cred->psk[0] != '\0');
    return f->start_rc;
}
static int f_poll(void *c)
{
    fake_t *f = (fake_t *)c;
    f->n_poll++; f->n_calls++;
    return f->poll_rc;
}
static int f_up(void *c)
{
    fake_t *f = (fake_t *)c;
    f->n_up++; f->n_calls++;
    return f->up;
}
static void f_leave(void *c)
{
    fake_t *f = (fake_t *)c;
    f->n_leave++; f->n_calls++;
}

static wifi_port_t make_port(fake_t *f)
{
    wifi_port_t p;
    p.ctx = f;
    p.init = f_init;
    p.join_start = f_start;
    p.join_poll = f_poll;
    p.is_up = f_up;
    p.leave = f_leave;
    return p;
}

static void fake_reset(fake_t *f)
{
    memset(f, 0, sizeof *f);
    f->init_rc = 0;
    f->start_rc = 0;
    f->poll_rc = WIFI_JOIN_PENDING;
    f->up = 1;
}

static void set_ok_creds(wifi_t *w)
{
    (void)wifi_set_credentials(w, "TESTNETZ", "testpass1");
}

/* ---- Tests ---- */

static void t01_initial_disabled(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    CHECK("T01 Start DISABLED", wifi_state(&w) == WIFI_ST_DISABLED);
    (void)wifi_step(&w, 0u, &p);
    CHECK("T01 DISABLED bleibt", wifi_state(&w) == WIFI_ST_DISABLED);
    CHECK("T01 DISABLED: kein Port-Aufruf", f.n_calls == 0u);
}

static void t02_enable_without_credentials(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    wifi_enable(&w);
    (void)wifi_step(&w, 0u, &p);
    CHECK("T02 ohne Zugangsdaten: INIT, dann NO_CRED", wifi_state(&w) == WIFI_ST_NO_CRED);
    CHECK("T02 ohne Zugangsdaten: kein init", f.n_init == 0u);
    CHECK("T02 ohne Zugangsdaten: kein join", f.n_start == 0u);
    (void)wifi_step(&w, 10u, &p);
    CHECK("T02 NO_CRED: kein Port-Aufruf", f.n_calls == 0u);
    set_ok_creds(&w);
    (void)wifi_step(&w, 20u, &p);
    CHECK("T02 Zugangsdaten nachgereicht: INIT", wifi_state(&w) == WIFI_ST_INIT);
}

static void t03_credential_validation(void)
{
    wifi_t w;
    char ssid33[34]; char psk64[65]; char psk7[] = "1234567"; char psk8[] = "12345678";
    memset(ssid33, 'a', 33); ssid33[33] = '\0';
    memset(psk64, 'b', 64); psk64[64] = '\0';
    wifi_init(&w);
    CHECK("T03 leere SSID abgelehnt", wifi_set_credentials(&w, "", "testpass1") == -1);
    CHECK("T03 SSID 33 Zeichen abgelehnt", wifi_set_credentials(&w, ssid33, "testpass1") == -1);
    CHECK("T03 PSK 7 Zeichen abgelehnt", wifi_set_credentials(&w, "NETZ", psk7) == -1);
    CHECK("T03 PSK 64 Zeichen abgelehnt", wifi_set_credentials(&w, "NETZ", psk64) == -1);
    CHECK("T03 NULL-SSID abgelehnt", wifi_set_credentials(&w, NULL, "testpass1") == -1);
    CHECK("T03 nach Fehlern keine Zugangsdaten", w.has_cred == 0u);
    CHECK("T03 PSK 8 Zeichen angenommen", wifi_set_credentials(&w, "NETZ", psk8) == 0);
    CHECK("T03 gespeichert mit Abschluss", w.cred.psk[8] == '\0' && w.cred.ssid[4] == '\0');
}

static void t04_happy_path_bounded(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    set_ok_creds(&w);
    wifi_enable(&w);

    (void)wifi_step(&w, 0u, &p);
    CHECK("T04 Schritt 1: INIT -> START", wifi_state(&w) == WIFI_ST_START);
    CHECK("T04 Schritt 1: genau ein init", f.n_init == 1u && f.n_calls == 1u);

    (void)wifi_step(&w, 10u, &p);
    CHECK("T04 Schritt 2: START -> JOINING", wifi_state(&w) == WIFI_ST_JOINING);
    CHECK("T04 Schritt 2: join_start mit Zugangsdaten", f.n_start == 1u && f.last_cred_ok);

    f.poll_rc = WIFI_JOIN_PENDING;
    (void)wifi_step(&w, 20u, &p);
    (void)wifi_step(&w, 30u, &p);
    CHECK("T04 PENDING bleibt JOINING", wifi_state(&w) == WIFI_ST_JOINING);
    CHECK("T04 PENDING: je Schritt hoechstens ein Aufruf", f.n_calls == 4u);

    f.poll_rc = WIFI_JOIN_OK;
    (void)wifi_step(&w, 40u, &p);
    CHECK("T04 OK -> CONNECTED", wifi_state(&w) == WIFI_ST_CONNECTED);
}

static void t05_fail_backoff_doubling_and_cap(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    uint32_t now = 0u;
    uint32_t expect[] = { 1000u, 2000u, 4000u, 8000u, 16000u, 32000u, 60000u, 60000u };
    uint32_t i;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    set_ok_creds(&w);
    wifi_enable(&w);
    f.poll_rc = WIFI_JOIN_FAIL;
    f.start_rc = 0;

    for (i = 0u; i < sizeof expect / sizeof expect[0]; i++) {
        /* bis zum Join: INIT, START, JOINING, FAIL -> BACKOFF */
        int guard;
        for (guard = 0; guard < 4 && wifi_state(&w) != WIFI_ST_BACKOFF; guard++) {
            now += 1u;
            (void)wifi_step(&w, now, &p);
        }
        CHECK("T05 nach FAIL: BACKOFF", wifi_state(&w) == WIFI_ST_BACKOFF);
        CHECK("T05 Wartezeit verdoppelt, gedeckelt", w.backoff_ms == expect[i]);
        {
            uint32_t calls_before = f.n_calls;
            now = w.t_mark + w.backoff_ms - 1u;
            (void)wifi_step(&w, now, &p);
            CHECK("T05 vor Ablauf: kein Port-Aufruf", f.n_calls == calls_before);
            CHECK("T05 vor Ablauf: BACKOFF", wifi_state(&w) == WIFI_ST_BACKOFF);
            /* Ablauf: BACKOFF -> INIT, danach beginnt der naechste Versuch */
            now = w.t_mark + w.backoff_ms;
            (void)wifi_step(&w, now, &p);
            CHECK("T05 nach Ablauf: INIT", wifi_state(&w) == WIFI_ST_INIT);
        }
    }
    CHECK("T05 errors zaehlt Fehlschlaege", w.errors == (uint32_t)(sizeof expect / sizeof expect[0]));
}

static void t06_join_timeout(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    uint32_t t;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    set_ok_creds(&w);
    wifi_enable(&w);
    f.poll_rc = WIFI_JOIN_PENDING;

    (void)wifi_step(&w, 0u, &p);   /* INIT */
    (void)wifi_step(&w, 0u, &p);   /* START */
    (void)wifi_step(&w, 0u, &p);   /* JOINING, t_mark = 0 */
    for (t = 1u; t < WIFI_JOIN_TIMEOUT_MS; t += 1000u) {
        (void)wifi_step(&w, t, &p);
    }
    CHECK("T06 vor Timeout: noch JOINING", wifi_state(&w) == WIFI_ST_JOINING);
    CHECK("T06 vor Timeout: kein leave", f.n_leave == 0u);
    (void)wifi_step(&w, WIFI_JOIN_TIMEOUT_MS, &p);
    CHECK("T06 Timeout: BACKOFF", wifi_state(&w) == WIFI_ST_BACKOFF);
    CHECK("T06 Timeout: leave genau einmal", f.n_leave == 1u);
}

static void t07_init_fail_backoff(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    set_ok_creds(&w);
    wifi_enable(&w);
    f.init_rc = -1;
    (void)wifi_step(&w, 0u, &p);
    CHECK("T07 init fehlgeschlagen: BACKOFF", wifi_state(&w) == WIFI_ST_BACKOFF);
    CHECK("T07 kein join ohne init", f.n_start == 0u);
}

static void t08_link_loss(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    set_ok_creds(&w);
    wifi_enable(&w);
    f.poll_rc = WIFI_JOIN_OK;
    (void)wifi_step(&w, 0u, &p);
    (void)wifi_step(&w, 1u, &p);
    (void)wifi_step(&w, 2u, &p);
    CHECK("T08 vorbereitung: CONNECTED", wifi_state(&w) == WIFI_ST_CONNECTED);
    f.up = 0;
    (void)wifi_step(&w, 3u, &p);
    CHECK("T08 Verbindung weg: BACKOFF", wifi_state(&w) == WIFI_ST_BACKOFF);
    CHECK("T08 Verbindung weg: genau ein Port-Aufruf in diesem Schritt", f.n_up == 1u);
}

static void t09_disable_leaves_only_when_active(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    set_ok_creds(&w);
    wifi_enable(&w);
    wifi_disable(&w, &p);
    CHECK("T09 aus INIT: kein leave", f.n_leave == 0u);
    CHECK("T09 nach disable: DISABLED", wifi_state(&w) == WIFI_ST_DISABLED);

    wifi_enable(&w);
    f.poll_rc = WIFI_JOIN_OK;
    (void)wifi_step(&w, 0u, &p);
    (void)wifi_step(&w, 1u, &p);
    (void)wifi_step(&w, 2u, &p);
    wifi_disable(&w, &p);
    CHECK("T09 aus CONNECTED: leave genau einmal", f.n_leave == 1u);
    CHECK("T09 DISABLED nach CONNECTED", wifi_state(&w) == WIFI_ST_DISABLED);
    (void)wifi_step(&w, 3u, &p);
    CHECK("T09 DISABLED: keine Aufrufe mehr", f.n_leave == 1u && wifi_state(&w) == WIFI_ST_DISABLED);
}

static void t10_success_resets_backoff(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    set_ok_creds(&w);
    wifi_enable(&w);
    f.poll_rc = WIFI_JOIN_FAIL;
    (void)wifi_step(&w, 0u, &p);
    (void)wifi_step(&w, 1u, &p);
    (void)wifi_step(&w, 2u, &p);
    (void)wifi_step(&w, 3u, &p);
    CHECK("T10 vor Erfolg: erste Wartezeit gesetzt", w.backoff_ms == WIFI_BACKOFF_MIN_MS);
    f.poll_rc = WIFI_JOIN_OK;
    (void)wifi_step(&w, 10000u, &p);
    (void)wifi_step(&w, 10001u, &p);
    (void)wifi_step(&w, 10002u, &p);
    (void)wifi_step(&w, 10003u, &p);
    CHECK("T10 nach Erfolg: CONNECTED", wifi_state(&w) == WIFI_ST_CONNECTED);
    CHECK("T10 nach Erfolg: Wartezeit zurueckgesetzt", w.backoff_ms == 0u && w.errors == 0u);
}

static void t11_missing_port(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    set_ok_creds(&w);
    wifi_enable(&w);
    p.join_poll = NULL;
    (void)wifi_step(&w, 0u, &p);
    CHECK("T11 unvollstaendiger Port: NO_PORT", wifi_state(&w) == WIFI_ST_NO_PORT);
    CHECK("T11 kein Port-Aufruf", f.n_calls == 0u);
    (void)wifi_step(&w, 1u, NULL);
    CHECK("T11 Port NULL: NO_PORT", wifi_state(&w) == WIFI_ST_NO_PORT);
    p = make_port(&f);
    (void)wifi_step(&w, 2u, &p);
    CHECK("T11 Port wieder da: weiter", wifi_state(&w) == WIFI_ST_START || wifi_state(&w) == WIFI_ST_INIT);
}

static void t12_time_wrap(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    uint32_t t0 = 0xFFFFFF00u;
    uint32_t t;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    set_ok_creds(&w);
    wifi_enable(&w);
    f.poll_rc = WIFI_JOIN_PENDING;
    (void)wifi_step(&w, t0, &p);
    (void)wifi_step(&w, t0, &p);
    (void)wifi_step(&w, t0, &p);
    t = t0 + WIFI_JOIN_TIMEOUT_MS;   /* laeuft ueber den Zaehlerueberlauf */
    (void)wifi_step(&w, t, &p);
    CHECK("T12 Timeout auch bei Ueberlauf der Zeit", wifi_state(&w) == WIFI_ST_BACKOFF);
}

static void t13_bounded_calls(void)
{
    wifi_t w; fake_t f; wifi_port_t p;
    uint32_t n;
    wifi_init(&w);
    fake_reset(&f); p = make_port(&f);
    set_ok_creds(&w);
    wifi_enable(&w);
    f.poll_rc = WIFI_JOIN_FAIL;
    for (n = 0u; n < 1000u; n++) {
        uint32_t before = f.n_calls;
        (void)wifi_step(&w, n * 100u, &p);
        if (f.n_calls - before > 1u) {
            CHECK("T13 hoechstens ein Port-Aufruf je Schritt", 0);
            return;
        }
    }
    CHECK("T13 1000 Schritte: hoechstens ein Port-Aufruf je Schritt", 1);
}

static void t14_null_safety(void)
{
    wifi_t w;
    CHECK("T14 wifi_step(NULL) sicher", wifi_step(NULL, 0u, NULL) == WIFI_ST_DISABLED);
    CHECK("T14 wifi_state(NULL) sicher", wifi_state(NULL) == WIFI_ST_DISABLED);
    CHECK("T14 set_credentials(NULL) sicher", wifi_set_credentials(NULL, "a", "bbbbbbbb") == -1);
    wifi_init(&w);
    wifi_disable(&w, NULL);
    CHECK("T14 disable ohne Port sicher", wifi_state(&w) == WIFI_ST_DISABLED);
}

int main(void)
{
    t01_initial_disabled();
    t02_enable_without_credentials();
    t03_credential_validation();
    t04_happy_path_bounded();
    t05_fail_backoff_doubling_and_cap();
    t06_join_timeout();
    t07_init_fail_backoff();
    t08_link_loss();
    t09_disable_leaves_only_when_active();
    t10_success_resets_backoff();
    t11_missing_port();
    t12_time_wrap();
    t13_bounded_calls();
    t14_null_safety();
    printf("ERGEBNIS: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
