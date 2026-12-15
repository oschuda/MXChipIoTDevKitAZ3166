/*
 * ref_nuttx.c - Bus- und Betriebssystem-Ersatz, der die unveraenderten NuttX-Dateien
 * bcmf_sdpcm.c, bcmf_cdc.c, bcmf_bdc.c und bcmf_interface.c auf dem Host antreibt.
 * Eigener Code. Der "Chip" ist ein Bytepuffer.
 */
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <nuttx/config.h>
#include "bcmf_driver.h"
#include "bcmf_sdio.h"
#include "bcmf_interface.h"
#include "bcmf_sdpcm.h"
#include "bcmf_cdc.h"
#include "bcmf_bdc.h"
#include "ref_nuttx.h"

#define POOL CONFIG_IEEE80211_BROADCOM_FRAME_POOL_SIZE

static struct bcmf_dev_s      g_dev;
static struct bcmf_sdio_dev_s g_bus;
static struct bcmf_chip_data  g_chip;

static const uint8_t *g_stream;
static uint32_t       g_stream_n;
static uint32_t       g_stream_pos;
static ref_tx_t      *g_tx;
static ref_rx_t      *g_rx;
static int            g_aborts;

static int            g_answer_at;
static const uint8_t *g_answer;
static uint32_t       g_answer_len;
static uint32_t       g_answer_status;

/* --- Bus --- */

int bcmf_transfer_bytes(struct bcmf_sdio_dev_s *s, bool write, uint8_t fn, uint32_t addr,
                        uint8_t *buf, unsigned int len)
{
    (void)s; (void)addr;
    if (fn != 2) abort();
    if (write) {
        if (g_tx == NULL || g_tx->frames >= 2 || len > sizeof g_tx->buf[0]) abort();
        memcpy(g_tx->buf[g_tx->frames], buf, len);
        g_tx->len[g_tx->frames++] = len;
        return 0;
    }
    if (len > g_stream_n - g_stream_pos) abort();
    memcpy(buf, g_stream + g_stream_pos, len);
    g_stream_pos += len;
    return 0;
}

int bcmf_write_reg(struct bcmf_sdio_dev_s *s, uint8_t fn, uint32_t a, uint8_t v)
{
    (void)s; (void)a; (void)v;
    if (fn == 0) g_aborts++;
    return 0;
}

int bcmf_write_sbreg(struct bcmf_sdio_dev_s *s, uint32_t a, uint8_t *r, unsigned int n)
{
    (void)s; (void)a; (void)r; (void)n;
    return 0;
}

int  bcmf_bus_sdio_active(struct bcmf_dev_s *p, bool a) { (void)p; (void)a; return 0; }
void bcmf_netdev_notify_rx(struct bcmf_dev_s *p) { (void)p; }
void bcmf_netdev_notify_tx(struct bcmf_dev_s *p) { (void)p; }

/* --- Semaphore --- */

int nxsem_post(sem_t *s) { s->count++; return 0; }
int nxsem_get_value(sem_t *s, int *v) { *v = s->count; return 0; }
int nxsem_trywait(sem_t *s) { if (s->count <= 0) return -EAGAIN; s->count--; return 0; }
int nxsem_wait_uninterruptible(sem_t *s) { if (s->count <= 0) abort(); s->count--; return 0; }

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* Das Warten auf die Antwort ist die Stelle, an der sonst der Bus-Thread laeuft. */
int nxsem_tickwait_uninterruptible(sem_t *s, uint32_t ticks)
{
    static uint8_t f[2048];
    uint32_t total = 28u + g_answer_len;
    int      n;

    (void)ticks;
    if (bcmf_sdpcm_sendframe(&g_dev) != 0) abort();
    n = g_tx->frames - 1;
    if (n == g_answer_at) {
        memset(f, 0, sizeof f);
        wr32(f, total | (~total << 16));
        f[7] = 12;
        f[9] = (uint8_t)(g_bus.tx_seq + 1u);
        memcpy(f + 12, g_tx->buf[n] + 12, 4);           /* cmd */
        wr32(f + 16, g_answer_len);
        memcpy(f + 20, g_tx->buf[n] + 20, 4);           /* flags mit Anfragenummer */
        wr32(f + 24, g_answer_status);
        memcpy(f + 28, g_answer, g_answer_len);
        g_stream = f;
        g_stream_n = total;
        g_stream_pos = 0;
        if (bcmf_sdpcm_readframe(&g_dev) != 0) abort();
    } else {
        g_bus.max_seq = (uint8_t)(g_bus.tx_seq + 1u);   /* Fenster fuer die Wiederholung */
    }
    return nxsem_trywait(s) == 0 ? 0 : -ETIMEDOUT;
}

/* --- Ereignisse --- */

static void on_event(struct bcmf_dev_s *p, struct bcmf_event_s *e, unsigned int len)
{
    (void)p;
    if (g_rx == NULL) abort();
    g_rx->events++;
    memcpy(g_rx->event_hdr, e, sizeof g_rx->event_hdr);
    g_rx->event_len = len;
}

static void handlers(const uint8_t *want)
{
    unsigned int i;

    for (i = 0; i < BCMF_EVENT_COUNT; i++) {
        int on = want == NULL || ((want[i >> 3] >> (i & 7u)) & 1u) != 0;
        if (bcmf_event_register(&g_dev, on ? on_event : NULL, i) != 0) abort();
    }
}

/* --- Schnittstelle --- */

