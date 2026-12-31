/* test_txp_ctl.c - Sendeleistung aus der Ferne (firmware/app/phase2/txp_ctl.c): Annahme, Prueffenster, Rueckfall. Kein Board. */
#include <stdio.h>
#include <string.h>
#include "txp_ctl.h"

static int g_fail, g_pass;
#define CHECK(c) do { if (c) g_pass++; else { if (g_fail++ < 40) printf("FAIL %s (Zeile %d)\n", #c, __LINE__); } } while (0)

static txp_ctl_t g_t;
static txp_in_t  g_in;
static uint32_t  g_now, g_run, g_ack_every;            /* 0 = keine Quittungen */

static void run(uint32_t ms)
{
    uint32_t end = g_now + ms;

    while (g_now != end) {
        g_now += 100u;
        g_run += 100u;                          /* eigener Zaehler: g_now laeuft ueber */
        if (g_ack_every != 0u && g_run % g_ack_every == 0u) g_in.acks++;
        (void)txp_step(&g_t, g_now, &g_in);
        g_in.read = g_in.drv == 0 ? g_t.target : g_in.read;
    }
}
static void fresh(uint32_t now)
{
    memset(&g_in, 0, sizeof g_in);
    g_in.link = g_in.ok = 1u;
    g_in.read = 54u;
    g_in.acks = 0xFFFFFFF0u;                    /* Zaehler laeuft im Test ueber */
    g_now = now;
    g_ack_every = 10000u;
    txp_begin(&g_t, 54u, 1, 1);
    run(1000);
}
static txp_rc_t req(uint32_t id, int32_t q) { return txp_request(&g_t, 100u, id, q); }
static int is(txp_state_t s, txp_rc_t r, uint32_t target, uint32_t lkg) { return g_t.state == s && g_t.reason == r && g_t.target == target && g_t.lkg == lkg; }

static void accept(void)
{
    uint32_t i;

    fresh(4294900000u);                         /* Millisekundenzeit laeuft im Fenster ueber */
    CHECK(is(TXP_IDLE, TXP_OK, 54u, 54u) && g_t.id == 0u);
    CHECK(req(0u, 40) == TXP_BAD && req(1u, 3) == TXP_RANGE && req(1u, 0) == TXP_RANGE && req(1u, -8) == TXP_RANGE && req(1u, 55) == TXP_RANGE && req(1u, 32767) == TXP_RANGE);
    CHECK(txp_request(&g_t, TXP_LOCK_S - 1u, 1u, 40) == TXP_LOCKED && g_t.rejected == 7u && is(TXP_IDLE, TXP_LOCKED, 54u, 54u) && g_t.id == 0u);
    CHECK(txp_request(&g_t, TXP_LOCK_S, 1u, 40) == TXP_OK && is(TXP_PROBING, TXP_OK, 40u, 54u) && g_t.id == 1u && g_t.requested == 40u);
    for (i = 0; i < 110u; i++) {                /* zyklischer Schreiber: genau ein Fenster */
        run(1000);
        CHECK(req(1u, 40) == TXP_OK && g_t.state == TXP_PROBING);
    }
    CHECK(req(1u, 41) == TXP_BAD && req(2u, 30) == TXP_BUSY && g_t.target == 40u && g_t.state == TXP_PROBING);
    run(9000);  CHECK(g_t.state == TXP_PROBING);
    run(1100);  CHECK(is(TXP_COMMITTED, TXP_OK, 40u, 40u) && g_t.rollbacks == 0u && g_t.rejected == 9u);      /* die Ablehnungen im Fenster bleiben nicht stehen */
    CHECK(req(1u, 40) == TXP_OK && g_t.state == TXP_COMMITTED);
    CHECK(req(2u, 44) == TXP_OK && g_t.state == TXP_PROBING && g_t.lkg == 40u);        /* wieder herauf, hoechstens bis zur Grenze */
    run(121000);
    CHECK(is(TXP_COMMITTED, TXP_OK, 44u, 44u));
    CHECK(req(1u, 40) == TXP_BLOCKED_ID && g_t.target == 44u && g_t.state == TXP_COMMITTED);      /* abgeloeste Nummer */
    CHECK(req(3u, 54) == TXP_OK);
    run(121000);
    CHECK(is(TXP_IDLE, TXP_OK, 54u, 54u));
    for (i = 4u; i < 4u + TXP_BLOCKED + 1u; i++) { CHECK(req(i, 20) == TXP_OK); run(121000); }
    CHECK(req(4u, 20) == TXP_BLOCKED_ID && req(11u, 20) == TXP_BLOCKED_ID && req(1u, 20) == TXP_OK);     /* die Liste hat acht Plaetze */
}

