/* mgas.c - Grove Multichannel Gas Sensor V2, siehe mgas.h. Zustandsautomat ohne Warten. */
#include "mgas.h"

static const uint8_t kCmd[MGAS_CH] = { 0x01u, 0x03u, 0x05u, 0x07u };

static int due(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

void mgas_init(mgas_t *m, const mgas_io_t *io)
{
    uint32_t i;

    m->io = *io;
    m->st = MGAS_OFF;
    m->t_due = m->t_meas = m->t_on = 0u;
    for (i = 0u; i < MGAS_CH; i++) {
        m->raw[i] = m->cur[i] = 0u;
    }
    m->ch = 0u;
    m->fresh = 0u;
    m->fails = 0u;
    m->rounds = 0u;
    m->errors = 0u;
}

void mgas_enable(mgas_t *m, int on, uint32_t now_ms)
{
    if (!on) {
        m->st = MGAS_OFF;
        m->fresh = 0u;
        return;
    }
    if (m->st == MGAS_OFF) {
        m->st = MGAS_SEARCH;
        m->t_due = now_ms;
        m->fails = 0u;
        m->fresh = 0u;
    }
}

static void fail(mgas_t *m, uint32_t now)
{
    m->errors++;
    m->fresh = 0u;
    if (++m->fails >= MGAS_FAIL_MAX) {
        m->st = MGAS_ABSENT;
        m->t_due = now + MGAS_RETRY_MS;
    } else {
        m->st = MGAS_IDLE;
        m->t_meas = now + MGAS_PERIOD_MS;
    }
}

static uint32_t le32(const uint8_t *b)
{
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

int mgas_step(mgas_t *m, uint32_t now)
{
    uint8_t b[4];

    switch (m->st) {
    case MGAS_SEARCH:
        if (!due(now, m->t_due)) return 0;
        b[0] = MGAS_CMD_HEAT_ON;
        if (m->io.write(m->io.ctx, MGAS_ADDR, b, 1u) != 0) {
            m->errors++;
            m->st = MGAS_ABSENT;
            m->t_due = now + MGAS_RETRY_MS;
            return 0;
        }
        m->t_on = now;
        m->fails = 0u;
        m->st = MGAS_IDLE;
        m->t_meas = now + MGAS_PERIOD_MS;
        return 0;
    case MGAS_ABSENT:
        if (due(now, m->t_due)) {
            m->st = MGAS_SEARCH;
            m->t_due = now;
        }
        return 0;
    case MGAS_IDLE:
        if (!due(now, m->t_meas)) return 0;
        m->ch = 0u;
        b[0] = kCmd[0];
        if (m->io.write(m->io.ctx, MGAS_ADDR, b, 1u) != 0) {
            fail(m, now);
            return 0;
        }
        m->st = MGAS_WAIT_READ;
        m->t_due = now + MGAS_WAIT_MS;
        return 0;
    case MGAS_WAIT_READ: {
        uint32_t v;

        if (!due(now, m->t_due)) return 0;
        if (m->io.read(m->io.ctx, MGAS_ADDR, b, 4u) != 0 || (v = le32(b)) > MGAS_RAW_MAX) {
            fail(m, now);
            return 0;
        }
        m->cur[m->ch] = v;
        if (++m->ch < MGAS_CH) {
            b[0] = kCmd[m->ch];
            if (m->io.write(m->io.ctx, MGAS_ADDR, b, 1u) != 0) {
                fail(m, now);
                return 0;
            }
            m->t_due = now + MGAS_WAIT_MS;
            return 0;
        }
        {
            uint32_t i;

            for (i = 0u; i < MGAS_CH; i++) {
                m->raw[i] = m->cur[i];
            }
        }
        m->fails = 0u;                    /* nur eine vollstaendige Runde loescht die Fehlerzaehlung */
        m->rounds++;
        m->st = MGAS_IDLE;
        m->t_meas = now + MGAS_PERIOD_MS;
        m->fresh = due(now, m->t_on + MGAS_WARMUP_MS) ? 1u : 0u;
        return m->fresh;
    }
    default:
        return 0;
    }
}

int mgas_ready(const mgas_t *m) { return m->fresh != 0u; }

const char *mgas_state_name(const mgas_t *m)
{
    switch (m->st) {
    case MGAS_OFF:       return "aus";
    case MGAS_SEARCH:    return "suche";
    case MGAS_IDLE:      return m->fresh ? "ok" : "heizt";
    case MGAS_WAIT_READ: return m->fresh ? "ok" : "heizt";
    default:             return "fehlt";
    }
}
