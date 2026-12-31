/*
 * app_logic.c - Phase-2 Anwendungslogik, nicht blockierend (app_step). Siehe app_logic.h.
 */
#include "app_logic.h"

/* Abstand a - b mit Vorzeichen, wrap-sicher fuer uint32. */
static int32_t app_dt(uint32_t a, uint32_t b)
{
    return (int32_t)(a - b);
}

static int app_is_sensor(unsigned idx)
{
    return (idx == APP_IDX_HTS) || (idx == APP_IDX_LSM) || (idx == APP_IDX_LIS);
}

void app_init(app_t *a, const app_clock_t *clk)
{
    unsigned i;
    a->clock = *clk;
    a->frame_start_ms = a->clock.now_ms(a->clock.clk);
    a->next_idx = 0u;
    a->frames = 0u;
    a->abort_code = APP_ABORT_NONE;
    a->fault_mask = 0u;
    a->abort_rendered = 0;
    a->log_armed = 0;
    a->last_log_ms = 0u;
    for (i = 0u; i < APP_SLOT_COUNT; ++i) {
        a->slots[i].offset_ms = 0u;
        a->slots[i].budget_ms = APP_SLOT_BUDGET_MS;
        a->slots[i].reserved = 0;
        a->slots[i].run = 0;
        a->slots[i].ctx = 0;
        a->slots[i].ok = 0u;
        a->slots[i].err = 0u;
        a->slots[i].timeout = 0u;
        a->slots[i].skipped = 0u;
        a->slots[i].late = 0u;
        a->slots[i].consec_err = 0u;
    }
}

void app_set_slot(app_t *a, unsigned idx, uint32_t offset_ms, uint32_t budget_ms,
                  int reserved, app_run_fn run, void *ctx)
{
    app_slot_t *s;
    if (idx >= APP_SLOT_COUNT) {
        return;
    }
    s = &a->slots[idx];
    s->offset_ms = offset_ms;
    s->budget_ms = budget_ms;
    s->reserved = reserved;
    s->run = run;
    s->ctx = ctx;
}

void app_raise_abort(app_t *a, uint32_t code, uint32_t fault_mask)
{
    if (a->abort_code == APP_ABORT_NONE) {
        a->abort_code = code;
        a->fault_mask = fault_mask;
    }
}

int app_step(app_t *a)
{
    unsigned idx = a->next_idx;
    app_slot_t *s = &a->slots[idx];
    uint32_t now = a->clock.now_ms(a->clock.clk);
    uint32_t due = a->frame_start_ms + s->offset_ms;
    uint32_t t0;
    uint32_t elapsed;
    int rc;

    if (app_dt(now, due) < 0) {
        return 0;               /* noch nicht faellig */
    }
    if (app_dt(now, due) > 0) {
        s->late++;
    }

    if (s->reserved || s->run == 0) {
        s->skipped++;
    } else if (a->abort_code != APP_ABORT_NONE && (app_is_sensor(idx) || idx == APP_IDX_LPS)) {
        /* Nach dem Abbruch kein Buszugriff mehr auf die Sensoren */
        s->skipped++;
    } else if (a->abort_code != APP_ABORT_NONE && idx == APP_IDX_RENDER && a->abort_rendered) {
        /* Abbruchanzeige nur einmal zeichnen */
        s->skipped++;
    } else {
        t0 = a->clock.now_ms(a->clock.clk);
        rc = s->run(s->ctx);
        elapsed = a->clock.now_ms(a->clock.clk) - t0;

        if (a->abort_code != APP_ABORT_NONE && idx == APP_IDX_RENDER) {
            a->abort_rendered = 1;
        }
        if (elapsed > s->budget_ms) {
            s->timeout++;
            s->err++;
            s->consec_err++;
        } else if (rc != 0) {
            s->err++;
            s->consec_err++;
        } else {
            s->ok++;
            s->consec_err = 0u;
        }

        if (app_is_sensor(idx) && s->consec_err >= APP_ABORT_CONSEC) {
            uint32_t mask = 0u;
            unsigned k;
            for (k = APP_IDX_HTS; k <= APP_IDX_LIS; ++k) {
                if (a->slots[k].consec_err >= APP_ABORT_CONSEC) {
                    mask |= (1u << k);
                }
            }
            app_raise_abort(a, APP_ABORT_BUS, mask);
        }
    }

    a->next_idx++;
    if (a->next_idx >= APP_SLOT_COUNT) {
        a->next_idx = 0u;
        a->frame_start_ms += APP_FRAME_MS;
        a->frames++;
    }
    return 1;
}