static void rollback(void)
{
    fresh(5000u);                               /* keine Quittung */
    CHECK(req(7u, 8) == TXP_OK);
    g_ack_every = 0u;
    run(45000);  CHECK(g_t.state == TXP_PROBING);
    run(200);    CHECK(g_t.target == 54u && g_t.reason == TXP_NO_ACK && g_t.rollbacks == 1u && g_t.requested == 8u);
    run(200);    CHECK(is(TXP_IDLE, TXP_NO_ACK, 54u, 54u));
    CHECK(req(7u, 8) == TXP_BLOCKED_ID && req(7u, 20) == TXP_BLOCKED_ID && g_t.target == 54u);

    fresh(5000u);                               /* WLAN weg: sofort auf den zuletzt bestaetigten Wert, nicht auf die Grenze */
    CHECK(req(1u, 40) == TXP_OK); run(121000); CHECK(g_t.lkg == 40u);
    CHECK(req(2u, 6) == TXP_OK); run(30000);
    g_in.link = g_in.ok = 0u; g_in.drv = 1;     /* der Chip bekommt den alten Wert erst vor dem naechsten Verbinden */
    run(100);    CHECK(is(TXP_RECOVERING, TXP_LINK, 40u, 40u) && req(3u, 30) == TXP_BUSY && req(1u, 40) == TXP_BLOCKED_ID && req(2u, 6) == TXP_BLOCKED_ID);
    run(20000);  CHECK(g_t.state == TXP_RECOVERING);
    g_in.drv = 0; run(100); CHECK(g_t.state == TXP_COMMITTED && g_t.target == 40u);
    g_in.link = g_in.ok = 1u; run(1000); CHECK(req(3u, 30) == TXP_OK);

    fresh(5000u);                               /* Chip nimmt den Wert nicht an */
    CHECK(req(1u, 40) == TXP_OK); g_in.drv = -1; run(100);
    CHECK(g_t.target == 54u && g_t.reason == TXP_DRIVER && g_t.state == TXP_RECOVERING);
    run(100);    CHECK(g_t.state == TXP_IDLE);  /* auch wenn er die Grenze selbst ablehnt: keine Schleife */

    fresh(5000u);                               /* Chip antwortet das ganze Fenster nicht */
    CHECK(req(1u, 40) == TXP_OK); g_in.drv = 1; run(121000);
    CHECK(g_t.reason == TXP_DRIVER && g_t.rollbacks == 1u && g_t.target == 54u);

    fresh(5000u);                               /* zu wenige Quittungen */
    CHECK(req(1u, 40) == TXP_OK); g_ack_every = 0u;
    run(40000); g_in.acks++; run(40000); g_in.acks++; run(39000);
    CHECK(g_t.state == TXP_PROBING);
    run(1200);   CHECK(g_t.target == 54u && g_t.reason == TXP_NO_ACK);

    fresh(5000u);                               /* der bestaetigte Wert wird vom Chip beim Rueckfall abgelehnt: Grenze */
    CHECK(req(1u, 40) == TXP_OK); run(121000);
    CHECK(req(2u, 6) == TXP_OK); g_in.drv = -1; run(200);
    CHECK(g_t.target == 54u && g_t.lkg == 54u);
    g_in.drv = 0; run(200); CHECK(g_t.state == TXP_IDLE);
}

static void outage(void)
{
    fresh(5000u);
    CHECK(req(1u, 40) == TXP_OK); run(121000);
    g_in.link = g_in.ok = 0u; g_ack_every = 0u;
    run(299000); CHECK(is(TXP_COMMITTED, TXP_OK, 40u, 40u));            /* Router-Neustart: der Wert bleibt */
    g_in.link = g_in.ok = 1u; run(1000);
    g_in.ok = 0u; run(290000); g_in.acks++; run(290000);                 /* Broker weg, aber Modbus wird bestaetigt */
    CHECK(g_t.state == TXP_COMMITTED);
    run(11000);  CHECK(is(TXP_IDLE, TXP_OUTAGE, 54u, 54u) && g_t.rollbacks == 1u && req(1u, 40) == TXP_BLOCKED_ID);
    run(400000); CHECK(g_t.rollbacks == 1u && g_t.state == TXP_IDLE);    /* auf der Grenze gibt es nichts mehr zurueckzunehmen */

    fresh(5000u);                               /* Rueckfall auf lkg hilft nicht: nach fuenf Minuten die Grenze */
    CHECK(req(1u, 40) == TXP_OK); run(121000);
    CHECK(req(2u, 6) == TXP_OK); run(1000);
    g_in.link = g_in.ok = 0u; g_in.drv = 1; g_ack_every = 0u;
    run(299000); CHECK(g_t.target == 40u && g_t.state == TXP_RECOVERING);
    run(2000);   CHECK(g_t.target == 54u && g_t.lkg == 54u && g_t.rollbacks == 2u);
}

