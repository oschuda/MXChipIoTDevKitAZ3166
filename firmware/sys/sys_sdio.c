#include "sys_sdio.h"

static int len_ok(uint32_t len)
{
    if (len == 0u || (len & 3u) != 0u) return len == 1u;
    if (len >= SYS_SDIO_BLOCK) return (len % SYS_SDIO_BLOCK) == 0u && len / SYS_SDIO_BLOCK <= 0x1FFu;
    return (len & (len - 1u)) == 0u;          /* Bytemodus: Zweierpotenz, sonst passt die Blockgroesse nicht */
}

static int s_power(void *ctx, int on)
{
    sys_sdio_t *s = (sys_sdio_t *)ctx;

    s->stage = 0u;
    s->irq_flag = 0u;
    return s->hw.power(s->hw.ctx, on);
}

static int s_enumerate(void *ctx)
{
    sys_sdio_t *s = (sys_sdio_t *)ctx;
    uint32_t    now = s->hw.now_ms(s->hw.ctx);
    uint8_t     v = 0u;
    int         rc;

    if (s->stage == 0u) { s->stage = 1u; s->t_start = now; }
    if (s->stage == 5u) return 0;
    if (now - s->t_start > SYS_SDIO_ENUM_MS) goto fail;
    if (s->stage == 1u) {
        rc = s->hw.enum_step(s->hw.ctx, now);
        if (rc < 0) goto fail;
        if (rc > 0) return 1;
        s->stage = 2u;
    }
    if (s->stage == 2u) {                     /* Busbreite: Register 7 der Funktion 0 */
        if (s->hw.cmd52(s->hw.ctx, 0, 0u, 7u, 0u, &v) != 0) goto fail;
        s->buf[0] = v;
        s->stage = 3u;
    }
    if (s->stage == 3u) {
        v = (uint8_t)((s->buf[0] & ~3u) | 2u);
        if (s->hw.cmd52(s->hw.ctx, 1, 0u, 7u, v, 0) != 0) goto fail;
        s->stage = 4u;
    }
    if (s->stage == 4u) {
        if (s->hw.wide4(s->hw.ctx) != 0) goto fail;
        s->stage = 5u;
    }
    return 0;
fail:
    s->enum_fail++;
    s->stage = 0u;
    return -1;
}

static int s_xfer(sys_sdio_t *s, int wr, uint8_t fn, uint32_t addr, uint8_t *buf, uint32_t len)
{
    uint32_t code;
    int      rc;

    if (s->stage != 5u || fn > 7u || addr > 0x1FFFFu || buf == 0 || !len_ok(len) ||
        (len != 1u && len > SYS_SDIO_BUF_WORDS * 4u)) {
        s->bad_len++;
        return -1;
    }
    if (len > s->max_len) s->max_len = len;
    if (len == 1u) {
        s->n52++;
        rc = s->hw.cmd52(s->hw.ctx, wr, fn, addr, wr ? buf[0] : 0u, wr ? 0 : buf);
    } else {
        uint32_t i;

        s->n53++;
        if (wr) for (i = 0; i < len; i++) ((uint8_t *)s->buf)[i] = buf[i];
        rc = s->hw.cmd53(s->hw.ctx, wr, fn, addr, s->buf, len, len >= SYS_SDIO_BLOCK);
        if (rc == 0 && !wr) for (i = 0; i < len; i++) buf[i] = ((uint8_t *)s->buf)[i];
    }
    code = rc != 0 && s->hw.last_error != 0 ? s->hw.last_error(s->hw.ctx) : 0u;
    if (wr && fn == 0u && addr == 6u && buf[0] == 1u) { s->abort_n++; s->abort_code = code; }
    if (rc != 0) {
        uint32_t k = s->hist_n++ % SYS_SDIO_HIST;

        s->hist[k].t = s->hw.now_ms(s->hw.ctx); s->hist[k].addr = addr; s->hist[k].code = code;
        s->hist[k].len = (uint16_t)len; s->hist[k].wr = (uint8_t)wr; s->hist[k].fn = fn;
        s->errors++;
        if (!s->in_error) {
            s->in_error = 1u; s->err_wr = (uint8_t)wr; s->err_fn = fn; s->err_addr = addr; s->err_len = len;
            s->err_code = code;
            s->prev_wr = s->last_wr; s->prev_fn = s->last_fn; s->prev_len = s->last_len;
        }
        return -1;
    }
    s->in_error = 0u;
    s->last_wr = (uint8_t)wr; s->last_fn = fn; s->last_len = (uint16_t)len;
    return 0;
}

static int s_write(void *ctx, uint8_t fn, uint32_t addr, const uint8_t *buf, uint32_t len)
{
    return s_xfer((sys_sdio_t *)ctx, 1, fn, addr, (uint8_t *)(uintptr_t)buf, len);
}
static int s_read(void *ctx, uint8_t fn, uint32_t addr, uint8_t *buf, uint32_t len)
{
    return s_xfer((sys_sdio_t *)ctx, 0, fn, addr, buf, len);
}
static int s_irq(void *ctx)
{
    sys_sdio_t *s = (sys_sdio_t *)ctx;
    int         r = s->irq_flag != 0u;

    s->irq_flag = 0u;
    if (!r && s->hw.irq_pending != 0 && s->stage == 5u) r = s->hw.irq_pending(s->hw.ctx) != 0;
    return r;
}

void sys_sdio_init(sys_sdio_t *s, const sys_sdio_hw_t *hw)
{
    uint32_t i;

    s->hw = *hw;
    for (i = 0; i < SYS_SDIO_BUF_WORDS; i++) s->buf[i] = 0u;
    s->stage = 0u; s->t_start = 0u; s->irq_flag = 0u;
    s->n52 = 0u; s->n53 = 0u; s->errors = 0u; s->bad_len = 0u; s->enum_fail = 0u; s->max_len = 0u;
    s->in_error = 0u; s->err_wr = 0u; s->err_fn = 0u; s->err_addr = 0u; s->err_len = 0u; s->err_code = 0u;
    s->hist_n = 0u; s->abort_n = 0u; s->abort_code = 0u;
    s->last_wr = 0u; s->last_fn = 0u; s->last_len = 0u; s->prev_wr = 0u; s->prev_fn = 0u; s->prev_len = 0u;
    s->wr_busy = 0u; s->wr_max = 0u; s->wr_fail = 0u; s->low_n = 0u;
}

void sys_sdio_bus(sys_sdio_t *s, bcm_bus_t *bus)
{
    bus->ctx = s;
    bus->power = s_power;
    bus->enumerate = s_enumerate;
    bus->write = s_write;
    bus->read = s_read;
    bus->irq = s_irq;
}

void sys_sdio_irq_notify(sys_sdio_t *s) { s->irq_flag = 1u; }
