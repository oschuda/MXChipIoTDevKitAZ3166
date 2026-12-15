/*
 * sim_nuttx.c - Betriebssystem- und SDIO-Ersatz, der den unveraenderten NuttX-Treiber
 * (bcmf_sdio, bcmf_core, bcmf_driver, bcmf_sdpcm, bcmf_cdc, bcmf_bdc, bcmf_interface, bcmf_chip_43362)
 * gegen den simulierten Chip laufen laesst. Eigener Code.
 *
 * Der Bus-Thread von NuttX laeuft als Koroutine (ucontext). Die Zeit laeuft nur, wenn gewartet wird.
 */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>

#include <nuttx/config.h>
#include <nuttx/signal.h>
#include <nuttx/kthread.h>
#include <nuttx/wireless/ieee80211/bcmf_board.h>
#include "bcmf_driver.h"
#include "bcmf_sdio.h"
#include "bcmf_interface.h"
#include "sim_nuttx.h"

int bcmf_wl_active(struct bcmf_dev_s *priv, bool active);

static chip_sim_t        *g_s;
static struct bcmf_dev_s *g_priv;
static struct sdio_dev_s  g_sdio;
static uint32_t           g_now = 1000;
static int                g_power, g_reset;
static int              (*g_irq)(void *);
static void              *g_irq_arg;

uint8_t       bcm43362_firmware_image[213760];
unsigned int  bcm43362_firmware_image_len;
char          bcm43362_nvram_image[4096];
unsigned int  bcm43362_nvram_image_len;

/* --- Koroutine fuer den Bus-Thread --- */

static ucontext_t g_main, g_thr;
static char       g_stack[256 * 1024];
static int        g_in_thread;
static int        g_has_thread;
static int      (*g_entry)(int, char **);
static char       g_arg1[64];

static void trampoline(void)
{
    char *argv[3] = { "bcmf", g_arg1, NULL };

    (void)g_entry(2, argv);
    abort();                                    /* der Bus-Thread endet nie */
}

int kthread_create(const char *name, int prio, int stack, int (*entry)(int, char **), char *const argv[])
{
    (void)name; (void)prio; (void)stack;
    g_entry = entry;
    strncpy(g_arg1, argv[0], sizeof g_arg1 - 1);
    if (getcontext(&g_thr) != 0) abort();
    g_thr.uc_stack.ss_sp = g_stack;
    g_thr.uc_stack.ss_size = sizeof g_stack;
    g_thr.uc_link = NULL;
    makecontext(&g_thr, trampoline, 0);
    g_has_thread = 1;
    return 1;
}

/* Eine Millisekunde vergeht: Chip, Interrupt, dann der Bus-Thread bis zu seinem naechsten Warten. */
static void tick(void)
{
    if (g_in_thread) {
        if (swapcontext(&g_thr, &g_main) != 0) abort();
        return;
    }
    g_now++;
    chip_sim_time(g_s, g_now);
    if (g_irq != NULL && chip_sim_irq(g_s)) {
        g_irq(g_irq_arg);
    }
    if (g_has_thread) {
        g_in_thread = 1;
        if (swapcontext(&g_main, &g_thr) != 0) abort();
        g_in_thread = 0;
    }
}

int nxsched_usleep(unsigned long us)
{
    uint32_t t0 = g_now;
    uint32_t ms = (uint32_t)((us + 999u) / 1000u);

    while (g_now - t0 < ms) tick();
    return 0;
}

int nxsem_init(sem_t *s, int shared, unsigned int v) { (void)shared; s->count = (int)v; return 0; }
int nxsem_destroy(sem_t *s) { (void)s; return 0; }
int nxmutex_init(mutex_t *m) { m->held = 0; return 0; }
int nxsem_post(sem_t *s) { s->count++; return 0; }
int nxsem_get_value(sem_t *s, int *v) { *v = s->count; return 0; }
int nxsem_trywait(sem_t *s) { if (s->count <= 0) return -EAGAIN; s->count--; return 0; }
int nxsem_wait_uninterruptible(sem_t *s)
{
    while (s->count <= 0) tick();
    s->count--;
    return 0;
}
int nxsem_tickwait_uninterruptible(sem_t *s, uint32_t ticks)
{
    uint32_t t0 = g_now;

    while (s->count <= 0) {
        if (g_now - t0 >= ticks) return -ETIMEDOUT;
        tick();
    }
    s->count--;
    return 0;
}

/* --- Platine und SDIO --- */

static void power_lines(void) { (void)chip_sim_power(g_s, g_power && !g_reset); }
void bcmf_board_initialize(int minor) { (void)minor; }
void bcmf_board_power(int minor, bool p) { (void)minor; g_power = p; power_lines(); }
void bcmf_board_reset(int minor, bool r) { (void)minor; g_reset = r; power_lines(); }
void bcmf_board_setup_oob_irq(int minor, int (*f)(void *), void *arg) { (void)minor; g_irq = f; g_irq_arg = arg; }

int sdio_io_rw_direct(struct sdio_dev_s *d, bool wr, uint8_t fn, uint32_t addr, uint8_t in, uint8_t *out)
{
    (void)d;
    return (wr ? chip_sim_write(g_s, fn, addr, &in, 1) : chip_sim_read(g_s, fn, addr, out, 1)) == 0 ? 0 : -EIO;
}

