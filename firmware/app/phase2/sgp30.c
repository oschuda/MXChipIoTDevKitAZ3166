/* sgp30.c - siehe sgp30.h */
#include <string.h>
#include "sgp30.h"

#define CMD_INIT   0x2003u
#define CMD_MEASURE 0x2008u
#define CMD_SET_HUM 0x2061u
#define CMD_SERIAL  0x3682u

/* Saettigungsfeuchte in 1/256 g/m3 bei 0 bis 51 Grad C (Magnus: 216,7 * 6,112 * exp(17,62 T / (243,12 + T)) / (273,15 + T)) */
static const uint16_t kSat[52] = {
     1241u,  1329u,  1423u,  1522u,  1627u,  1739u,  1857u,  1982u,
     2114u,  2254u,  2402u,  2558u,  2724u,  2898u,  3082u,  3276u,
     3481u,  3696u,  3923u,  4163u,  4414u,  4679u,  4957u,  5250u,
     5557u,  5880u,  6219u,  6574u,  6947u,  7338u,  7748u,  8177u,
     8626u,  9097u,  9589u, 10105u, 10643u, 11206u, 11795u, 12410u,
    13052u, 13722u, 14421u, 15150u, 15911u, 16704u, 17530u, 18391u,
    19288u, 20221u, 21193u, 22204u
};

uint8_t sgp30_crc8(const uint8_t *p, size_t len)
{
    uint8_t crc = 0xFFu;
    size_t  i;
    int     b;

    for (i = 0u; i < len; i++) {
        crc ^= p[i];
        for (b = 0; b < 8; b++) {
            crc = (uint8_t)((crc & 0x80u) != 0u ? ((uint32_t)crc << 1) ^ 0x31u : (uint32_t)crc << 1);
        }
    }
    return crc;
}

uint16_t sgp30_abs_humidity(int32_t temp_tenth_c, uint32_t hum_tenth_pct)
{
    uint32_t t, i, f, sat, ah;

    if (temp_tenth_c < 0) {
        temp_tenth_c = 0;
    } else if (temp_tenth_c > 500) {
        temp_tenth_c = 500;
    }
    if (hum_tenth_pct > 1000u) {
        hum_tenth_pct = 1000u;
    }
    t = (uint32_t)temp_tenth_c;
    i = t / 10u;
    f = t % 10u;
    sat = (uint32_t)kSat[i] + ((uint32_t)kSat[i + 1u] - (uint32_t)kSat[i]) * f / 10u;
    ah = sat * hum_tenth_pct / 1000u;
    if (ah == 0u && hum_tenth_pct != 0u) {
        ah = 1u;                                /* 0 hiesse "ohne Kompensation" */
    }
    return (uint16_t)ah;
}

void sgp30_init(sgp30_t *s, const sgp30_io_t *io)
{
    memset(s, 0, sizeof *s);
    s->io = *io;
    s->st = SGP30_OFF;
}

void sgp30_enable(sgp30_t *s, int on, uint32_t now_ms)
{
    uint16_t hum = s->hum;
    sgp30_io_t io = s->io;
    uint32_t measures = s->measures, errors = s->errors;

    memset(s, 0, sizeof *s);
    s->io = io;
    s->hum = hum;
    s->measures = measures;
    s->errors = errors;
    if (on) {
        s->st = SGP30_SEARCH;
        s->t_due = now_ms;
    }
}

void sgp30_set_climate(sgp30_t *s, int32_t temp_tenth_c, uint32_t hum_tenth_pct)
{
    s->hum = sgp30_abs_humidity(temp_tenth_c, hum_tenth_pct);
}