int app_abort_log_due(app_t *a)
{
    uint32_t now;
    if (a->abort_code == APP_ABORT_NONE) {
        return 0;
    }
    now = a->clock.now_ms(a->clock.clk);
    if (!a->log_armed || app_dt(now, a->last_log_ms) >= (int32_t)APP_ABORT_LOG_MS) {
        a->log_armed = 1;
        a->last_log_ms = now;
        return 1;
    }
    return 0;
}

int app_abort_bus_stop_due(const app_t *a)
{
    return (a->abort_code != APP_ABORT_NONE) && (a->abort_rendered != 0);
}

int32_t app_accel_mg(int16_t raw)
{
    return ((int32_t)raw * 61) / 1000;
}

int32_t app_mag_mG(int16_t raw)
{
    return ((int32_t)raw * 3) / 2;
}

int app_plaus_temp_ok(int32_t tenths_c)
{
    return (tenths_c >= 0) && (tenths_c <= 500);
}

int app_plaus_hum_ok(int32_t tenths_rh)
{
    return (tenths_rh >= 50) && (tenths_rh <= 950);
}

int app_setup_ok(uint32_t bits)
{
    return bits == 0u;
}

void app_stuck_init(app_stuck_t *s)
{
    unsigned i;
    for (i = 0u; i < 6u; ++i) {
        s->last[i] = 0;
    }
    s->repeats = 0u;
    s->primed = 0;
}

int app_stuck_update(app_stuck_t *s, const int32_t v[6])
{
    unsigned i;
    int same = 1;

    if (!s->primed) {
        for (i = 0u; i < 6u; ++i) {
            s->last[i] = v[i];
        }
        s->primed = 1;
        s->repeats = 0u;
        return 0;
    }
    for (i = 0u; i < 6u; ++i) {
        if (v[i] != s->last[i]) {
            same = 0;
        }
        s->last[i] = v[i];
    }
    if (same) {
        s->repeats++;
    } else {
        s->repeats = 0u;
    }
    return (s->repeats >= APP_STUCK_REPEATS) ? 1 : 0;
}

/* Hilfsfunktionen fuer die Formatierung */
static int app_put_char(char *buf, size_t n, size_t *pos, char c)
{
    if (*pos + 1u >= n) {
        return 0;
    }
    buf[(*pos)++] = c;
    return 1;
}

static int app_put_str(char *buf, size_t n, size_t *pos, const char *s)
{
    while (*s != '\0') {
        if (!app_put_char(buf, n, pos, *s)) {
            return 0;
        }
        ++s;
    }
    return 1;
}

size_t app_fmt_int(int32_t v, char *buf, size_t n)
{
    char tmp[12];
    size_t len = 0u;
    size_t pos = 0u;
    uint32_t u;
    int neg = (v < 0);

    if (n < 2u) {
        if (n > 0u) {
            buf[0] = '\0';
        }
        return 0u;
    }
    u = neg ? ((uint32_t)(-(v + 1)) + 1u) : (uint32_t)v;
    do {
        tmp[len++] = (char)('0' + (u % 10u));
        u /= 10u;
    } while (u != 0u);

    if (neg && !app_put_char(buf, n, &pos, '-')) {
        buf[0] = '\0';
        return 0u;
    }
    while (len > 0u) {
        if (!app_put_char(buf, n, &pos, tmp[--len])) {
            buf[0] = '\0';
            return 0u;
        }
    }
    buf[pos] = '\0';
    return pos;
}

