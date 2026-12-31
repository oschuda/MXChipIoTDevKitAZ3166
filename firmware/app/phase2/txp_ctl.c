/* txp_ctl.c - siehe txp_ctl.h */
#include <string.h>
#include "txp_ctl.h"

void txp_begin(txp_ctl_t *t, uint8_t cap, int mqtt, int modbus)
{
    memset(t, 0, sizeof *t);
    t->cap = t->target = t->lkg = cap;
    t->mqtt = mqtt != 0;
    t->modbus = modbus != 0;
    t->fresh = 1u;
}

static int is_blocked(const txp_ctl_t *t, uint32_t id)
{
    uint32_t i;

    for (i = 0u; i < TXP_BLOCKED; i++) {
        if (t->blocked[i] == id) {
            return 1;
        }
    }
    return 0;
}

static void block(txp_ctl_t *t)
{
    if (t->id != 0u && !is_blocked(t, t->id)) {
        t->blocked[t->next] = t->id;
        t->next = (uint8_t)((t->next + 1u) % TXP_BLOCKED);
    }
}

static txp_rc_t refuse(txp_ctl_t *t, txp_rc_t rc)
{
    t->reason = (uint8_t)rc;
    t->rejected++;
    t->rev++;
    return rc;
}

txp_rc_t txp_request(txp_ctl_t *t, uint32_t uptime_s, uint32_t id, int32_t qdbm)
{
    if (id == 0u) {
        return refuse(t, TXP_BAD);
    }
    if (is_blocked(t, id)) {
        return refuse(t, TXP_BLOCKED_ID);
    }
    if (id == t->id) {                        /* Wiederholung: kein neues Fenster */
        return qdbm == (int32_t)t->requested ? TXP_OK : refuse(t, TXP_BAD);
    }
    if (qdbm < TXP_MIN_QDBM || qdbm > (int32_t)t->cap) {
        return refuse(t, TXP_RANGE);
    }
    if (uptime_s < TXP_LOCK_S) {
        return refuse(t, TXP_LOCKED);
    }
    if (t->state == TXP_PROBING || t->state == TXP_RECOVERING) {
        return refuse(t, TXP_BUSY);
    }
    block(t);                                 /* die bisherige Nummer ist abgeloest */
    t->id = id;
    t->requested = t->target = (uint8_t)qdbm;
    t->state = TXP_PROBING;
    t->reason = TXP_OK;
    t->fresh = 1u;
    t->rev++;
    return TXP_OK;
}

/* Zahl ohne fuehrende Null, hoechstens 32 Bit. 0 = keine Zahl, sonst Laenge */
static uint32_t digits(const uint8_t *p, uint32_t len, uint32_t *v)
{
    uint32_t n = 0u, d;

    for (*v = 0u; n < len && p[n] >= '0' && p[n] <= '9'; n++) {
        d = (uint32_t)(p[n] - '0');
        if ((n != 0u && *v == 0u) || *v > (0xFFFFFFFFu - d) / 10u) {
            return 0u;
        }
        *v = *v * 10u + d;
    }
    return n;
}

static uint32_t skip(const uint8_t *p, uint32_t len, uint32_t at)
{
    while (at < len && p[at] == ' ') {
        at++;
    }
    return at;
}

static int parse(const uint8_t *p, uint32_t len, uint32_t v[2])
{
    static const char *const key[2] = { "\"request_id\"", "\"target_qdbm\"" };
    uint32_t at = 0u, got = 0u, i, k, n;

    for (i = 0u; i < 2u; i++) {
        at = skip(p, len, at);
        if (at >= len || p[at] != (i == 0u ? '{' : ',')) {
            return 0;
        }
        at = skip(p, len, at + 1u);
        for (k = 0u; k < 2u; k++) {
            n = (uint32_t)strlen(key[k]);
            if (len - at >= n && memcmp(p + at, key[k], n) == 0) {
                break;
            }
        }
        if (k == 2u || (got & 1u << k) != 0u) {
            return 0;
        }
        got |= 1u << k;
        at = skip(p, len, at + n);
        if (at >= len || p[at] != ':') {
            return 0;
        }
        at = skip(p, len, at + 1u);
        n = digits(p + at, len - at, &v[k]);
        if (n == 0u) {
            return 0;
        }
        at += n;
    }
    at = skip(p, len, at);
    return at < len && p[at] == '}' && skip(p, len, at + 1u) == len;
}

