/*
 * modbus_pdu.c - siehe modbus_pdu.h.
 *
 * Feste Pruefkette, der erste Fehler entscheidet: 1 Funktion bekannt (01), 2 Aufbau, Anzahl und Bytezahl stimmig (03),
 * 3 Adressbereich ganz vorhanden und fuer die Funktion erlaubt (02), 4 Werte zulaessig (03).
 * Ausnahme 06 (beschaeftigt): richtiger Neustart-Code oder zulaessige Sendeleistung innerhalb der Sperrzeit nach dem Start, und
 * eine neue Sendeleistung, solange die vorige noch geprueft wird.
 */
#include <stddef.h>
#include <string.h>
#include "edge_version.h"
#include "modbus_pdu.h"

enum { EX_FUNCTION = 1, EX_ADDRESS = 2, EX_VALUE = 3, EX_BUSY = 6 };

static uint32_t get16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static uint32_t fail(uint8_t *out, uint32_t fn, uint32_t code)
{
    out[0] = (uint8_t)(fn | 0x80u);
    out[1] = (uint8_t)code;
    return 2u;
}

static int inside(uint32_t at, uint32_t count, uint32_t first, uint32_t size)
{
    return at >= first && count <= size && at - first <= size - count;
}

static uint32_t txp_reg(const txp_ctl_t *t, uint32_t a)
{
    switch (a - MB_TXP) {
    case 0:  return t->state;
    case 1:  return t->reason;
    case 2:  return t->requested != 0u ? t->requested : 0x8000u;
    case 3:  return t->target;
    case 4:  return t->read != 0u ? t->read : 0x8000u;
    case 5:  return t->lkg;
    case 6:  return t->id >> 16;
    case 7:  return t->id & 0xFFFFu;
    case 8:  return (t->rejected + t->rollbacks) & 0xFFFFu;
    default: return t->cap;
    }
}

static uint32_t reg(const mb_values_t *v, const led_ctl_t *led, const restart_ctl_t *restart, uint32_t a)
{
    uint32_t w;

    if (a >= MB_RESTART) {
        return a == MB_RESTART ? restart_code(restart) : 0u;
    }
    if (a >= MB_COLOR) {
        return led->color[a - MB_COLOR];
    }
    switch (a) {
    case 0:  return MB_TABLE;
    case 1:  return v->valid;
    case 2:  return v->uptime_s >> 16;
    case 3:  return v->uptime_s & 0xFFFFu;
    case 4:  return (v->valid & MB_V_CLIMATE) != 0u ? (uint16_t)v->temp_tenth_c : 0x8000u;
    case 5:  return (v->valid & MB_V_CLIMATE) != 0u ? v->hum_tenth_pct : 0xFFFFu;
    case 6: case 7: case 8:
        return (v->valid & MB_V_ACC) != 0u ? (uint16_t)v->acc_mg[a - 6u] : 0x8000u;
    case 9: case 10: case 11: case 12: case 13: case 14:
        w = (v->valid & MB_V_MAG) != 0u ? (uint32_t)v->mag_mG[(a - 9u) / 2u] : 0x80000000u;
        return ((a - 9u) & 1u) == 0u ? w >> 16 : w & 0xFFFFu;         /* hoeherwertiges Wort zuerst */
    case 15: return (v->valid & MB_V_SGP30) != 0u ? v->eco2_ppm : 0xFFFFu;
    case 16: return (v->valid & MB_V_SGP30) != 0u ? v->tvoc_ppb : 0xFFFFu;
    case 17: case 18: case 19: case 20:
        return (v->valid & MB_V_MGAS) != 0u ? v->gas[a - 17u] : 0xFFFFu;
    case 21: return v->age_s;
    case 22: return EDGE_VERSION_MAJOR;
    case 23: return EDGE_VERSION_MINOR;
    case 24: return EDGE_VERSION_PATCH;
    case 25: return (v->valid & MB_V_PRESS) != 0u ? v->press_tenth_hpa : 0xFFFFu;
    case 26: case 27: case 28:
        return (v->valid & MB_V_GYRO) != 0u ? (uint16_t)v->gyr_tenth_dps[a - 26u] : 0x8000u;
    case 29: return (v->valid & MB_V_RSSI) != 0u ? (uint16_t)v->rssi_dbm : 0x8000u;
    default: return v->keys[a - 30u];         /* 30, 31 */
    }
}

static void set_coil(led_ctl_t *led, uint32_t a, uint32_t on)
{
    *(a == 0u ? &led->user : &led->rgb) = on != 0u ? 1u : 0u;
    if (a == 0u) {
        led->taken = 1u;
    }
}