int sdio_io_rw_extended(struct sdio_dev_s *d, bool wr, uint8_t fn, uint32_t addr, bool inc,
                        uint8_t *buf, unsigned int blocklen, unsigned int nblocks)
{
    uint32_t len = nblocks != 0 ? blocklen * nblocks : blocklen;

    (void)d; (void)inc;
    return (wr ? chip_sim_write(g_s, fn, addr, buf, len) : chip_sim_read(g_s, fn, addr, buf, len)) == 0 ? 0 : -EIO;
}

int sdio_probe(struct sdio_dev_s *d)
{
    int i, rc = 1;

    (void)d;
    for (i = 0; i < 1000 && rc > 0; i++) {
        rc = chip_sim_enumerate(g_s);
        if (rc > 0) tick();
    }
    return rc == 0 ? 0 : -EIO;
}

int sdio_set_blocksize(struct sdio_dev_s *d, uint8_t fn, uint16_t n)
{
    int rc = sdio_io_rw_direct(d, true, 0, fn * 0x100u + 0x10u, (uint8_t)n, NULL);
    return rc != 0 ? rc : sdio_io_rw_direct(d, true, 0, fn * 0x100u + 0x11u, (uint8_t)(n >> 8), NULL);
}

static int set_bit(struct sdio_dev_s *d, uint32_t reg, uint8_t fn)
{
    uint8_t v = 0;
    int     rc = sdio_io_rw_direct(d, false, 0, reg, 0, &v);

    return rc != 0 ? rc : sdio_io_rw_direct(d, true, 0, reg, (uint8_t)(v | (1u << fn)), NULL);
}

int sdio_enable_interrupt(struct sdio_dev_s *d, uint8_t fn) { return set_bit(d, 4, fn); }

int sdio_enable_function(struct sdio_dev_s *d, uint8_t fn)
{
    uint8_t v = 0;
    int     i, rc = set_bit(d, 2, fn);

    for (i = 0; rc == 0 && i < 3000; i++) {
        rc = sdio_io_rw_direct(d, false, 0, 3, 0, &v);
        if (rc == 0 && (v >> fn & 1u) != 0) return 0;
        tick();
    }
    return rc != 0 ? rc : -ETIMEDOUT;
}

/* --- Netzwerkseite --- */

int  bcmf_netdev_register(struct bcmf_dev_s *p) { g_priv = p; return 0; }
void bcmf_netdev_notify_rx(struct bcmf_dev_s *p) { (void)p; }
void bcmf_netdev_notify_tx(struct bcmf_dev_s *p) { (void)p; }

/* --- Schnittstelle --- */

int nx_create(chip_sim_t *s, const uint8_t *fw, uint32_t fw_len, const uint8_t *nv, uint32_t nv_len)
{
    if (fw_len > sizeof bcm43362_firmware_image || nv_len > sizeof bcm43362_nvram_image) return -1;
    memcpy(bcm43362_firmware_image, fw, fw_len);
    bcm43362_firmware_image_len = fw_len;
    memcpy(bcm43362_nvram_image, nv, nv_len);
    bcm43362_nvram_image_len = nv_len;
    g_s = s;
    chip_sim_time(g_s, g_now);
    return bcmf_sdio_initialize(0, &g_sdio);
}

int nx_start(void)
{
    int rc = bcmf_wl_active(g_priv, true);

    if (rc == 0) rc = bcmf_wl_enable(g_priv, true);
    g_priv->bc_bifup = rc == 0;
    return rc;
}

void nx_stop(void)
{
    g_priv->bc_bifup = false;
    (void)bcmf_wl_active(g_priv, false);
}

static int auth_param(int index, int value)
{
    struct iwreq r;

    memset(&r, 0, sizeof r);
    r.u.param.flags = (uint16_t)index;
    r.u.param.value = value;
    return bcmf_wl_set_auth_param(g_priv, &r);
}

int nx_join(const char *ssid, const char *psk)
{
    struct iw_encode_ext *e = calloc(1, sizeof *e + 64);
    struct iwreq          r;
    int                   rc;

    if (e == NULL) return -1;
    rc = auth_param(IW_AUTH_WPA_VERSION, IW_AUTH_WPA_VERSION_WPA2);
    if (rc == 0) rc = auth_param(IW_AUTH_CIPHER_PAIRWISE, IW_AUTH_CIPHER_CCMP);
    memset(&r, 0, sizeof r);
    e->alg = IW_ENCODE_ALG_CCMP;
    e->key_len = (uint16_t)strlen(psk);
    memcpy(e->key, psk, e->key_len);
    r.u.encoding.pointer = e;
    if (rc == 0) rc = bcmf_wl_set_encode_ext(g_priv, &r);
    memset(&r, 0, sizeof r);
    r.u.essid.pointer = (void *)ssid;
    r.u.essid.length = (uint16_t)strlen(ssid);
    r.u.essid.flags = 1;
    if (rc == 0) rc = bcmf_wl_set_ssid(g_priv, &r);
    free(e);
    return rc;
}

int      nx_carrier(void) { return g_priv->bc_dev.carrier; }
uint32_t nx_now(void) { return g_now; }
