/*
 * bench_ref.c - NuttX-Pfad fuer den Laufzeitvergleich. Die NuttX-Dateien bleiben unveraendert.
 * Eigener, schlanker Bus- und Semaphor-Ersatz: ref_nuttx.c loescht je Aufruf grosse Testpuffer und
 * wuerde die Messung verfaelschen. Enthalten bleibt, was NuttX selbst tut: Rahmenpuffer holen und
 * zurueckgeben, Warteschlange, Semaphore, kmm_malloc bei GET.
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
#include "bench.h"

static struct bcmf_dev_s      g_dev;
static struct bcmf_sdio_dev_s g_bus;
static struct bcmf_chip_data  g_chip;
static const uint8_t         *g_from;
static bench_case_t          *g_case;
uint8_t                       ref_answer[BENCH_BUF];
uint8_t                       ref_event[48];

int bcmf_transfer_bytes(struct bcmf_sdio_dev_s *s, bool write, uint8_t fn, uint32_t addr,
                        uint8_t *buf, unsigned int len)
{
    (void)s; (void)fn; (void)addr;
    if (write) {
        bench_bus_write(buf, len);
    } else {
        bench_bus_read(buf, g_from, len);
        g_from += len;
    }
    return 0;
}

int bcmf_write_reg(struct bcmf_sdio_dev_s *s, uint8_t fn, uint32_t a, uint8_t v)
{
    (void)s; (void)fn; (void)a; (void)v;
    bench_bus_reg();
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

int nxsem_post(sem_t *s) { s->count++; return 0; }
int nxsem_get_value(sem_t *s, int *v) { *v = s->count; return 0; }
int nxsem_trywait(sem_t *s) { if (s->count <= 0) return -EAGAIN; s->count--; return 0; }
int nxsem_wait_uninterruptible(sem_t *s) { if (s->count <= 0) abort(); s->count--; return 0; }

int nxsem_tickwait_uninterruptible(sem_t *s, uint32_t ticks)
{
    (void)ticks;
    if (bcmf_sdpcm_sendframe(&g_dev) != 0) abort();
    g_case->rx[22] = (uint8_t)g_dev.control_reqid;      /* Antwort traegt die Nummer der Anfrage */
    g_case->rx[23] = (uint8_t)(g_dev.control_reqid >> 8);
    g_from = g_case->rx;
    (void)bcmf_sdpcm_readframe(&g_dev);
    return nxsem_trywait(s) == 0 ? 0 : -ETIMEDOUT;
}

static void on_event(struct bcmf_dev_s *p, struct bcmf_event_s *e, unsigned int len)
{
    (void)p; (void)len;
    memcpy(ref_event, e, sizeof ref_event);
}

void ref_bench_init(void)
{
    unsigned int i;

    memset(&g_dev, 0, sizeof g_dev);
    memset(&g_bus, 0, sizeof g_bus);
    g_dev.bus = &g_bus.bus;
    g_bus.chip = &g_chip;
    g_bus.bus.txframe        = bcmf_sdpcm_queue_frame;
    g_bus.bus.rxframe        = bcmf_sdpcm_get_rx_frame;
    g_bus.bus.allocate_frame = bcmf_sdpcm_alloc_frame;
    g_bus.bus.free_frame     = bcmf_sdpcm_free_frame;
    g_dev.control_mutex.count = 1;
    list_initialize(&g_bus.tx_queue);
    list_initialize(&g_bus.rx_queue);
    bcmf_initialize_interface_frames();
    for (i = 0; i < BCMF_EVENT_COUNT; i++) {
        (void)bcmf_event_register(&g_dev, on_event, i);
    }
}

uintptr_t ref_buffer(void)
{
    bcmf_interface_frame_t *f = bcmf_interface_allocate_frame(&g_dev, false, false);
    uintptr_t               a = (uintptr_t)f->data;

    bcmf_interface_free_frame(&g_dev, f);
    return a;
}