uint32_t modbus_pdu(const mb_values_t *v, led_ctl_t *led, restart_ctl_t *restart, txp_ctl_t *txp, const uint8_t *in, uint32_t n, uint8_t out[MB_PDU_MAX])
{
    uint32_t fn = in[0], at, cnt, i;
    int      rs = restart != NULL && restart->on, tx = txp != NULL && txp->modbus;

    /* Stufe 1 */
    if (fn != 1u && fn != 3u && fn != 4u && fn != 5u && fn != 6u && fn != 15u && fn != 16u) {
        return fail(out, fn, EX_FUNCTION);
    }
    /* Stufe 2: cnt ist bei 05 und 06 der Wert */
    if (n < 5u) {
        return fail(out, fn, EX_VALUE);
    }
    at = get16(in + 1);
    cnt = get16(in + 3);
    if (fn < 15u) {
        if (n != 5u || (fn == 1u && (cnt == 0u || cnt > 2000u)) || ((fn == 3u || fn == 4u) && (cnt == 0u || cnt > 125u))) {
            return fail(out, fn, EX_VALUE);
        }
    } else if (cnt == 0u || cnt > (fn == 15u ? 1968u : 123u) || n < 6u ||
               in[5] != (fn == 15u ? (cnt + 7u) / 8u : cnt * 2u) || n != 6u + in[5]) {
        return fail(out, fn, EX_VALUE);
    }
    /* Stufe 3 */
    if (fn == 1u || fn == 15u ? !inside(at, cnt, 0u, MB_COILS) :
        fn == 5u ? at >= MB_COILS :
        fn == 6u ? !inside(at, 1u, MB_COLOR, 3u) && !(rs && at == MB_RESTART + 1u) :
        fn == 16u ? !inside(at, cnt, MB_COLOR, 3u) && !(tx && at == MB_TXP_SET && cnt == 3u) :
        !inside(at, cnt, 0u, MB_REGS) && !(fn == 3u && (inside(at, cnt, MB_COLOR, 3u) || (rs && inside(at, cnt, MB_RESTART, 2u)) ||
                                                         (tx && inside(at, cnt, MB_TXP, MB_TXP_REGS))))) {
        return fail(out, fn, EX_ADDRESS);
    }
    out[0] = (uint8_t)fn;
    /* Stufe 4 und Ausfuehrung */
    switch (fn) {
    case 1u:
        out[1] = 1u;
        out[2] = (uint8_t)(((uint32_t)led->user | (uint32_t)led->rgb << 1) >> at & ((1u << cnt) - 1u));
        return 3u;
    case 3u:
    case 4u:
        out[1] = (uint8_t)(cnt * 2u);
        for (i = 0u; i < cnt; i++) {
            put16(out + 2u + 2u * i, at >= MB_TXP ? txp_reg(txp, at + i) : reg(v, led, restart, at + i));
        }
        return 2u + 2u * cnt;
    case 5u:
        if (cnt != 0xFF00u && cnt != 0u) {
            return fail(out, fn, EX_VALUE);
        }
        set_coil(led, at, cnt);
        break;
    case 6u:
        if (at > MB_RESTART) {
            restart_rc_t rc = restart_modbus(restart, v->uptime_s, cnt);

            if (rc != RS_OK) {
                return fail(out, fn, rc == RS_LOCKED ? EX_BUSY : EX_VALUE);
            }
            break;
        }
        if (cnt > 255u) {
            return fail(out, fn, EX_VALUE);
        }
        led->color[at - MB_COLOR] = (uint8_t)cnt;
        break;
    case 15u:
        for (i = 0u; i < cnt; i++) {
            set_coil(led, at + i, (uint32_t)in[6] >> i & 1u);
        }
        break;
    default:
        if (at == MB_TXP_SET) {
            txp_rc_t rc = txp_request(txp, v->uptime_s, get16(in + 6) << 16 | get16(in + 8), (int16_t)get16(in + 10));

            if (rc != TXP_OK) {
                return fail(out, fn, rc == TXP_LOCKED || rc == TXP_BUSY ? EX_BUSY : EX_VALUE);
            }
            break;
        }
        for (i = 0u; i < cnt; i++) {
            if (in[6u + 2u * i] != 0u) {
                return fail(out, fn, EX_VALUE);                       /* ueber 255: nichts wurde geaendert */
            }
        }
        for (i = 0u; i < cnt; i++) {
            led->color[at - MB_COLOR + i] = in[7u + 2u * i];
        }
        break;
    }
    memcpy(out + 1, in + 1, 4u);                                      /* Adresse und Wert oder Anzahl */
    return 5u;
}