txp_rc_t txp_mqtt(txp_ctl_t *t, uint32_t uptime_s, const uint8_t *data, uint32_t len)
{
    uint32_t v[2];

    if (!parse(data, len, v)) {
        return refuse(t, TXP_BAD);
    }
    return txp_request(t, uptime_s, v[0], v[1] > 255u ? 255 : (int32_t)v[1]);
}

static void back(txp_ctl_t *t, txp_rc_t why)
{
    block(t);
    t->target = t->lkg;
    t->state = TXP_RECOVERING;
    t->reason = (uint8_t)why;
    t->rollbacks++;
    t->rev++;
}

uint8_t txp_step(txp_ctl_t *t, uint32_t now, const txp_in_t *in)
{
    if (t->fresh) {
        t->fresh = 0u;
        t->t0 = t->t_ack = t->t_ok = now;
        t->seen = in->acks;
        t->n = 0u;
    }
    if (in->read != t->read) {
        t->read = in->read;
        t->rev++;
    }
    if (in->acks != t->seen) {
        t->n += in->acks - t->seen;
        t->seen = in->acks;
        t->t_ack = t->t_ok = now;
    }
    if (in->ok) {
        t->t_ok = now;
    }
    if (t->state == TXP_PROBING) {
        if (!in->link) {
            back(t, TXP_LINK);
        } else if (in->drv < 0) {
            back(t, TXP_DRIVER);
        } else if (now - t->t_ack >= TXP_SILENCE_MS) {
            back(t, TXP_NO_ACK);
        } else if (now - t->t0 >= TXP_WINDOW_MS) {
            if (in->drv != 0 || t->n < TXP_ACKS) {
                back(t, in->drv != 0 ? TXP_DRIVER : TXP_NO_ACK);
            } else {
                t->lkg = t->target;
                t->state = t->target == t->cap ? TXP_IDLE : TXP_COMMITTED;
                t->reason = TXP_OK;           /* eine Ablehnung im Fenster betrifft nicht diesen Wert */
                t->rev++;
            }
        }
    } else if (t->target != t->cap && now - t->t_ok >= TXP_FALLBACK_MS) {
        t->lkg = t->cap;                      /* auch der bestaetigte Wert bringt keine Verbindung mehr */
        back(t, TXP_OUTAGE);
    } else if (t->state == TXP_RECOVERING && in->drv <= 0) {
        if (in->drv < 0 && t->target != t->cap) {
            t->target = t->lkg = t->cap;
        } else {
            t->state = t->target == t->cap ? TXP_IDLE : TXP_COMMITTED;
        }
        t->rev++;
    }
    return t->target;
}

const char *txp_state_name(uint32_t s)
{
    static const char *const n[] = { "idle", "probing", "committed", "recovering" };

    return s < sizeof n / sizeof n[0] ? n[s] : "?";
}

const char *txp_reason_name(uint32_t r)
{
    static const char *const n[] = { "none", "invalid", "range", "busy", "id_blocked", "locked", "no_ack", "link_lost", "driver", "outage" };

    return r < sizeof n / sizeof n[0] ? n[r] : "?";
}

static uint32_t put(char *o, uint32_t n, const char *s)
{
    uint32_t l = (uint32_t)strlen(s);

    memcpy(o + n, s, l + 1u);
    return n + l;
}

/* ,"name":Zahl. none = 1: null statt 0 */
static uint32_t num(char *o, uint32_t n, const char *name, uint32_t v, int none)
{
    char     b[11];
    uint32_t i = 10u;

    n = put(o, n, ",\"");
    n = put(o, n, name);
    n = put(o, n, "\":");
    if (none && v == 0u) {
        return put(o, n, "null");
    }
    b[i] = '\0';
    do {
        b[--i] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v != 0u);
    return put(o, n, b + i);
}

uint32_t txp_text(const txp_ctl_t *t, char out[TXP_TEXT_MAX])
{
    uint32_t n = put(out, 0u, "{\"state\":\"");

    n = put(out, n, txp_state_name(t->state));
    n = put(out, n, "\",\"reason\":\"");
    n = put(out, n, txp_reason_name(t->reason));
    n = put(out, n, "\"");
    n = num(out, n, "request_id", t->id, 1);
    n = num(out, n, "requested_qdbm", t->requested, 1);
    n = num(out, n, "effective_cap_qdbm", t->target, 0);
    n = num(out, n, "driver_limit_qdbm", t->read, 1);
    n = num(out, n, "lkg_cap_qdbm", t->lkg, 0);
    n = num(out, n, "max_qdbm", t->cap, 0);
    n = num(out, n, "rejected", t->rejected, 0);
    n = num(out, n, "rollbacks", t->rollbacks, 0);
    return put(out, n, "}");
}