void ref_init(void)
{
    if (sizeof(struct bcmf_event_s) != 48u || BCMF_EVENT_COUNT != 129 ||
        BCMF_FRAME_MAXLEN != REF_RX_MAX) abort();
    memset(&g_dev, 0, sizeof g_dev);
    memset(&g_bus, 0, sizeof g_bus);
    g_dev.bus  = &g_bus.bus;
    g_bus.chip = &g_chip;
    g_bus.bus.txframe        = bcmf_sdpcm_queue_frame;
    g_bus.bus.rxframe        = bcmf_sdpcm_get_rx_frame;
    g_bus.bus.allocate_frame = bcmf_sdpcm_alloc_frame;
    g_bus.bus.free_frame     = bcmf_sdpcm_free_frame;
    g_dev.control_mutex.count = 1;
    list_initialize(&g_bus.tx_queue);
    list_initialize(&g_bus.rx_queue);
    bcmf_initialize_interface_frames();
    handlers(NULL);
}

static void tx_begin(uint8_t seq, uint8_t max_seq, uint16_t prev_reqid, ref_tx_t *tx)
{
    memset(tx, 0, sizeof *tx);
    g_tx = tx;
    g_bus.tx_seq  = seq;
    g_bus.max_seq = max_seq;
    g_dev.control_reqid = prev_reqid;
}

int ref_control(uint8_t seq, uint16_t prev_reqid, uint32_t cmd, uint32_t ifidx, int set,
                const char *name, uint8_t *data, uint32_t *len, int answer_at,
                const uint8_t *answer, uint32_t answer_len, uint32_t status, ref_tx_t *tx)
{
    int rc;

    tx_begin(seq, (uint8_t)(seq + 1u), prev_reqid, tx);
    g_answer_at = answer_at;
    g_answer = answer;
    g_answer_len = answer_len;
    g_answer_status = status;
    if (name != NULL) {
        rc = bcmf_cdc_iovar_request(&g_dev, ifidx, set != 0, (char *)name, data, len);
    } else {
        rc = bcmf_cdc_ioctl(&g_dev, ifidx, set != 0, cmd, data, len);
    }
    g_tx = NULL;
    return rc;
}

int ref_data(uint8_t seq, uint8_t max_seq, const uint8_t *eth, uint32_t len, ref_tx_t *tx)
{
    static ref_tx_t      drop;
    struct bcmf_frame_s *f;
    int                  rc;

    tx_begin(seq, max_seq, 0, tx);
    f = bcmf_bdc_allocate_frame(&g_dev, len, false);
    if (f == NULL) return -ENOMEM;
    memcpy(f->data, eth, len);
    if (bcmf_bdc_transmit_frame(&g_dev, f) != 0) abort();
    rc = bcmf_sdpcm_sendframe(&g_dev);
    if (rc == -EAGAIN) {                        /* Warteschlange fuer den naechsten Fall leeren */
        tx_begin(seq, (uint8_t)(seq + 1u), 0, &drop);
        if (bcmf_sdpcm_sendframe(&g_dev) != 0) abort();
    }
    g_tx = NULL;
    return rc;
}

int ref_event_mask(uint8_t seq, uint16_t prev_reqid, const uint8_t want[17], ref_tx_t *tx)
{
    int rc;

    tx_begin(seq, (uint8_t)(seq + 1u), prev_reqid, tx);
    g_answer_at = 0;
    g_answer = want;
    g_answer_len = 0;
    g_answer_status = 0;
    handlers(want);
    rc = bcmf_event_push_config(&g_dev);
    handlers(NULL);
    g_tx = NULL;
    return rc;
}

void ref_rx(const uint8_t *stream, uint32_t n, uint8_t max_seq, int pending, uint16_t reqid,
            uint32_t want_len, ref_rx_t *out)
{
    struct bcmf_frame_s *f;

    memset(out, 0, sizeof *out);
    g_rx = out;
    g_aborts = 0;
    g_stream = stream;
    g_stream_n = n;
    g_stream_pos = 0;
    g_bus.max_seq = max_seq;
    g_bus.tx_seq = 0;
    g_dev.control_reqid = reqid;
    g_dev.control_pending = pending != 0;
    g_dev.control_rxdata = out->ctl;
    g_dev.control_rxdata_len = (uint16_t)want_len;
    g_dev.control_status = 0;
    g_dev.control_timeout.count = 0;

    out->rc       = bcmf_sdpcm_readframe(&g_dev);
    out->max_seq  = g_bus.max_seq;
    out->aborted  = g_aborts;
    out->answered = g_dev.control_timeout.count;
    out->status   = g_dev.control_status;
    out->ctl_len  = g_dev.control_rxdata_len;
    if (out->events != 0) {
        const uint8_t *t = out->event_hdr + 4;
        out->event = (uint32_t)t[0] << 24 | (uint32_t)t[1] << 16 | (uint32_t)t[2] << 8 | t[3];
    }
    if (!list_is_empty(&g_bus.rx_queue)) {
        f = bcmf_bdc_rx_frame(&g_dev);
        if (f != NULL) {
            out->has_data = 1;
            out->data_off = (long)(f->data - f->base);
            out->data_len = (long)f->len - out->data_off;
            bcmf_sdpcm_free_frame(&g_dev, f);
        }
    }
    g_dev.control_pending = false;
    g_dev.control_rxdata  = NULL;
    g_dev.control_timeout.count = 0;
    g_rx = NULL;
}

int ref_buffers_balanced(void)
{
    bcmf_interface_frame_t *a[POOL];
    int i;
    int n = 0;

    for (i = 0; i < POOL; i++) {
        a[i] = bcmf_interface_allocate_frame(&g_dev, false, false);
        if (a[i] != NULL) n++;
    }
    for (i = 0; i < POOL; i++) {
        if (a[i] != NULL) bcmf_interface_free_frame(&g_dev, a[i]);
    }
    return n == POOL && g_bus.tx_queue_count == 0 && g_bus.queue_lock.held == 0;
}