const char *ref_state(bench_kind_t k, uint32_t sent)
{
    bcmf_interface_frame_t *f[CONFIG_IEEE80211_BROADCOM_FRAME_POOL_SIZE];
    int                     i;
    int                     n = 0;

    if (g_bus.tx_seq != (uint8_t)sent) return "Sendenummer passt nicht zur Zahl der Sendungen";
    if (!list_is_empty(&g_bus.tx_queue) || g_bus.tx_queue_count != 0) return "Sendeschlange nicht leer";
    if (!list_is_empty(&g_bus.rx_queue)) return "Empfangsschlange nicht leer";
    if (g_dev.control_mutex.count != 1 || g_dev.control_timeout.count != 0) return "Semaphor nicht in Ruhelage";
    if (g_bus.queue_lock.held != 0 || g_bus.rx_waiting) return "Sperre gehalten oder Puffer fehlte";
    if (k == LOAD_CONTROL && g_dev.control_pending) return "Anfrage noch offen";
    for (i = 0; i < CONFIG_IEEE80211_BROADCOM_FRAME_POOL_SIZE; i++) {
        f[i] = bcmf_interface_allocate_frame(&g_dev, false, false);
        n += f[i] != NULL;
    }
    while (i-- > 0) {                           /* rueckwaerts: Reihenfolge der freien Puffer bleibt erhalten */
        if (f[i] != NULL) bcmf_interface_free_frame(&g_dev, f[i]);
    }
    g_bus.rx_waiting = false;
    return n == CONFIG_IEEE80211_BROADCOM_FRAME_POOL_SIZE ? NULL : "Rahmenpuffer verloren";
}

void ref_diag_frame(uint32_t n)
{
    while (n-- > 0) {
        bcmf_interface_free_frame(&g_dev, bcmf_interface_allocate_frame(&g_dev, false, false));
    }
}

void ref_diag_malloc(uint32_t n)
{
    while (n-- > 0) {
        void *volatile p = malloc(64);

        free(p);
    }
}

uint32_t ref_pass(bench_kind_t k, bench_case_t *c, uint32_t n)
{
    uint32_t i;
    uint32_t ok = 0;

    for (i = 0; i < n; i++, c++) {
        g_bus.max_seq = (uint8_t)(g_bus.tx_seq + 1u);
        if (k == LOAD_CONTROL) {
            uint32_t len = c->len;

            g_case = c;
            g_dev.control_reqid &= 0x3FFFu;
            if (!c->set) {
                /* GET: NuttX sendet den Puffer des Aufrufers mit und schreibt die Antwort hinein */
                ok += bcmf_cdc_iovar_request(&g_dev, 0, false, (char *)c->name, ref_answer, &len) == 0;
            } else {
                ok += bcmf_cdc_iovar_request(&g_dev, 0, true, (char *)c->name, c->data, &len) == 0;
            }
        } else if (k == LOAD_TX) {
            struct bcmf_frame_s *f = bcmf_bdc_allocate_frame(&g_dev, c->len, false);

            if (f != NULL) {
                memcpy(f->data, c->data, c->len);
                ok += bcmf_bdc_transmit_frame(&g_dev, f) == 0 && bcmf_sdpcm_sendframe(&g_dev) == 0;
            }
        } else {
            int rc;

            g_dev.control_reqid = 0x1234u;
            g_dev.control_pending = true;
            g_dev.control_rxdata = NULL;
            g_dev.control_timeout.count = 0;
            g_from = c->rx;
            rc = bcmf_sdpcm_readframe(&g_dev);
            if (rc == 0 && !list_is_empty(&g_bus.rx_queue)) {
                struct bcmf_frame_s *f = bcmf_bdc_rx_frame(&g_dev);

                if (f != NULL) {
                    bcmf_sdpcm_free_frame(&g_dev, f);
                } else {
                    rc = -EINVAL;
                }
            }
            ok += rc == 0;
        }
    }
    return ok;
}
