/*
 * wifi_step.c - Nicht blockierender WLAN-Zustandsautomat (C99).
 * Siehe wifi_step.h. Keine Zeiger auf Hardware, kein Logging, keine Geheimnisse im Code.
 */
#include <stddef.h>
#include <string.h>
#include "wifi_step.h"

/* Laenge bis zum Nullbyte, hoechstens max+1 gezaehlt. Ergebnis > max bedeutet zu lang. */
static size_t bounded_len(const char *s, size_t max)
{
    size_t n = 0u;
    while (n <= max && s[n] != '\0') {
        n++;
    }
    return n;
}

static int port_complete(const wifi_port_t *p)
{
    return p != NULL && p->init != NULL && p->join_start != NULL &&
           p->join_poll != NULL && p->is_up != NULL && p->leave != NULL;
}

/* Naechste Wartezeit: 1 s, dann verdoppelt, gedeckelt bei 60 s. */
static void enter_backoff(wifi_t *w, uint32_t now_ms)
{
    if (w->backoff_ms == 0u) {
        w->backoff_ms = WIFI_BACKOFF_MIN_MS;
    } else if (w->backoff_ms < WIFI_BACKOFF_MAX_MS / 2u) {
        w->backoff_ms *= 2u;
    } else {
        w->backoff_ms = WIFI_BACKOFF_MAX_MS;
    }
    w->errors++;
    w->t_mark = now_ms;
    w->state = WIFI_ST_BACKOFF;
}

void wifi_init(wifi_t *w)
{
    if (w == NULL) {
        return;
    }
    memset(w, 0, sizeof *w);
    w->state = WIFI_ST_DISABLED;
}

int wifi_set_credentials(wifi_t *w, const char *ssid, const char *psk)
{
    size_t ls;
    size_t lp;

    if (w == NULL || ssid == NULL || psk == NULL) {
        return -1;
    }
    ls = bounded_len(ssid, WIFI_SSID_MAX);
    lp = bounded_len(psk, WIFI_PSK_MAX);
    if (ls < 1u || ls > WIFI_SSID_MAX) {
        return -1;
    }
    if (lp < WIFI_PSK_MIN || lp > WIFI_PSK_MAX) {
        return -1;
    }
    memcpy(w->cred.ssid, ssid, ls);
    w->cred.ssid[ls] = '\0';
    memcpy(w->cred.psk, psk, lp);
    w->cred.psk[lp] = '\0';
    w->has_cred = 1u;
    return 0;
}

void wifi_enable(wifi_t *w)
{
    if (w != NULL && w->state == WIFI_ST_DISABLED) {
        w->state = WIFI_ST_INIT;
        w->errors = 0u;
        w->backoff_ms = 0u;
    }
}

void wifi_disable(wifi_t *w, const wifi_port_t *p)
{
    if (w == NULL) {
        return;
    }
    if ((w->state == WIFI_ST_JOINING || w->state == WIFI_ST_CONNECTED) &&
        p != NULL && p->leave != NULL) {
        p->leave(p->ctx);
    }
    w->state = WIFI_ST_DISABLED;
    w->errors = 0u;
    w->backoff_ms = 0u;
}

wifi_state_t wifi_step(wifi_t *w, uint32_t now_ms, const wifi_port_t *p)
{
    if (w == NULL) {
        return WIFI_ST_DISABLED;
    }
    if (w->state == WIFI_ST_DISABLED) {
        return w->state;
    }
    if (!port_complete(p)) {
        w->state = WIFI_ST_NO_PORT;
        return w->state;
    }

    /* Hoechstens ein Port-Aufruf pro Schritt. */
    switch (w->state) {
    case WIFI_ST_NO_CRED:
    case WIFI_ST_NO_PORT:
        w->state = w->has_cred ? WIFI_ST_INIT : WIFI_ST_NO_CRED;
        break;

    case WIFI_ST_INIT:
        if (!w->has_cred) {
            w->state = WIFI_ST_NO_CRED;
        } else if (p->init(p->ctx) == 0) {
            w->state = WIFI_ST_START;
        } else {
            enter_backoff(w, now_ms);
        }
        break;

    case WIFI_ST_START:
        if (!w->has_cred) {
            w->state = WIFI_ST_NO_CRED;
        } else if (p->join_start(p->ctx, &w->cred) == 0) {
            w->state = WIFI_ST_JOINING;
            w->t_mark = now_ms;
        } else {
            enter_backoff(w, now_ms);
        }
        break;

    case WIFI_ST_JOINING:
        if ((uint32_t)(now_ms - w->t_mark) >= WIFI_JOIN_TIMEOUT_MS) {
            p->leave(p->ctx);
            enter_backoff(w, now_ms);
        } else {
            int rc = p->join_poll(p->ctx);
            if (rc == WIFI_JOIN_OK) {
                w->state = WIFI_ST_CONNECTED;
                w->backoff_ms = 0u;
                w->errors = 0u;
            } else if (rc == WIFI_JOIN_FAIL) {
                enter_backoff(w, now_ms);
            }
            /* WIFI_JOIN_PENDING: nichts tun, naechster Schritt fragt wieder ab. */
        }
        break;

    case WIFI_ST_CONNECTED:
        if (p->is_up(p->ctx) == 0) {
            enter_backoff(w, now_ms);
        }
        break;

    case WIFI_ST_BACKOFF:
        if ((uint32_t)(now_ms - w->t_mark) >= w->backoff_ms) {
            w->state = WIFI_ST_INIT;
        }
        break;

    default:
        w->state = WIFI_ST_DISABLED;
        break;
    }
    return w->state;
}

wifi_state_t wifi_state(const wifi_t *w)
{
    return (w == NULL) ? WIFI_ST_DISABLED : w->state;
}