static txp_rc_t mq(const char *s) { return txp_mqtt(&g_t, 100u, (const uint8_t *)s, (uint32_t)strlen(s)); }

static void json(void)
{
    static const char *const bad[] = { "", "{", "{}", "40", "{\"request_id\":1}", "{\"request_id\":1,\"target_qdbm\":40", "{\"request_id\":1,\"target_qdbm\":40}x",
        "{\"request_id\":1,\"request_id\":2}", "{\"request_id\":1,\"target_qdbm\":4.0}", "{\"request_id\":1,\"target_qdbm\":-4}", "{\"request_id\":01,\"target_qdbm\":40}",
        "{\"request_id\":4294967296,\"target_qdbm\":40}", "{\"request_id\":1,\"target_qdbm\":40,\"x\":1}", "{\"request_id\":\"1\",\"target_qdbm\":40}",
        "{\"request_id\":,\"target_qdbm\":40}", "{\"request_id\" 1,\"target_qdbm\":40}", "[\"request_id\":1,\"target_qdbm\":40]", "{\"request_id\":1 \"target_qdbm\":40}" };
    const char *ok = "{\"request_id\":1,\"target_qdbm\":40}";
    char        o[TXP_TEXT_MAX];
    uint8_t     q[64];
    uint32_t    i, k, n, rnd = 4711u;

    fresh(5000u);
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) CHECK(mq(bad[i]) == TXP_BAD && g_t.state == TXP_IDLE);
    CHECK(g_t.rejected == sizeof bad / sizeof bad[0]);
    CHECK(mq("{\"request_id\":0,\"target_qdbm\":40}") == TXP_BAD && mq("{\"request_id\":1,\"target_qdbm\":296}") == TXP_RANGE);     /* 296 = 256 + 40 */
    CHECK(mq(" { \"target_qdbm\" : 40 , \"request_id\" : 4294967295 } ") == TXP_OK && g_t.id == 0xFFFFFFFFu && g_t.target == 40u);
    n = txp_text(&g_t, o);
    CHECK(n == strlen(o) && strcmp(o, "{\"state\":\"probing\",\"reason\":\"none\",\"request_id\":4294967295,\"requested_qdbm\":40,\"effective_cap_qdbm\":40,"
                 "\"driver_limit_qdbm\":54,\"lkg_cap_qdbm\":54,\"max_qdbm\":54,\"rejected\":20,\"rollbacks\":0}") == 0);
    fresh(5000u); g_t.read = 0u;
    (void)txp_text(&g_t, o);
    CHECK(strstr(o, "\"request_id\":null,\"requested_qdbm\":null,\"effective_cap_qdbm\":54,\"driver_limit_qdbm\":null") != NULL);
    g_t.state = TXP_RECOVERING; g_t.reason = TXP_BLOCKED_ID; g_t.id = g_t.rejected = g_t.rollbacks = 0xFFFFFFFFu;      /* laengster Text */
    g_t.cap = g_t.target = g_t.lkg = g_t.read = g_t.requested = 255u;
    CHECK(txp_text(&g_t, o) + 1u <= TXP_TEXT_MAX);
    for (i = 0; i < 200000u; i++) {                                     /* ein bis drei Byte verfaelscht oder gekuerzt: nie ueber der Grenze */
        n = (uint32_t)strlen(ok);
        memcpy(q, ok, n);
        for (k = 0; k <= i % 3u; k++) { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; q[(rnd >> 8) % n] = (uint8_t)(rnd >> 20); }
        fresh(5000u);
        (void)txp_mqtt(&g_t, 100u, q, i % 5u ? n : rnd % (n + 1u));
        if (g_t.target > 54u || g_t.target < 4u) { CHECK(0); break; }
    }
    CHECK(strcmp(txp_state_name(4u), "?") == 0 && strcmp(txp_reason_name(10u), "?") == 0 && strcmp(txp_reason_name(TXP_OUTAGE), "outage") == 0 && strcmp(txp_state_name(TXP_RECOVERING), "recovering") == 0);
}

int main(void)
{
    accept();
    rollback();
    outage();
    json();
    printf("test_txp_ctl: %d Pruefungen, %d Fehler\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