size_t app_fmt_tenths(int32_t v, char *buf, size_t n)
{
    char tmp[12];
    size_t len = 0u;
    size_t pos = 0u;
    uint32_t mag;
    uint32_t ip;
    uint32_t fr;
    int neg = (v < 0);

    if (n < 2u) {
        if (n > 0u) {
            buf[0] = '\0';
        }
        return 0u;
    }
    mag = neg ? ((uint32_t)(-(v + 1)) + 1u) : (uint32_t)v;
    ip = mag / 10u;
    fr = mag % 10u;

    do {
        tmp[len++] = (char)('0' + (ip % 10u));
        ip /= 10u;
    } while (ip != 0u);

    if (neg && !app_put_char(buf, n, &pos, '-')) {
        buf[0] = '\0';
        return 0u;
    }
    while (len > 0u) {
        if (!app_put_char(buf, n, &pos, tmp[--len])) {
            buf[0] = '\0';
            return 0u;
        }
    }
    if (!app_put_char(buf, n, &pos, '.') ||
        !app_put_char(buf, n, &pos, (char)('0' + fr))) {
        buf[0] = '\0';
        return 0u;
    }
    buf[pos] = '\0';
    return pos;
}

size_t app_fmt_hts_line(int32_t tenths_c, int32_t tenths_rh, char *buf, size_t n)
{
    size_t pos = 0u;
    size_t l;

    if (n < 2u) {
        if (n > 0u) {
            buf[0] = '\0';
        }
        return 0u;
    }
    if (!app_put_str(buf, n, &pos, "T ")) {
        goto fail;
    }
    l = app_fmt_tenths(tenths_c, buf + pos, n - pos);
    if (l == 0u) {
        goto fail;
    }
    pos += l;
    if (!app_put_str(buf, n, &pos, "C H ")) {
        goto fail;
    }
    l = app_fmt_tenths(tenths_rh, buf + pos, n - pos);
    if (l == 0u) {
        goto fail;
    }
    pos += l;
    if (!app_put_str(buf, n, &pos, "%")) {
        goto fail;
    }
    buf[pos] = '\0';
    return pos;

fail:
    buf[0] = '\0';
    return 0u;
}

int app_fmt_tag(char *line, size_t n, const char *tag)
{
    size_t len = 0u;
    size_t tl = 0u;
    size_t i;

    while (tag[tl] != '\0') {
        tl++;
    }
    while (len < n && line[len] != '\0') {
        len++;
    }
    if (tl == 0u || len + 1u + tl + 1u > n) {
        return 0;
    }
    while (len < n - 1u - tl) {
        line[len++] = ' ';
    }
    for (i = 0u; i <= tl; ++i) {
        line[len + i] = tag[i];
    }
    return 1;
}

size_t app_fmt_abort_lines(const app_t *a, char *l0, size_t n0, char *l1, size_t n1)
{
    size_t pos = 0u;
    size_t l;
    static const char *names[3] = { "HTS", "LSM", "LIS" };
    unsigned k;

    if (n0 < 2u || n1 < 2u) {
        if (n0 > 0u) { l0[0] = '\0'; }
        if (n1 > 0u) { l1[0] = '\0'; }
        return 0u;
    }
    /* Zeile 0: "ABBRUCH E<code>" */
    if (!app_put_str(l0, n0, &pos, "ABBRUCH E")) {
        goto fail;
    }
    l = app_fmt_int((int32_t)a->abort_code, l0 + pos, n0 - pos);
    if (l == 0u) {
        goto fail;
    }
    l0[pos + l] = '\0';

    /* Zeile 1: betroffene Sensoren, oder "-" ohne Sensorbezug */
    pos = 0u;
    if (a->fault_mask == 0u) {
        if (!app_put_str(l1, n1, &pos, "-")) {
            goto fail;
        }
    } else {
        for (k = 0u; k < 3u; ++k) {
            if ((a->fault_mask & (1u << k)) != 0u) {
                if (pos != 0u && !app_put_char(l1, n1, &pos, ' ')) {
                    goto fail;
                }
                if (!app_put_str(l1, n1, &pos, names[k])) {
                    goto fail;
                }
            }
        }
    }
    l1[pos] = '\0';
    return pos;

fail:
    l0[0] = '\0';
    l1[0] = '\0';
    return 0u;
}
