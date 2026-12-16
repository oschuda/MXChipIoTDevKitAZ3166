#include "sys_flash.h"

static void account(sys_flash_t *f, const sys_flash_meas_t *m)
{
    if (m->max_gap_us > f->max_gap_us) f->max_gap_us = m->max_gap_us;
    if (m->aborted || m->max_gap_us / 1000u > SYS_FLASH_GAP_MS || m->total_us / 1000u > SYS_FLASH_ABORT_MS) {
        f->budget_violations++;
        f->budget_ok = 0u;
    }
}

static int f_read(void *ctx, uint32_t copy, uint32_t off, uint8_t *buf, uint32_t len)
{
    sys_flash_t *f = (sys_flash_t *)ctx;

    if (copy > 1u || off > SYS_FLASH_COPY_SIZE || len > SYS_FLASH_COPY_SIZE - off) return -1;
    return f->hw.read(f->hw.ctx, SYS_FLASH_SECTOR0 + copy, off, buf, len);
}

static int f_erase(void *ctx, uint32_t copy)
{
    sys_flash_t     *f = (sys_flash_t *)ctx;
    sys_flash_meas_t m = {0u, 0u, 0u};
    int              rc;

    if (copy > 1u) return -1;
    rc = f->hw.erase(f->hw.ctx, SYS_FLASH_SECTOR0 + copy, &m);
    f->erases++;
    f->last_erase_us = m.total_us;
    if (m.total_us > f->max_erase_us) f->max_erase_us = m.total_us;
    account(f, &m);
    return (rc != 0 || m.aborted) ? -1 : 0;
}

static int f_write(void *ctx, uint32_t copy, uint32_t off, const uint8_t *buf, uint32_t len)
{
    sys_flash_t     *f = (sys_flash_t *)ctx;
    sys_flash_meas_t m = {0u, 0u, 0u};
    uint8_t          chk[16];
    uint32_t         i, n;
    int              rc;

    if (copy > 1u || (off & 3u) || (len & 3u) || off > SYS_FLASH_COPY_SIZE || len > SYS_FLASH_COPY_SIZE - off) return -1;
    rc = f->hw.program(f->hw.ctx, SYS_FLASH_SECTOR0 + copy, off, buf, len, &m);
    f->programs++;
    account(f, &m);
    if (rc != 0 || m.aborted) return -1;
    for (i = 0; i < len; i += n) {                /* zuruecklesen und vergleichen */
        uint32_t k;

        n = len - i < sizeof chk ? len - i : (uint32_t)sizeof chk;
        if (f->hw.read(f->hw.ctx, SYS_FLASH_SECTOR0 + copy, off + i, chk, n) != 0) return -1;
        for (k = 0; k < n; k++) if (chk[k] != buf[i + k]) return -1;
    }
    return 0;
}

void sys_flash_init(sys_flash_t *f, const sys_flash_hw_t *hw)
{
    f->hw = *hw;
    f->last_erase_us = 0u; f->max_erase_us = 0u; f->max_gap_us = 0u;
    f->erases = 0u; f->programs = 0u; f->budget_violations = 0u; f->budget_ok = 1u;
    f->cfg.ctx = f;
    f->cfg.read = f_read;
    f->cfg.erase = f_erase;
    f->cfg.write = f_write;
}

const cfg_flash_t *sys_flash_cfg(sys_flash_t *f) { return &f->cfg; }