static int due(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

static int send(sgp30_t *s, uint16_t cmd, const uint8_t *arg)
{
    uint8_t b[5];
    size_t  n = 2u;

    b[0] = (uint8_t)(cmd >> 8);
    b[1] = (uint8_t)cmd;
    if (arg != NULL) {
        b[2] = arg[0];
        b[3] = arg[1];
        b[4] = sgp30_crc8(arg, 2u);
        n = 5u;
    }
    return s->io.write(s->io.ctx, SGP30_ADDR, b, n);
}

static void lost(sgp30_t *s, uint32_t now)
{
    s->st = SGP30_ABSENT;
    s->t_due = now + SGP30_RETRY_MS;
    s->fresh = 0u;
    s->found = 0u;
    s->fails = 0u;
}

/* Pruefsummen von n Woertern (je 2 Byte + CRC) */
static int words_ok(const uint8_t *b, size_t n)
{
    size_t i;

    for (i = 0u; i < n; i++) {
        if (sgp30_crc8(b + 3u * i, 2u) != b[3u * i + 2u]) {
            return 0;
        }
    }
    return 1;
}

static void start_measure(sgp30_t *s, uint32_t now)
{
    if (send(s, CMD_MEASURE, NULL) != 0) {
        s->errors++;
        if (++s->fails >= SGP30_FAIL_MAX) {
            lost(s, now);
        } else {
            s->st = SGP30_IDLE;
            s->t_meas = now + SGP30_PERIOD_MS;
        }
        return;
    }
    s->st = SGP30_WAIT_MEAS;
    s->t_due = now + SGP30_WAIT_CMD_MS;
}

int sgp30_step(sgp30_t *s, uint32_t now)
{
    uint8_t b[9];
    uint8_t arg[2];

    switch (s->st) {
    case SGP30_OFF:
        return 0;
    case SGP30_ABSENT:
        if (due(now, s->t_due)) {
            s->st = SGP30_SEARCH;
        }
        return 0;
    case SGP30_SEARCH:
        if (send(s, CMD_SERIAL, NULL) != 0) {
            lost(s, now);                       /* keine Antwort: Sensor fehlt (kein Fehler im Betrieb) */
            return 0;
        }
        s->st = SGP30_WAIT_ID;
        s->t_due = now + SGP30_WAIT_CMD_MS;
        return 0;
    case SGP30_WAIT_ID:
        if (!due(now, s->t_due)) {
            return 0;
        }
        if (s->io.read(s->io.ctx, SGP30_ADDR, b, 9u) != 0 || !words_ok(b, 3u)) {
            s->errors++;
            lost(s, now);
            return 0;
        }
        s->serial[0] = (uint16_t)(b[0] << 8 | b[1]);
        s->serial[1] = (uint16_t)(b[3] << 8 | b[4]);
        s->serial[2] = (uint16_t)(b[6] << 8 | b[7]);
        s->found = 1u;
        if (send(s, CMD_INIT, NULL) != 0) {
            s->errors++;
            lost(s, now);
            return 0;
        }
        s->st = SGP30_WAIT_INIT;
        s->t_due = now + SGP30_WAIT_CMD_MS;
        return 0;
    case SGP30_WAIT_INIT:
        if (due(now, s->t_due)) {
            s->st = SGP30_IDLE;
            s->t_meas = now;
            s->warm = 0u;
            s->hum_sent = 0u;
            s->t_hum = now - SGP30_HUM_MIN_MS;
        }
        return 0;
    case SGP30_IDLE:
        if (!due(now, s->t_meas)) {
            return 0;
        }
        if (s->hum != 0u && s->hum != s->hum_sent && due(now, s->t_hum + SGP30_HUM_MIN_MS)) {
            arg[0] = (uint8_t)(s->hum >> 8);
            arg[1] = (uint8_t)s->hum;
            if (send(s, CMD_SET_HUM, arg) == 0) {
                s->hum_sent = s->hum;
                s->t_hum = now;
                s->st = SGP30_WAIT_HUM;
                s->t_due = now + SGP30_WAIT_CMD_MS;
                return 0;
            }
            s->errors++;                        /* weiter mit der Messung, Feuchte wird spaeter neu versucht */
        }
        start_measure(s, now);
        return 0;
    case SGP30_WAIT_HUM:
        if (due(now, s->t_due)) {
            start_measure(s, now);
        }
        return 0;
    case SGP30_WAIT_MEAS:
        if (!due(now, s->t_due)) {
            return 0;
        }
        if (s->io.read(s->io.ctx, SGP30_ADDR, b, 6u) != 0 || !words_ok(b, 2u)) {
            s->errors++;
            s->fresh = 0u;
            if (++s->fails >= SGP30_FAIL_MAX) {
                lost(s, now);
            } else {
                s->st = SGP30_IDLE;
                s->t_meas = now + SGP30_PERIOD_MS;
            }
            return 0;
        }
        s->fails = 0u;
        s->t_meas += SGP30_PERIOD_MS;
        if ((int32_t)(now - s->t_meas) > (int32_t)SGP30_PERIOD_MS) {
            s->t_meas = now + SGP30_PERIOD_MS;  /* weit zurueckgefallen: neu ausrichten statt aufholen */
        }
        s->st = SGP30_IDLE;
        if (s->warm < SGP30_WARMUP_N) {
            s->warm++;                          /* feste Werte der Aufwaermphase, nicht verwenden */
            s->fresh = 0u;
            return 0;
        }
        s->eco2 = (uint16_t)(b[0] << 8 | b[1]);
        s->tvoc = (uint16_t)(b[3] << 8 | b[4]);
        s->fresh = 1u;
        s->measures++;
        return 1;
    default:
        s->st = SGP30_OFF;
        return 0;
    }
}

int sgp30_ready(const sgp30_t *s)
{
    return s->fresh != 0u && s->warm >= SGP30_WARMUP_N && s->st != SGP30_OFF && s->st != SGP30_ABSENT;
}

const char *sgp30_state_name(const sgp30_t *s)
{
    switch (s->st) {
    case SGP30_OFF:        return "aus";
    case SGP30_ABSENT:     return "nicht gefunden";
    case SGP30_SEARCH:
    case SGP30_WAIT_ID:    return "suche";
    case SGP30_WAIT_INIT:  return "start";
    default:               return s->warm < SGP30_WARMUP_N ? "aufwaermen" : s->fresh != 0u ? "misst" : "gestoert";
    }
}
