/* config_store.c - siehe config_store.h */
#include <stddef.h>
#include <string.h>
#include "config_store.h"

/* 1 = Kopie ist gueltig */
static int copy_get(const cfg_flash_t *f, uint32_t copy, edge_config_t *c, uint32_t *seq)
{
    uint8_t r[CFG_RECORD_LEN];
    int     ok;

    memset(r, 0, sizeof r);
    ok = f->read(f->ctx, copy, 0u, r, CFG_RECORD_LEN) == 0 && cfg_decode(r, c, seq) == CFG_OK;

    cfg_wipe(r, sizeof r);
    return ok;
}

/* Juengste Kopie: 0 oder 1, -1 = keine. Der Vergleich uebersteht den Ueberlauf des Zaehlers. */
static int newest(const cfg_flash_t *f, edge_config_t *c, uint32_t *seq)
{
    edge_config_t b;
    uint32_t      s0 = 0u, s1 = 0u;
    int           ok0 = copy_get(f, 0u, c, &s0), ok1 = copy_get(f, 1u, &b, &s1), r = ok0 ? 0 : -1;

    if (ok1 && (!ok0 || (int32_t)(s1 - s0) > 0)) {
        *c = b;
        s0 = s1;
        r = 1;
    }
    *seq = s0;
    cfg_wipe(&b, sizeof b);
    return r;
}

cfg_err_t cfg_load(const cfg_flash_t *f, edge_config_t *c)
{
    uint32_t seq;

    return newest(f, c, &seq) >= 0 ? CFG_OK : CFG_E_RECORD;
}

cfg_err_t cfg_save(const cfg_flash_t *f, const edge_config_t *c)
{
    uint8_t       r[CFG_RECORD_LEN], v[CFG_RECORD_LEN];
    edge_config_t old;
    uint32_t      seq = 0u, to;
    int           cur = newest(f, &old, &seq);
    cfg_err_t     e;
    uint32_t      len = cfg_record_len(c);

    cfg_wipe(&old, sizeof old);
    to = cur == 0 ? 1u : 0u;
    e = cfg_encode(c, cur >= 0 ? seq + 1u : 1u, r);
    if (e == CFG_OK) {                          /* die Kennung zuletzt: ohne sie gilt die Kopie nicht */
        if (f->erase(f->ctx, to) != 0 || f->write(f->ctx, to, 4u, r + 4, len - 4u) != 0 ||
            f->write(f->ctx, to, 0u, r, 4u) != 0 || f->read(f->ctx, to, 0u, v, len) != 0 ||
            memcmp(r, v, len) != 0) {
            e = CFG_E_RECORD;
        } else if (cur >= 0 && f->erase(f->ctx, (uint32_t)cur) != 0) {
            e = CFG_E_RECORD;                   /* die neue Kopie gilt, aber das alte Kennwort steht noch im Flash */
        }
        cfg_wipe(v, sizeof v);
    }
    cfg_wipe(r, sizeof r);
    return e;
}

int cfg_erase(const cfg_flash_t *f)
{
    uint8_t  r[4];
    uint32_t i, off;
    int      rc = 0;

    for (i = 0u; i < 2u; i++) {
        if (f->erase(f->ctx, i) != 0) {
            rc = -1;
        }
        for (off = 0u; off < CFG_RECORD_LEN; off += 4u) {
            if (f->read(f->ctx, i, off, r, 4u) != 0 || (r[0] & r[1] & r[2] & r[3]) != 0xFFu) {
                rc = -1;
            }
        }
    }
    return rc;
}
