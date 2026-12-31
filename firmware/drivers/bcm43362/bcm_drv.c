/* bcm_drv.c - siehe bcm_drv.h */
#include "bcm_drv.h"
#include <string.h>

/* SDIO-Register, Funktion 0 */
#define F0_IOEN        0x02u
#define F0_IORDY       0x03u
#define F0_INTEN       0x04u
#define F0_ABORT       0x06u
#define F0_RES         0x08u         /* in F0_ABORT: SDIO-Seite des Chips zuruecksetzen */
#define F0_SEPINT      0xF2u
/* Funktion 1 */
#define F1_WATERMARK   0x10008u
#define F1_WINDOW      0x1000Au      /* drei Register: Adressbits 15, 16..23, 24..31 */
#define F1_FRAMECTRL   0x1000Du
#define F1_CLOCK       0x1000Eu
#define F1_PULLUP      0x1000Fu
#define F1_RXLEFT_LO   0x1001Bu
#define F1_RXLEFT_HI   0x1001Cu
#define CLK_ALP_REQ    0x29u         /* ALP erzwingen und anfordern, Hardware-Anforderung aus */
#define CLK_ALP_OK     0x40u
#define CLK_HT_REQ     0x12u
#define CLK_HT_OK      0x80u
/* Innerer Bus des Chips */
#define SB_OFFSET      0x7FFFu
#define SB_WORD        0x8000u       /* Kennung fuer 32-Bit-Zugriffe */
#define SB_CHIPID      0x18000000u
#define SB_INTSTATUS   0x18002020u
#define SB_HOSTINTMASK 0x18002024u
#define SB_FUNCINTMASK 0x18002034u
#define SB_MAILBOX     0x18002040u
#define SB_MAILDATA    0x1800204Cu
#define CORE_ARM       0x18103000u
#define CORE_RAM       0x18104000u
#define CORE_IOCTL     0x408u
#define CORE_RESET     0x800u
#define INT_HOST       0x80u
#define INT_ANY        0xF0u         /* alles, was SB_HOSTINTMASK freigibt */

#define CHIP_43362     43362u

#define DRV_MAGIC      0x42433632u

/* --- Startablauf als Tabelle --- */

enum {
    OP_POWER, OP_ENUM, OP_F0, OP_F1, OP_F0_WAIT, OP_F1_WAIT, OP_CHIP, OP_SB, OP_SB8,
    OP_SKIP, OP_IMAGE, OP_FW, OP_VERIFY, OP_NVRAM, OP_TOKEN, OP_CORE_UP, OP_OOB,
#if BCM_NET
    OP_DUMP,
#endif
    OP_DONE
};

typedef struct {
    uint8_t  op;
    uint8_t  err;            /* Fehler bei Fristablauf bzw. Fehlschlag */
    uint16_t ms;             /* Wartezeit danach; bei *_WAIT und ENUM die Frist */
    uint32_t addr;
    uint32_t val;            /* Wert, Maske oder Zahl der zu ueberspringenden Schritte */
} op_t;

/* Kern anhalten. Die ersten drei Schritte entfallen, wenn er schon im Reset ist. */
#define CORE_STOP(c) \
    { OP_SKIP, 0, 10, (c) + CORE_RESET, 3u }, \
    { OP_SB,   0, 0,  (c) + CORE_IOCTL, 3u }, \
    { OP_SB,   0, 1,  (c) + CORE_RESET, 1u }, \
    { OP_SB,   0, 1,  (c) + CORE_IOCTL, 3u }
#define CORE_START(c) \
    CORE_STOP(c), \
    { OP_SB,   0, 1,  (c) + CORE_RESET, 0u }, \
    { OP_SB,   0, 1,  (c) + CORE_IOCTL, 1u }

#define BOOT_ON 2u             /* Zeile "Einschalten" */

static const op_t k_boot[] = {
    { OP_IMAGE,   BCM_ERR_IMAGE, 0,    0, 0 },
    { OP_POWER,   0,             10,   0, 0 },
    { OP_POWER,   0,             10,   0, 1 },
    { OP_ENUM,    BCM_ERR_ENUM,  1000, 0, 0 },
    { OP_F0,      0, 0, 0x010u, 64u }, { OP_F0, 0, 0, 0x011u, 0u },       /* Blockgroesse 64 je Funktion */
    { OP_F0,      0, 0, 0x110u, 64u }, { OP_F0, 0, 0, 0x111u, 0u },
    { OP_F0,      0, 0, 0x210u, 64u }, { OP_F0, 0, 0, 0x211u, 0u },
    { OP_F0,      0, 0, F0_INTEN, 0x07u },
    { OP_F0,      0, 0, F0_IOEN,  0x02u },
    { OP_F0_WAIT, BCM_ERR_FN1,   1000, F0_IORDY, 0x02u },
    { OP_F1,      0, 0, F1_CLOCK, CLK_ALP_REQ },
    { OP_F1_WAIT, BCM_ERR_ALP,   100,  F1_CLOCK, CLK_ALP_OK },
    { OP_F1,      0, 0, F1_CLOCK,  0u },
    { OP_F1,      0, 0, F1_PULLUP, 0u },
    { OP_CHIP,    BCM_ERR_CHIP,  0,    SB_CHIPID, CHIP_43362 },
    CORE_STOP(CORE_ARM),
#if BCM_NET
    { OP_DUMP,    0,             0,    0, 0 },                          /* nur nach einem Ausfall, sonst ohne Wirkung */
#endif
    CORE_START(CORE_RAM),
    { OP_FW,      0,             0,    0, 0 },
    { OP_VERIFY,  BCM_ERR_VERIFY, 0,   0, 0 },
    { OP_NVRAM,   0,             0,    0, 0 },
    { OP_TOKEN,   0,             10,   0, 0 },
    CORE_START(CORE_ARM),
    { OP_CORE_UP, BCM_ERR_CORE,  100,  CORE_ARM, 0 },
    { OP_F0,      0, 0, F0_IOEN, 0x06u },
    { OP_F0_WAIT, BCM_ERR_FN2,   3000, F0_IORDY, 0x04u },
    { OP_OOB,     0, 0, F0_SEPINT, 0x07u },
    { OP_F1,      0, 0, F1_CLOCK, CLK_HT_REQ },
    { OP_F1_WAIT, BCM_ERR_HT,    2000, F1_CLOCK, CLK_HT_OK },
    { OP_SB,      0, 0, SB_HOSTINTMASK, 0xF0u },
    { OP_SB8,     0, 0, SB_FUNCINTMASK, 0x02u },
    { OP_F1,      0, 0, F1_WATERMARK,   8u },
    { OP_DONE,    0, 0, 0, 0 }
};

/* --- Anfragen: Reihenfolge = Ablauf --- */

enum {
    C_NONE = 0,
    C_TXGLOM, C_PM, C_GMODE, C_INFRA, C_ROAM, C_EAPVER, C_VERSION, C_EVENTS,
    C_MAC, C_MAC_READ,                          /* nur mit eigener MAC-Adresse (Netzbetrieb), vor dem Funk */
    C_COUNTRY, C_COUNTRY_READ, C_TXPOWER, C_TXPOWER_READ,
    C_RADIO_UP, C_TXPOWER_CHECK,                /* Funk erst nach bestaetigtem Land und bestaetigter Leistung */
    C_CONFIG_END,
#if BCM_HOST_WPA2
    J_SUP_WPA, J_WPAIE, J_WPA_AUTH, J_WSEC, J_AUTH, J_DISASSOC, J_SSID,
    J_BSSID, K_PTK, K_GTK,                      /* nach der Anmeldung am Netz; Schluessel auch spaeter im Betrieb */
#else
    J_SUP_WPA, J_WPA_AUTH, J_WSEC, J_AUTH, J_DISASSOC, J_PMK, J_SSID,
#endif
    J_END,
    L_DISASSOC,
    P_VERSION, P_MAC, P_RADIO,                  /* Abfragemodus: nur Lesebefehle */
    P_END,
    S_OFF_BEFORE, S_ON, S_PASSIVE, S_ESCAN, S_DOWN, S_OFF_AFTER,    /* Suchmodus, zusaetzlich zu C_... */
    N_MAC, N_CHECK,                             /* Netzbetrieb: MAC-Adresse nach C_TXPOWER_CHECK, Nachfrage im Betrieb */
    N_RSSI,                                     /* Netzbetrieb: Empfangspegel */
    N_TXSET, N_TXGET,                           /* Netzbetrieb: Obergrenze der Sendeleistung im Betrieb aendern und zuruecklesen */
    N_MCAST                                     /* Netzbetrieb: Multicast-Adressen fuer IPv6, nach N_MAC */
};

#define EV_SET_SSID     0u
#define EV_DEAUTH       5u
#define EV_DEAUTH_IND   6u
#define EV_DISASSOC     11u
#define EV_DISASSOC_IND 12u
#define EV_LINK         16u
#define EV_PSK_SUP      46u
#define EV_ESCAN        69u
#define ESCAN_PARTIAL   8u
#define ESCAN_LEN       74u
#if BCM_HOST_WPA2
#define KEY_LEN         164u                    /* Aufbau eines Schluessels fuer "wsec_key" */
#define REQ_MAX         KEY_LEN
#else
#define REQ_MAX         76u                     /* groesste Nutzlast einer Anfrage, auf 4 Byte gerundet */
#endif
#define SUP_OTHER       512u

static const uint8_t k_events[] = {
    EV_SET_SSID, EV_DEAUTH, EV_DEAUTH_IND, EV_DISASSOC, EV_DISASSOC_IND, EV_LINK
#if !BCM_HOST_WPA2
    , EV_PSK_SUP
#endif
};

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Laenge auf eine fuer den Bus gueltige Transferlaenge aufrunden: ab 64 ganze Bloecke, sonst Zweierpotenz */
static uint32_t bus_len(uint32_t n)
{
    uint32_t p = 4u;

    if (n >= 64u) {
        return (n + 63u) & ~63u;
    }
    while (p < n) {
        p <<= 1;
    }
    return p;
}

static uint32_t nvram_size(const bcm_drv_t *d) { return (d->cfg.nvram_len + 63u) & ~63u; }

#if BCM_HOST_WPA2
/* Sitzung beendet: alle Schluessel weg. Der PMK bleibt fuer das naechste Verbinden. */
static void wipe_psk(bcm_drv_t *d)
{
    wpa2_stop(&d->wpa);
    sys_wipe(d->eap, sizeof d->eap);
    d->eap_len = d->eap_early = d->keys = d->bssid_ok = 0u;
}
#else
static void wipe_psk(bcm_drv_t *d) { memset(d->psk, 0, sizeof d->psk); }
#endif

static int failed(const bcm_drv_t *d) { return d->state >= BCM_ST_FAILED; }

/* Auftraege verwerfen */
static void rest(bcm_drv_t *d, bcm_state_t st, bcm_err_t e)
{
    d->state = st;
    d->err = e;
    d->cmd = C_NONE;
    d->join_pending = 0u;
    d->leave_pending = 0u;
    d->join_rc = -1;
#if BCM_NET
    d->rec_wait = d->rec_tries = d->rec_row = d->mail_due = 0u;
    d->flush = d->look = 0u;
    d->post = 0u;
    d->tx_read = 0u;
#endif
    wipe_psk(d);
}

/* ... und Chip aus */
static void stop(bcm_drv_t *d, bcm_state_t st, bcm_err_t e)
{
    (void)d->bus.power(d->bus.ctx, 0);
    rest(d, st, e);
}

#if BCM_NET
/* Der Chip lief und ist ausgefallen: noch nicht ausschalten, sondern seine SDIO-Seite zuruecksetzen und neu anmelden. Danach
 * laeuft die Starttabelle ab "Einschalten" bis OP_DUMP. Ein Fehler dabei zaehlt nicht als weiterer Ausfall. */
static void post_begin(bcm_drv_t *d)
{
    uint8_t res = F0_RES;

    memset(&d->dump, 0, sizeof d->dump);
    (void)d->bus.write(d->bus.ctx, 0u, F0_ABORT, &res, 1u);     /* ohne Antwort geht es trotzdem weiter */
    d->post = 1u;
    d->pc = BOOT_ON;
    d->fresh = 1u;
    d->hold = 0u;
    d->window_ok = 0u;
}

static void post_end(bcm_drv_t *d)
{
    if (d->dump.fresh == 0u) {
        d->dump.st = 4u;
        d->dump.step = d->pc;
        d->dump.fresh = 1u;
    }
    (void)d->bus.power(d->bus.ctx, 0);
    d->post = 0u;
}
#endif

/* Ausfall des Chips: zaehlen und entscheiden, ob ein weiterer Start erlaubt bleibt */
static void fail(bcm_drv_t *d, bcm_err_t e)
{
#if BCM_NET
    uint8_t ran = (uint8_t)(d->cfg.net && d->state > BCM_ST_BOOT);

    if (d->post != 0u) {
        post_end(d);
        return;
    }
#endif
    d->fail_step = d->cmd != C_NONE ? d->cmd : d->ans_step;
    d->fail_total++;
    d->fail_err = e;
    d->fail_state = d->state;
    if (d->state < BCM_ST_READY) {
        d->start_fails++;
    }
    d->fails++;
    if (d->start_fails >= BCM_LOCK_STARTS) {
        d->lock = BCM_LOCK_START;
    } else if (d->fails >= BCM_LOCK_FAILS) {
        d->lock = BCM_LOCK_UNSTABLE;
    }
#if BCM_NET
    if (ran && d->lock == BCM_LOCK_NONE) {
        rest(d, BCM_ST_FAILED, e);
        post_begin(d);
        return;
    }
#endif
    stop(d, d->lock != BCM_LOCK_NONE ? BCM_ST_LOCKED : BCM_ST_FAILED, e);
}

#if BCM_NET
static void join_reason(bcm_drv_t *d, bcm_join_err_t e) { d->join_err = e; }
#else
#define join_reason(d, e) ((void)0)
#endif

/* --- Registerzugriffe --- */

static int f_write(bcm_drv_t *d, uint8_t fn, uint32_t addr, uint32_t val)
{
    uint8_t b = (uint8_t)(val & 0xFFu);

    return d->bus.write(d->bus.ctx, fn, addr, &b, 1u);
}

static int sb_window(bcm_drv_t *d, uint32_t addr)
{
    uint32_t i;

    for (i = 1u; i < 4u; i++) {
        uint32_t part = (addr >> (8u * i)) & (i == 1u ? 0x80u : 0xFFu);

        if (!d->window_ok || ((d->window >> (8u * i)) & 0xFFu) != part) {
            if (f_write(d, 1u, F1_WINDOW + i - 1u, part) != 0) {
                d->window_ok = 0u;
                return -1;
            }
        }
    }
    d->window = addr & ~SB_OFFSET;
    d->window_ok = 1u;
    return 0;
}

static int sb_write(bcm_drv_t *d, uint32_t addr, uint32_t val)
{
    uint8_t b[4];

    wr32(b, val);
    if (sb_window(d, addr) != 0) {
        return -1;
    }
    return d->bus.write(d->bus.ctx, 1u, (addr & SB_OFFSET) | SB_WORD, b, 4u);
}

static int sb_read(bcm_drv_t *d, uint32_t addr, uint32_t *val)
{
    uint8_t b[4] = { 0 };

    if (sb_window(d, addr) != 0 ||
        d->bus.read(d->bus.ctx, 1u, (addr & SB_OFFSET) | SB_WORD, b, 4u) != 0) {
        return -1;
    }
    *val = rd32(b);
    return 0;
}

/* --- Chipstart --- */

static void boot_begin(bcm_drv_t *d)
{
    d->state = BCM_ST_BOOT;
    d->err = BCM_ERR_NONE;
    d->pc = 0u;
    d->fresh = 1u;
    d->hold = 0u;
    d->pos = 0u;
    d->window_ok = 0u;
    memset(&d->link, 0, sizeof d->link);
    d->cmd = C_NONE;
    d->rx_more = 0u;
    d->bus_errs = 0u;
    d->rx_errs = 0u;
    d->abort_due = 0u;
    d->leave_pending = 0u;
    d->assoc = 0u;
    d->keyed = 0u;
    d->ssid_sent = 0u;
    d->ready_seen = 0u;
    d->fail_step = d->ans_step = d->scan_run = 0u;
    d->ans_status = d->ans_value = d->scan_status = 0u;
    memset(d->scan_n, 0, sizeof d->scan_n);
    d->starts++;
#if BCM_NET
    d->post = 0u;
#endif
    memset(d->version, 0, sizeof d->version);
}

static int image_ok(const bcm_drv_t *d)
{
    const bcm_config_t *c = &d->cfg;

    return c->fw != NULL && c->nvram != NULL && c->fw_len != 0u && c->nvram_len != 0u &&
           c->nvram_len <= BCM_NVRAM_MAX && c->fw_len <= BCM_RAM_SIZE - 4u - nvram_size(d);
}

/* Ein Stueck Firmware schreiben oder zuruecklesen. Rueckgabe: 0 weiter, 1 fertig, -1 Bus, -2 ungleich. */
static int fw_chunk(bcm_drv_t *d, int verify)
{
    const uint8_t *src = d->cfg.fw + d->pos;
    uint32_t       n = d->cfg.fw_len - d->pos;
    uint32_t       max = verify ? 1024u : BCM_UPLOAD_CHUNK;

    if (n > max) {
        n = max;
    } else if (n >= 64u) {
        n &= ~63u;                              /* ganze Bloecke, der Rest folgt einzeln */
    }
    if (sb_window(d, d->pos) != 0) {
        return -1;
    }
    if (verify) {
        if (d->bus.read(d->bus.ctx, 1u, d->pos & SB_OFFSET, d->buf, bus_len(n)) != 0) {
            return -1;
        }
        if (memcmp(d->buf, src, n) != 0) {
            return -2;
        }
    } else {
        if (n < 64u) {                          /* Rest mit Nullen auffuellen, nicht ueberlesen */
            memset(d->buf, 0, 64u);
            memcpy(d->buf, src, n);
            src = d->buf;
        }
        if (d->bus.write(d->bus.ctx, 1u, d->pos & SB_OFFSET, src, bus_len(n)) != 0) {
            return -1;
        }
    }
    d->pos += n;
    return d->pos >= d->cfg.fw_len ? 1 : 0;
}

static int nvram_chunk(bcm_drv_t *d)
{
    uint32_t size = nvram_size(d);
    uint32_t addr = BCM_RAM_SIZE - 4u - size + d->pos;
    uint32_t n = size - d->pos;
    uint32_t have;

    if (n > 1024u) {
        n = 1024u;
    }
    have = d->pos < d->cfg.nvram_len ? d->cfg.nvram_len - d->pos : 0u;
    if (have > n) {
        have = n;
    }
    memset(d->buf, 0, n);
    memcpy(d->buf, d->cfg.nvram + d->pos, have);
    if (sb_window(d, addr) != 0 ||
        d->bus.write(d->bus.ctx, 1u, addr & SB_OFFSET, d->buf, n) != 0) {
        return -1;
    }
    d->pos += n;
    return d->pos >= size ? 1 : 0;
}

#if BCM_NET
/* n Byte aus dem RAM des Chips, n hoechstens 64 oder auf 64 ausgerichtet hoechstens 128. Liest ganze Bloecke. */
static int ram_get(bcm_drv_t *d, uint32_t addr, uint8_t *dst, uint32_t n)
{
    while (n != 0u) {
        uint32_t base = addr & ~63u;
        uint32_t part = 64u - (addr - base);

        if (part > n) {
            part = n;
        }
        if (sb_window(d, base) != 0 || d->bus.read(d->bus.ctx, 1u, base & SB_OFFSET, d->buf, 64u) != 0) {
            return -1;
        }
        memcpy(dst, d->buf + (addr - base), part);
        dst += part;
        addr += part;
        n -= part;
    }
    return 0;
}

static int ram_has(uint32_t addr, uint32_t n) { return addr != 0u && addr < BCM_RAM_SIZE && n <= BCM_RAM_SIZE - addr; }

static void ram_words(uint32_t *w, const uint8_t *b, uint32_t n)
{
    for (; n != 0u; n--, b += 4) {
        *w++ = rd32(b);
    }
}

static char log_char(uint8_t c) { return c >= 32u && c < 127u ? (char)c : c == (uint8_t)'\n' ? '\n' : '.'; }

/* Hinterlassenschaft des Chips lesen, je Aufruf ein Stueck. 0 weiter, 1 fertig */
static int dump_step(bcm_drv_t *d)
{
    bcm_dump_t *u = &d->dump;
    uint8_t     b[80];
    uint32_t    i, n, at;
    int         rc = 0;

    switch (d->pos++) {
    case 0u:
        rc = ram_get(d, BCM_RAM_SIZE - 4u, b, 4u);
        u->ptr = rc == 0 ? rd32(b) : 0u;
        /* Nach dem Laden steht dort das Laengenwort des NVRAM (groesser als das RAM), erst die laufende Firmware ersetzt es */
        if (rc == 0 && ((u->ptr & 3u) != 0u || !ram_has(u->ptr, 24u))) {
            u->st = 1u;
        }
        break;
    case 1u:
        rc = ram_get(d, u->ptr, b, 24u);
        if (rc == 0) {
            ram_words(u->sh, b, 6u);
            if ((u->sh[0] & 0xFFu) > 3u || (u->sh[0] >> 16) != 0u) {
                u->st = 1u;                     /* kein solcher Datenblock */
            }
        }
        break;
    case 2u:
        if ((u->sh[0] & 0x400u) != 0u && ram_has(u->sh[1], 80u)) {
            rc = ram_get(d, u->sh[1], b, 80u);
            if (rc == 0) {
                ram_words(u->trap, b, 20u);
            }
        }
        break;
    case 3u:
        if ((u->sh[0] & 0x200u) != 0u && ram_has(u->sh[2], sizeof u->expr)) {
            rc = ram_get(d, u->sh[2], b, sizeof u->expr);
            for (i = 0u; rc == 0 && i + 1u < sizeof u->expr && b[i] != 0u; i++) {
                u->expr[i] = log_char(b[i]);
            }
        }
        break;
    case 4u:
        if (ram_has(u->sh[5], 20u)) {
            rc = ram_get(d, u->sh[5] + 8u, b, 12u);
            if (rc == 0) {
                ram_words(u->log, b, 3u);
            }
        }
        if (u->log[1] < 64u || !ram_has(u->log[0], u->log[1]) || u->log[2] > u->log[1]) {
            u->log[1] = 0u;                     /* kein Protokoll */
        }
        break;
    default:
        n = u->log[1] < BCM_DUMP_LOG ? u->log[1] : BCM_DUMP_LOG;
        if (u->got >= n) {
            u->st = 2u;
            break;
        }
        at = (u->log[2] + u->log[1] - n + u->got) % u->log[1];                 /* aeltestes Zeichen zuerst */
        n -= u->got;
        if (n > u->log[1] - at) {
            n = u->log[1] - at;
        }
        if (n > 64u) {
            n = 64u;
        }
        rc = ram_get(d, u->log[0] + at, b, n);
        for (i = 0u; rc == 0 && i < n; i++) {
            if (b[i] != 0u && b[i] != (uint8_t)'\r') {
                u->text[u->n++] = log_char(b[i]);
            }
        }
        u->got += n;
        break;
    }
    if (rc != 0) {
        u->st = 3u;
        u->step = d->pos;
    }
    if (u->st == 0u) {
        return 0;
    }
    u->fresh = 1u;
    return 1;
}
#endif

static void boot_step(bcm_drv_t *d, uint32_t now)
{
    const op_t *o = &k_boot[d->pc];
    uint8_t     b = 0u;
    uint32_t    v = 0u;
    uint32_t    skip = 0u;
    int         rc = 0;
    int         wait = 0;

    if (d->hold) {
        if (now - d->t_mark <= o->ms) {         /* "<=": die Wartezeit wird nie unterschritten */
            return;
        }
        d->hold = 0u;
        d->pc++;
        d->fresh = 1u;
        o = &k_boot[d->pc];
    }
    if (d->fresh) {
        d->fresh = 0u;
        d->t_mark = now;
        d->pos = 0u;
    }

    switch (o->op) {
    case OP_IMAGE:
        if (!image_ok(d)) {
            fail(d, BCM_ERR_IMAGE);
            return;
        }
        break;
    case OP_POWER:
#if BCM_NET
        if (d->post != 0u) {
            rc = d->bus.power(d->bus.ctx, 2);
            break;
        }
#endif
        rc = d->bus.power(d->bus.ctx, (int)o->val);
        break;
    case OP_ENUM:
        rc = d->bus.enumerate(d->bus.ctx);
        if (rc < 0) {
            fail(d, BCM_ERR_ENUM);
            return;
        }
        wait = rc != 0;
        rc = 0;
        break;
    case OP_F0:
        rc = f_write(d, 0u, o->addr, o->val);
        break;
    case OP_F1:
        rc = f_write(d, 1u, o->addr, o->val);
        break;
    case OP_OOB:
        if (d->cfg.oob_irq) {
            rc = f_write(d, 0u, o->addr, o->val);
        }
        break;
    case OP_F0_WAIT:
    case OP_F1_WAIT:
        rc = d->bus.read(d->bus.ctx, (uint8_t)(o->op == OP_F1_WAIT), o->addr, &b, 1u);
        wait = (b & o->val) == 0u;
        break;
    case OP_CHIP:
        rc = sb_read(d, o->addr, &v);
        if (rc == 0 && (v & 0xFFFFu) != o->val) {
            fail(d, BCM_ERR_CHIP);
            return;
        }
        break;
    case OP_SB:
        rc = sb_write(d, o->addr, o->val);
        if (rc == 0 && o->addr >= CORE_ARM) {
            rc = sb_read(d, o->addr, &v);       /* Kernregister: zuruecklesen, damit der Wert ankommt */
        }
        break;
    case OP_SB8:
        b = (uint8_t)o->val;
        rc = sb_window(d, o->addr);
        if (rc == 0) {
            rc = d->bus.write(d->bus.ctx, 1u, o->addr & SB_OFFSET, &b, 1u);
        }
        break;
    case OP_SKIP:
        rc = sb_read(d, o->addr, &v);
        if ((v & 1u) != 0u) {
            skip = o->val;
        }
        break;
#if BCM_NET
    case OP_DUMP:
        if (d->post != 0u) {
            if (dump_step(d) != 0) {
                post_end(d);
            }
            return;
        }
        break;
#endif
    case OP_FW:
        if (d->pos == 0u) {
            d->uploads++;
        }
        rc = fw_chunk(d, 0);
        wait = rc == 0;
        break;
    case OP_VERIFY:
        rc = d->cfg.verify ? fw_chunk(d, 1) : 1;
        if (rc == -2) {
            fail(d, BCM_ERR_VERIFY);
            return;
        }
        wait = rc == 0;
        break;
    case OP_NVRAM:
        rc = nvram_chunk(d);
        wait = rc == 0;
        break;
    case OP_TOKEN:
        v = nvram_size(d) / 4u;
        rc = sb_write(d, BCM_RAM_SIZE - 4u, (~v << 16) | v);
        break;
    case OP_CORE_UP:
        rc = sb_read(d, o->addr + CORE_IOCTL, &v);
        wait = (v & 3u) != 1u;
        if (rc == 0 && !wait) {
            rc = sb_read(d, o->addr + CORE_RESET, &v);
            wait = (v & 1u) != 0u;
        }
        break;
    default:                                    /* OP_DONE */
        d->state = BCM_ST_CONFIG;
        d->cmd = d->cfg.probe ? P_VERSION : C_TXGLOM;
        d->cmd_fresh = 1u;
        d->t_poll = now;
        d->rx_more = 1u;
        return;
    }

    if (rc < 0) {
        fail(d, BCM_ERR_BUS);
        return;
    }
    if (wait) {
        if (o->err != 0u && o->op != OP_VERIFY && now - d->t_mark > o->ms) {
            fail(d, (bcm_err_t)o->err);
        }
        return;
    }
    if (skip != 0u) {
        d->pc = (uint8_t)(d->pc + skip);
        d->fresh = 1u;
        return;
    }
    d->t_mark = now;
    if (o->ms != 0u && o->op != OP_ENUM && o->op != OP_F0_WAIT && o->op != OP_F1_WAIT &&
        o->op != OP_CORE_UP) {
        d->hold = 1u;
        return;
    }
    d->pc++;
    d->fresh = 1u;
}

/* --- Anfragen --- */

/* Fuellt r und p fuer die Anfrage d->cmd. p hat Platz fuer REQ_MAX Byte. */
static void make_request(const bcm_drv_t *d, bcm_request_t *r, uint8_t *p)
{
    uint32_t i;

    memset(r, 0, sizeof *r);
    memset(p, 0, REQ_MAX);
    r->set = 1u;
    r->data = p;
    r->data_len = 4u;
    switch (d->cmd) {
    case C_TXGLOM:   r->name = "bus:txglom"; break;
    case C_PM:       r->cmd = 86u; break;                       /* Stromsparen aus */
    case C_GMODE:    r->cmd = 110u; p[0] = 1u; break;
    case C_INFRA:    r->cmd = 20u; p[0] = 1u; break;
    case C_ROAM:     r->name = "roam_off"; p[0] = 1u; break;
    case C_EAPVER:   r->name = "bsscfg:sup_wpa2_eapver"; r->data_len = 8u; wr32(p + 4, 0xFFFFFFFFu); break;
    case P_VERSION:
    case C_VERSION:  r->name = "ver"; r->set = 0u; r->data_len = 64u; break;
    case C_EVENTS:
        r->name = "event_msgs";
        r->data_len = BCM_EVENT_MASK_LEN;
        if (d->cfg.scan_only) {
            (void)bcm_event_mask_set(p, EV_ESCAN);
            break;
        }
        for (i = 0u; i < sizeof k_events; i++) {
            (void)bcm_event_mask_set(p, k_events[i]);
        }
        break;
#if BCM_NET
    case C_MAC:      r->name = "cur_etheraddr"; r->data_len = 6u; memcpy(p, d->cfg.mac, 6u); break;
    case C_MAC_READ: r->name = "cur_etheraddr"; r->set = 0u; r->data_len = 6u; break;
#endif
    case C_COUNTRY:  r->name = "country"; p[0] = (uint8_t)d->cfg.country[0]; p[1] = (uint8_t)d->cfg.country[1]; break;
    case C_COUNTRY_READ: r->name = "country"; r->set = 0u; break;
    /* Viertel-dBm. Bit 31 ("override") bleibt immer 0: Es hebt vermutlich Grenzen der Firmware auf. */
#if BCM_NET
    case N_TXSET:
#endif
    case C_TXPOWER:  r->name = "qtxpower"; wr32(p, d->tx_qdbm); break;
#if BCM_NET
    case N_RSSI:     r->cmd = 127u; r->set = 0u; break;
    case N_MCAST:                               /* Aufbau: Linux brcmfmac v6.6, _brcmf_set_multicast_list */
        r->name = "mcast_list";
        r->data_len = 16u;
        wr32(p, 2u);
        p[4] = p[5] = p[10] = p[11] = 0x33u;
        p[9] = 1u;                              /* ff02::1 */
        p[12] = 0xFFu;                          /* ff02::1:ffxx:xxxx, dieselben drei Byte fuer alle eigenen Adressen */
        memcpy(p + 13, d->mac + 3, 3u);
        break;
    case N_TXGET:
#endif
    case C_TXPOWER_READ:
    case C_TXPOWER_CHECK: r->name = "qtxpower"; r->set = 0u; break;
    case C_RADIO_UP: r->cmd = 2u; r->data_len = 0u; break;
#if BCM_HOST_WPA2
    case J_SUP_WPA:  r->name = "bsscfg:sup_wpa"; r->data_len = 8u; break;       /* der Chip meldet sich nicht selbst an */
    case J_WPAIE:    r->name = "wpaie"; r->data_len = WPA2_RSN_LEN; memcpy(p, wpa2_rsn, WPA2_RSN_LEN); break;
    case J_BSSID:    r->cmd = 23u; r->set = 0u; r->data_len = 6u; break;
    case K_PTK:
    case K_GTK:                                 /* Aufbau: Linux brcmfmac v6.6, brcmf_wsec_key_le */
        r->name = "wsec_key";
        r->data_len = KEY_LEN;
        wr32(p + 4, 16u);
        p[112] = 4u;                            /* AES-CCM */
        if (d->cmd == K_PTK) {
            memcpy(p + 8, d->wpa.tk, 16u);
            memcpy(p + 156, d->wpa.aa, 6u);
        } else {
            wr32(p, d->wpa.gtk_index);
            memcpy(p + 8, d->wpa.gtk, 16u);
            p[116] = 2u;                        /* Gruppenschluessel */
            p[132] = 1u;                        /* Empfangszaehler gilt: obere 32 Bit, dann untere 16 */
            wr32(p + 140, rd32(d->wpa.gtk_rsc + 2));
            p[144] = d->wpa.gtk_rsc[0];
            p[145] = d->wpa.gtk_rsc[1];
        }
        break;
#else
    case J_SUP_WPA:  r->name = "bsscfg:sup_wpa"; r->data_len = 8u; p[4] = 1u; break;
#endif
    case J_WPA_AUTH: r->cmd = 165u; p[0] = 0x80u; break;        /* WPA2-PSK */
    case J_WSEC:     r->cmd = 134u; p[0] = 4u; break;           /* AES */
    case J_AUTH:     r->cmd = 22u; break;                       /* offen, kein WEP */
#if !BCM_HOST_WPA2
    case J_PMK:
        r->cmd = 268u;
        r->data_len = 68u;
        i = (uint32_t)strlen(d->psk);
        p[0] = (uint8_t)i;
        p[2] = 1u;                                              /* Klartext-Passphrase, der Chip rechnet */
        memcpy(p + 4, d->psk, i);
        break;
#endif
    case J_SSID:
        r->cmd = 26u;
        r->data_len = 36u;
        i = (uint32_t)strlen(d->ssid);
        p[0] = (uint8_t)i;
        memcpy(p + 4, d->ssid, i);
        break;
#if BCM_NET
    case N_MAC:
#endif
    case P_MAC:      r->name = "cur_etheraddr"; r->set = 0u; r->data_len = 6u; break;
    case S_OFF_BEFORE:
    case S_ON:
    case S_OFF_AFTER:
#if BCM_NET
    case N_CHECK:
#endif
    case P_RADIO:    r->cmd = 162u; r->set = 0u; break;
    case S_PASSIVE:  r->cmd = 49u; p[0] = 1u; break;
    case S_ESCAN:                               /* alle Netze, Kanalliste leer: die Firmware nimmt die des Landes */
        r->name = "escan";
        r->data_len = ESCAN_LEN;
        p[0] = 1u;                              /* Version */
        p[4] = 1u;                              /* beginnen */
        p[6] = 1u;                              /* Kennung */
        memset(p + 44, 0xFF, 6u);               /* jede Station */
        p[50] = 2u;                             /* jede Netzart */
        p[51] = 1u;                             /* passiv */
        memset(p + 52, 0xFF, 8u);               /* aktive Suche: Vorgaben, hier ohne Bedeutung */
        wr32(p + 60, BCM_SCAN_DWELL_MS);
        memset(p + 64, 0xFF, 4u);
        break;
    case S_DOWN:     r->cmd = 3u; r->data_len = 0u; break;
    default:         r->cmd = 52u; r->data_len = 12u; break;    /* J_DISASSOC, L_DISASSOC */
    }
    if (r->name != NULL) {
        r->cmd = r->set ? BCM_CMD_SET_VAR : BCM_CMD_GET_VAR;
    }
}

static void start_cmd(bcm_drv_t *d, uint8_t c)
{
    d->cmd = c;
    d->cmd_fresh = 1u;
#if BCM_NET
    if (c == C_TXPOWER || c == N_TXSET) {       /* ab hier gilt der neue Wunsch, auch fuer die Pruefung beim Ruecklesen */
        d->tx_qdbm = d->tx_want;
        d->tx_read = 0u;
        d->tx_refused = 0u;
    }
#endif
}

static void bus_error(bcm_drv_t *d)
{
    if (++d->bus_errs >= BCM_BUS_ERR_MAX) {
        fail(d, BCM_ERR_BUS);
    }
}

/* Sendet n Byte aus buf, auf Buslaenge aufgefuellt. */
static int send_buf(bcm_drv_t *d, uint32_t n)
{
    uint32_t len = bus_len(n);

    memset(d->buf + n, 0, len - n);
    if (d->bus.write(d->bus.ctx, 2u, 0u, d->buf, len) != 0) {
        (void)f_write(d, 0u, F0_ABORT, 2u);
        (void)f_write(d, 1u, F1_FRAMECTRL, 2u);
        d->link.tx_seq--;                       /* der Chip hat den Rahmen nicht bekommen */
        bus_error(d);
        return -1;
    }
    d->bus_errs = 0u;
    return 0;
}

static void cmd_step(bcm_drv_t *d, uint32_t now)
{
    bcm_request_t r;
    uint8_t       p[REQ_MAX];
    int           n;

    if (d->cmd == C_NONE) {
        if (d->scan_run == 1u) {
            d->scan_run = 2u;
            d->t_scan = now;
        } else if (d->scan_run == 2u && now - d->t_scan > BCM_SCAN_TIMEOUT_MS) {
            fail(d, BCM_ERR_SCAN);
            return;
        }
        if (d->state < BCM_ST_READY) {
            return;
        }
#if BCM_HOST_WPA2
        if (d->eap_len != 0u && d->state >= BCM_ST_JOINING) {       /* zuerst die Antwort, dann die Schluessel */
            n = bcm_build_data(&d->link, d->eap, d->eap_len, d->buf, BCM_TX_MAX);
            if (n > 0 && send_buf(d, (uint32_t)n) == 0) {
                d->eap_len = 0u;
            }
            return;
        }
#endif
#if BCM_NET
        if (d->tx_want != d->tx_qdbm && d->cfg.net && (d->state == BCM_ST_READY || d->state == BCM_ST_UP)) {
            start_cmd(d, N_TXSET);              /* vor einem Join: Nach einem Rueckfall soll schon er den alten Wert haben */
        } else
#endif
#if BCM_HOST_WPA2
        if (d->join_pending && d->pmk == 2u) {
#else
        if (d->join_pending) {                  /* enthaelt selbst ein Trennen */
#endif
            d->join_pending = 0u;
            d->leave_pending = 0u;
            d->state = BCM_ST_JOINING;
            d->assoc = d->keyed = d->ssid_sent = 0u;
#if BCM_HOST_WPA2
            wipe_psk(d);
            d->wpa.last = 0u;
#endif
            start_cmd(d, J_SUP_WPA);
        } else if (d->leave_pending) {
            d->leave_pending = 0u;
            start_cmd(d, L_DISASSOC);
#if BCM_HOST_WPA2
        } else if (d->state == BCM_ST_JOINING && d->assoc && !d->bssid_ok) {
            start_cmd(d, J_BSSID);
        } else if (d->keys != 0u && d->state >= BCM_ST_JOINING) {
            uint8_t k = (d->keys & WPA2_SET_PTK) != 0u ? (uint8_t)WPA2_SET_PTK : (uint8_t)WPA2_SET_GTK;

            d->keys = (uint8_t)(d->keys & ~k);  /* kommt inzwischen ein neuer Schluessel, folgt er danach */
            start_cmd(d, k == WPA2_SET_PTK ? K_PTK : K_GTK);
#endif
#if BCM_NET
        } else if (d->cfg.net && d->state == BCM_ST_UP && !d->alive &&
                   now - d->t_alive > (d->tx_wait ? BCM_CREDIT_CHECK_MS : BCM_IDLE_CHECK_MS)) {
            d->tx_wait = 0u;                    /* alive oben: t_alive folgt erst am Ende dieses Schritts */
            d->checks++;
            start_cmd(d, N_CHECK);
#if BCM_RSSI_MS
        } else if (d->cfg.net && d->state == BCM_ST_UP && now - d->t_rssi >= BCM_RSSI_MS) {
            d->t_rssi = now;
            start_cmd(d, N_RSSI);
#endif
#endif
        } else {
            return;
        }
    }
    if (d->cmd_fresh) {
        d->cmd_fresh = 0u;
        d->sent = 0u;
        d->t_cmd = now;
    }
    if (now - d->t_cmd > BCM_CTRL_TIMEOUT_MS) {
        fail(d, BCM_ERR_CTRL_TIMEOUT);
        return;
    }
    if (d->sent == 2u || (d->sent == 1u && now - d->t_cmd <= BCM_CTRL_RESEND_MS)) {
        return;
    }
    make_request(d, &r, p);
    n = bcm_build_control(&d->link, &r, d->buf, BCM_TX_MAX);
    if (n > 0) {                                /* sonst kein Guthaben: naechster Schritt */
        if (send_buf(d, (uint32_t)n) == 0) {
            d->resends += d->sent;
            d->sent++;
            if (d->cmd == J_SSID) {
                d->ssid_sent = 1u;
            }
        }
#if BCM_HOST_WPA2
        if (d->cmd == K_PTK || d->cmd == K_GTK) {
            sys_wipe(d->buf, (uint32_t)n);      /* Schluessel nicht in Puffer und Stapel stehen lassen */
            sys_wipe(p, sizeof p);
        }
#else
        if (d->cmd == J_PMK) {
            memset(d->buf, 0, (size_t)n);       /* Kennwort nicht im Puffer stehen lassen */
        }
#endif
    }
}

static void join_failed(bcm_drv_t *d)
{
    if (d->state == BCM_ST_JOINING) {
        d->state = BCM_ST_READY;
        d->join_rc = -1;
        wipe_psk(d);
    }
}

static void keep_version(bcm_drv_t *d, const bcm_rx_t *rx)
{
    uint32_t n = rx->data_len < sizeof d->version - 1u ? rx->data_len : sizeof d->version - 1u;

    memcpy(d->version, rx->data, n);
    d->version[n] = '\0';
}

/* Antwort im Abfragemodus */
static void on_probe(bcm_drv_t *d, uint8_t c, const bcm_rx_t *rx)
{
    if (rx->status != 0u || (c == P_MAC && rx->data_len < 6u) || (c == P_RADIO && rx->data_len < 4u)) {
        fail(d, BCM_ERR_CTRL_STATUS);
        return;
    }
    if (c == P_VERSION) {
        keep_version(d, rx);
    } else if (c == P_MAC) {
        memcpy(d->mac, rx->data, 6u);
    } else {
        d->radio_up = rd32(rx->data) != 0u;
    }
    if (c + 1u < P_END) {
        start_cmd(d, (uint8_t)(c + 1u));
    } else {
        d->state = BCM_ST_READY;
        d->start_fails = 0u;
    }
}

/* Weniger als verlangt ist erlaubt. 0, mehr oder ein gesetztes Bit 31 heisst: Die Begrenzung gilt nicht. */
static int tx_confirmed(const bcm_drv_t *d, const bcm_rx_t *rx)
{
    return rx->data_len >= 4u && rd32(rx->data) != 0u && rd32(rx->data) <= d->tx_qdbm;
}

/* Im Suchmodus kommen nach manchen Einstellungen eigene Anfragen dazwischen. */
static uint8_t next_config(const bcm_drv_t *d, uint8_t c)
{
    if (c == C_EVENTS) {                        /* nur mit eigener MAC-Adresse (Netzbetrieb) zwei Zwischenschritte */
#if BCM_NET
        if (d->cfg.net && d->cfg.mac_set && !d->cfg.scan_only && !d->cfg.probe) {
            return C_MAC;
        }
#endif
        return C_COUNTRY;
    }
    if (d->cfg.scan_only) {
        switch (c) {
        case C_TXPOWER_READ:  return S_OFF_BEFORE;
        case C_RADIO_UP:      return S_ON;
        case C_TXPOWER_CHECK: return S_PASSIVE;
        default: break;
        }
    }
#if BCM_NET
    if (d->cfg.net && !d->cfg.scan_only && c == C_TXPOWER_CHECK) {
        return N_MAC;
    }
#endif
    return (uint8_t)(c + 1u);
}

#if BCM_NET
/* Antwort auf eine Anfrage des Netzbetriebs */
static void on_net_answer(bcm_drv_t *d, uint8_t c, const bcm_rx_t *rx)
{
    static const uint8_t none[6] = { 0 };

    if (c == N_TXSET) {                         /* Ablehnung ist kein Ausfall: Zurueckgelesen wird, was jetzt gilt */
        d->tx_refused = rx->status != 0u;
        start_cmd(d, N_TXGET);
        return;
    }
    if (c == N_TXGET) {
        uint32_t v = rx->status == 0u && rx->data_len >= 4u ? rd32(rx->data) : 0u;

        if (v == 0u || v > d->tx_max) {         /* unbekannt oder ueber der erlaubten Grenze: Funk aus, neu starten */
            fail(d, BCM_ERR_TXPOWER);
            return;
        }
        d->tx_read = (uint8_t)v;
        if (v > d->tx_qdbm) {
            d->tx_refused = 1u;
        }
        return;
    }
    if (c == N_RSSI) {                          /* nur Anzeige: Eine Ablehnung ist kein Ausfall */
        uint32_t v = rx->status == 0u && rx->data_len >= 4u ? 0u - rd32(rx->data) : 0u;

        d->rssi = (int8_t)(v >= 1u && v <= 100u ? -(int32_t)v : 0);
        d->alive = 0u;                          /* sonst fragte N_CHECK nie nach, ob der Funk noch an ist */
        return;
    }
    if (c == N_MCAST) {                         /* Ablehnung ist kein Ausfall: IPv4 laeuft auch ohne */
        d->mcast = rx->status == 0u ? 1u : 2u;
        d->state = BCM_ST_READY;
        d->start_fails = 0u;
        return;
    }
    if (rx->status != 0u) {
        fail(d, BCM_ERR_CTRL_STATUS);
        return;
    }
    if (c == N_CHECK) {                         /* eine Antwort allein reicht nicht: der Funk muss noch an sein */
        if (rx->data_len < 4u || rd32(rx->data) == 0u) {
            fail(d, BCM_ERR_RADIO);
        }
        return;
    }
    if (rx->data_len < 6u || (rx->data[0] & 1u) != 0u || memcmp(rx->data, none, 6u) == 0) {
        fail(d, BCM_ERR_MAC);
        return;
    }
    if (d->cfg.mac_set && memcmp(rx->data, d->cfg.mac, 6u) != 0) {
        fail(d, BCM_ERR_MAC);                   /* nach dem Einschalten gilt nicht die verlangte Adresse */
        return;
    }
    memcpy(d->mac, rx->data, 6u);
    d->mac_ok = 1u;
    if (d->cfg.ipv6) {
        start_cmd(d, N_MCAST);
        return;
    }
    d->state = BCM_ST_READY;
    d->start_fails = 0u;
}
#endif

/* Antwort auf eine Anfrage des Suchmodus */
static void on_scan_answer(bcm_drv_t *d, uint8_t c, const bcm_rx_t *rx)
{
    if (rx->status != 0u) {
        fail(d, BCM_ERR_CTRL_STATUS);
        return;
    }
    if ((c == S_OFF_BEFORE || c == S_ON || c == S_OFF_AFTER) &&
        (rx->data_len < 4u || (rd32(rx->data) != 0u) != (c == S_ON))) {
        fail(d, BCM_ERR_RADIO);
        return;
    }
    switch (c) {
    case S_OFF_BEFORE: start_cmd(d, C_RADIO_UP); break;
    case S_ON:         start_cmd(d, C_TXPOWER_CHECK); break;
    case S_PASSIVE:    start_cmd(d, S_ESCAN); break;
    case S_ESCAN:
        if (d->scan_run == 3u) {                /* Ende kam schon vor der Antwort */
            start_cmd(d, S_DOWN);
        } else {
            d->scan_run = 1u;
        }
        break;
    case S_DOWN:       start_cmd(d, S_OFF_AFTER); break;
    default:
        d->state = BCM_ST_READY;
        d->start_fails = 0u;
        break;
    }
}

/* Suchergebnis: 12 Byte Kopf, dann ein Netz. Gezaehlt wird nur, Namen und Adressen werden nicht uebernommen. */
static void on_scan_event(bcm_drv_t *d, const bcm_rx_t *rx)
{
    uint32_t ch;
    int8_t   rssi;

    if (rx->event != EV_ESCAN || d->state != BCM_ST_CONFIG || d->scan_run == 3u ||
        (d->scan_run == 0u && d->cmd != S_ESCAN)) {
        return;
    }
    if (rx->event_status == ESCAN_PARTIAL) {
        if (rx->data_len < 104u) {
            return;                             /* ohne vollstaendige Angaben zu einem Netz */
        }
        ch = rx->data[93] != 0u ? rx->data[100] : rx->data[84];     /* 802.11n: Hauptkanal, sonst Kanal */
        if (ch > 14u) {
            ch = 0u;
        }
        rssi = (int8_t)rx->data[90];
        if (d->scan_n[ch] == 0u || rssi > d->scan_rssi[ch]) {
            d->scan_rssi[ch] = rssi;
        }
        if (d->scan_n[ch] != 255u) {
            d->scan_n[ch]++;
        }
        return;
    }
    d->scan_status = rx->event_status;
    if (rx->event_status != 0u) {
        fail(d, BCM_ERR_SCAN);
        return;
    }
    d->scan_run = 3u;
    if (d->cmd == C_NONE) {                     /* sonst steht die Antwort auf die Suchanfrage noch aus */
        start_cmd(d, S_DOWN);
    }
}

#if BCM_HOST_WPA2
/* EAPOL-Rahmen: n Byte ab d->buf + at */
static void eapol_in(bcm_drv_t *d, uint32_t at, uint32_t n)
{
    uint32_t bits, len = 0u;

    if (!d->bssid_ok) {                         /* Nachricht 1 darf der Meldung "verbunden" vorauslaufen */
        if (n <= sizeof d->eap) {
            memcpy(d->eap, d->buf + at, n);
            d->eap_early = (uint8_t)n;
        }
        return;
    }
    bits = wpa2_rx(&d->wpa, d->buf + at, n, d->eap, &len);
    if (bits != 0u) {
        d->eap_len = (uint8_t)len;
        d->keys |= (uint8_t)(bits & (WPA2_SET_PTK | WPA2_SET_GTK));
    } else if (d->wpa.err == WPA2_E_RNG && d->state == BCM_ST_JOINING) {
        join_reason(d, BCM_JOIN_KEY);
        join_failed(d);
        d->leave_pending = 1u;
    }
}

/* Antwort auf die Fragen nach dem Router und auf gesetzte Schluessel */
static void on_key_answer(bcm_drv_t *d, uint8_t c, const bcm_rx_t *rx)
{
    if (d->join_pending || d->state < BCM_ST_JOINING) {
        return;                                 /* ueberholt */
    }
    if (rx->status != 0u || (c == J_BSSID && rx->data_len < 6u)) {
        join_reason(d, BCM_JOIN_CHIP);          /* ohne beide Schluessel geht nichts in den Betrieb, auch nicht beim Erneuern */
        d->state = BCM_ST_JOINING;
        join_failed(d);
        d->leave_pending = 1u;
        return;
    }
    if (c == J_BSSID) {
        if (!d->assoc) {
            return;
        }
        wpa2_start(&d->wpa, rx->data, d->mac);
        d->wpa.rng = d->cfg.rng;
        d->wpa.rng_ctx = d->cfg.rng_ctx;
        d->bssid_ok = 1u;
        if (d->eap_early != 0u) {
            uint32_t n = d->eap_early;

            d->eap_early = 0u;
            memcpy(d->buf, d->eap, n);
            eapol_in(d, 0u, n);
        }
        return;
    }
    if (c == K_PTK && (d->keys & WPA2_SET_PTK) == 0u) {
        wpa2_tk_done(&d->wpa);
    }
    if (d->state == BCM_ST_JOINING && d->assoc && d->keys == 0u && d->wpa.have_ptk && d->wpa.have_gtk) {
        d->keyed = 1u;
        d->state = BCM_ST_UP;
        d->join_rc = 0;
    }
}
#endif

static void on_answer(bcm_drv_t *d, const bcm_rx_t *rx)
{
    uint8_t c = d->cmd;

    d->cmd = C_NONE;
    if (c == C_NONE) {
        return;
    }
    d->ans_step = c;
    d->ans_status = rx->status;
    d->ans_value = rx->data_len >= 4u ? rd32(rx->data) : 0u;
#if BCM_NET
    if (c >= N_MAC) {
        on_net_answer(d, c, rx);
        return;
    }
#endif
    if (c >= S_OFF_BEFORE) {
        on_scan_answer(d, c, rx);
        return;
    }
    if (c >= P_VERSION) {
        on_probe(d, c, rx);
        return;
    }
    if (c < C_CONFIG_END) {
        if (rx->status != 0u && c == C_COUNTRY_READ && ++d->country_tries < BCM_COUNTRY_TRIES) {
            start_cmd(d, c);
            return;
        }
        if (rx->status != 0u) {
            fail(d, BCM_ERR_CTRL_STATUS);
            return;
        }
        if (c == C_VERSION) {
            keep_version(d, rx);
        }
#if BCM_NET
        if (c == C_MAC_READ && (rx->data_len < 6u || memcmp(rx->data, d->cfg.mac, 6u) != 0)) {
            fail(d, BCM_ERR_MAC);               /* der Chip hat die Adresse nicht uebernommen */
            return;
        }
#endif
        if (c == C_COUNTRY) {
            d->country_tries = 0u;
        }
        if (c == C_COUNTRY_READ && (rx->data_len < 2u || memcmp(rx->data, d->cfg.country, 2u) != 0)) {
            fail(d, BCM_ERR_COUNTRY);
            return;
        }
        if ((c == C_TXPOWER_READ || c == C_TXPOWER_CHECK) && !tx_confirmed(d, rx)) {
            fail(d, BCM_ERR_TXPOWER);
            return;
        }
#if BCM_NET
        if (c == C_TXPOWER_CHECK) {
            d->tx_read = (uint8_t)rd32(rx->data);
        }
#endif
        c = next_config(d, c);
        if (c == C_CONFIG_END) {
            d->state = BCM_ST_READY;
            d->start_fails = 0u;
        } else {
            start_cmd(d, c);
        }
        return;
    }
#if BCM_HOST_WPA2
    if (c >= J_BSSID && c < J_END) {
        on_key_answer(d, c, rx);
        if (c != J_BSSID) {
            sys_wipe(d->buf, sizeof d->buf);    /* die Antwort kann den Schluessel wiederholen */
        }
        return;
    }
#else
    if (c == J_PMK && !d->join_pending) {       /* ein neuer Join hat schon sein eigenes Kennwort */
        wipe_psk(d);
    }
#endif
#if BCM_NET && !BCM_HOST_WPA2
    if (c == J_PMK) {                           /* die Antwort kann das Kennwort wiederholen */
        memset(d->buf, 0, sizeof d->buf);
    }
#endif
    if (c >= J_END || d->state != BCM_ST_JOINING || d->join_pending) {
        return;                                 /* Trennen beantwortet, oder Join inzwischen ueberholt */
    }
    if (rx->status != 0u && c != J_DISASSOC) {  /* Trennen ohne Verbindung darf scheitern */
        join_reason(d, BCM_JOIN_CHIP);
        join_failed(d);
        return;
    }
    if (c < J_SSID) {
        start_cmd(d, (uint8_t)(c + 1u));
    }
}

static void on_event(bcm_drv_t *d, const bcm_rx_t *rx)
{
    int down = 0;

    if (d->cfg.scan_only) {
        on_scan_event(d, rx);
        return;
    }
    switch (rx->event) {
    case EV_SET_SSID:
        if (d->state == BCM_ST_JOINING && d->ssid_sent) {
            if (rx->event_status != 0u) {
                join_reason(d, rx->event_status == 3u ? BCM_JOIN_NO_NET : BCM_JOIN_REFUSED);
                join_failed(d);
            } else {
                d->assoc = 1u;
            }
        }
        break;
#if !BCM_HOST_WPA2
    case EV_PSK_SUP:
        if (d->state == BCM_ST_JOINING && d->ssid_sent) {
            if (rx->event_reason != 0u) {
                join_reason(d, BCM_JOIN_KEY);
                join_failed(d);
            } else {
                d->keyed = 1u;
            }
        } else if (rx->event_reason != 0u && rx->event_reason != SUP_OTHER) {
            down = 1;
        }
        break;
#endif
    case EV_LINK:
        down = rx->event_reason != 0u || (rx->event_flags & 1u) == 0u;
        break;
    case EV_DEAUTH:
    case EV_DEAUTH_IND:
    case EV_DISASSOC:
    case EV_DISASSOC_IND:
        down = 1;
        break;
    default:
        break;
    }
    if (down) {
        d->assoc = d->keyed = 0u;               /* beim Join: weiter warten, die Frist setzt der Aufrufer */
        if (d->state == BCM_ST_UP) {
            d->state = BCM_ST_READY;
            d->link_lost++;
            d->down_event = (uint8_t)rx->event;
            d->down_status = rx->event_status;
            d->down_reason = rx->event_reason;
            join_reason(d, BCM_JOIN_LOST);
            d->join_rc = -1;
        }
#if BCM_HOST_WPA2
        if (d->state == BCM_ST_JOINING && d->bssid_ok) {            /* meist gefiel dem Router Nachricht 2 nicht */
            join_reason(d, d->wpa.last != 0u ? BCM_JOIN_KEY : BCM_JOIN_REFUSED);
            join_failed(d);
        }
        wipe_psk(d);
#endif
    }
    if (d->state == BCM_ST_JOINING && !d->join_pending && d->assoc && d->keyed) {
        d->state = BCM_ST_UP;
        d->join_rc = 0;
    }
}

/* --- Empfang --- */

#if BCM_NET
static uint16_t rec_look(bcm_drv_t *d, uint8_t fn, uint32_t addr)
{
    uint8_t b = 0u;

    return d->bus.read(d->bus.ctx, fn, addr, &b, 1u) != 0 ? 256u : b;
}

static uint32_t rx_left(bcm_drv_t *d)
{
    uint32_t hi = rec_look(d, 1u, F1_RXLEFT_HI);
    uint32_t lo = rec_look(d, 1u, F1_RXLEFT_LO);

    return hi > 255u || lo > 255u ? 0xFFFFu : hi << 8 | lo;
}

/* Rahmen abbrechen. Weiter geht es erst, wenn der Chip ihn verworfen hat (flush_step), wie bei Linux brcmfmac. */
static void rx_abort(bcm_drv_t *d)
{
    int rc = f_write(d, 0u, F0_ABORT, 2u);

    if (!d->abort_due) {
        d->rx_f_st = d->st_last;
        d->rx_f_left = rx_left(d);
    }
    d->abort_due = (uint8_t)(f_write(d, 1u, F1_FRAMECTRL, 1u) != 0 || rc != 0);
    if (++d->rx_errs >= BCM_RX_ERR_MAX) {
        fail(d, BCM_ERR_RX);
        return;
    }
    d->flush = (uint8_t)!d->abort_due;
}

static void flush_step(bcm_drv_t *d, uint32_t now)
{
    if (d->flush == 1u) {
        d->flush = 2u;
        d->t_rec = now;
    }
    if (rx_left(d) == 0u) {
        d->flush_ok++;
    } else if (now - d->t_rec > BCM_FLUSH_MS) {
        d->flush_open++;
    } else {
        return;
    }
    d->flush = 0u;
    d->rx_more = 0u;                            /* erst der Status, dann der naechste Rahmen */
    d->look = 2u;
}
#else
static void rx_abort(bcm_drv_t *d)
{
    /* Scheitert der Abbruch selbst, wird er vor dem naechsten Lesen wiederholt. */
    d->abort_due = (uint8_t)(f_write(d, 0u, F0_ABORT, 2u) != 0 || f_write(d, 1u, F1_FRAMECTRL, 1u) != 0);
    if (++d->rx_errs >= BCM_RX_ERR_MAX) {
        fail(d, BCM_ERR_RX);
    }
}

#endif

static void rx_step(bcm_drv_t *d)
{
    bcm_rx_t rx;
    int      n;

    if (d->abort_due) {
        rx_abort(d);
        return;
    }
#if BCM_NET
    d->rx_n[d->rx_cls]++;
#endif
    if (d->bus.read(d->bus.ctx, 2u, 0u, d->buf, 4u) != 0) {
#if BCM_NET
        d->rx_f[d->rx_cls]++;
#endif
        rx_abort(d);
        if (!failed(d)) {
            bus_error(d);
        }
        return;
    }
    n = bcm_rx_length(d->buf, BCM_RX_MAX);
    if (n == 0) {
        d->rx_more = 0u;
        d->rx_errs = 0u;
        return;
    }
    if (n < 0) {
        d->rx_bad++;
        rx_abort(d);
        return;
    }
    if (d->bus.read(d->bus.ctx, 2u, 0u, d->buf + 4, bus_len((uint32_t)n - 4u)) != 0) {
#if BCM_NET
        d->rx_pay_f++;
#endif
        rx_abort(d);
        if (!failed(d)) {
            bus_error(d);
        }
        return;
    }
    d->rx_errs = 0u;
    d->bus_errs = 0u;
    d->alive = 1u;
#if BCM_NET
    d->rx_found += d->rx_cls == 2u;
    d->rx_cls = 1u;
#endif
    switch (bcm_rx_parse(&d->link, d->buf, (size_t)n, &rx)) {
    case BCM_RX_CONTROL:
        on_answer(d, &rx);
        break;
    case BCM_RX_EVENT:
        on_event(d, &rx);
        break;
    case BCM_RX_DATA:
#if BCM_HOST_WPA2
        if (rx.data_len >= 14u && rx.data[12] == 0x88u && rx.data[13] == 0x8Eu) {      /* nie an den Netzstapel */
            if (d->state == BCM_ST_UP || (d->state == BCM_ST_JOINING && d->ssid_sent && !d->join_pending)) {
                eapol_in(d, (uint32_t)(rx.data - d->buf), rx.data_len);
            }
            break;
        }
#endif
        if (d->cfg.on_eth != NULL && d->state == BCM_ST_UP) {
            d->cfg.on_eth(d->cfg.eth_ctx, rx.data, rx.data_len);
        }
        break;
    case BCM_RX_CREDIT:
    case BCM_RX_EMPTY:
        break;
    default:
        d->rx_bad++;
        d->alive = 0u;
        break;
    }
}

/* Stabil heisst: Der Chip liefert lange nach "bereit" noch gueltige Rahmen. Reine Laufzeit zaehlt nicht,
 * weil ein haengender Chip sonst als stabil gaelte. */
static void stable_step(bcm_drv_t *d, uint32_t now)
{
    if (d->state >= BCM_ST_READY && !failed(d)) {
        if (!d->ready_seen) {
            d->ready_seen = 1u;
            d->t_ready = now;
        } else if (d->alive && now - d->t_ready >= BCM_STABLE_MS) {
            d->fails = 0u;
        }
    }
#if BCM_NET
    if (d->alive) {
        d->t_alive = now;
    }
    if (d->state != BCM_ST_UP) {
        d->rssi = 0;
        d->t_rssi = now - (BCM_RSSI_MS - 2000u);
    }
#endif
    d->alive = 0u;
}

#if BCM_NET
/* Lesen eines Statusregisters gescheitert: Uebertragung im Chip abbrechen, Ruhe, dann noch einmal lesen. Datenrahmen und
 * Schreibzugriffe werden so nicht wiederholt, sie koennten doppelt wirken. */
static void reg_failed(bcm_drv_t *d, uint8_t reg)
{
    d->rec_reg = reg;
    if (d->rec_tries >= BCM_REC_TRIES || d->rec_row >= BCM_REC_ROW_MAX) {
        d->rec_fail++;
        fail(d, BCM_ERR_BUS);
        return;
    }
    d->rec_tries++;
    if (f_write(d, 0u, F0_ABORT, 1u) != 0) {
        d->rec_abort_fail++;                    /* trotzdem weiter: die Wiederholungen sind begrenzt */
    }
    d->rec_wait = 1u;
}

static void reg_ok(bcm_drv_t *d)
{
    if (d->rec_tries != 0u) {
        d->rec_ok[d->rec_tries - 1u]++;
        d->rec_tries = 0u;
        d->rec_row++;
    }
}

/* 1 = Wartezeit laeuft noch. Sie beginnt erst mit dem Schritt nach dem Abbruchbefehl: Die Zeit eines Schritts stammt von
 * seinem Anfang, und das gescheiterte Lesen hat selbst schon laenger gedauert als die Wartezeit. */
static int rec_waiting(bcm_drv_t *d, uint32_t now)
{
    if (d->rec_wait == 1u) {
        d->rec_wait = 2u;
        d->t_rec = now;
    }
    if (now - d->t_rec <= BCM_REC_WAIT_MS) {
        return 1;
    }
    d->rec_wait = 0u;
    if (d->rec_tries == 1u) {
        d->rec_ready = rec_look(d, 0u, F0_IORDY);
        d->rec_clock = rec_look(d, 1u, F1_CLOCK);
        d->rec_byte = rec_look(d, 1u, SB_INTSTATUS & SB_OFFSET);    /* geht es auch ohne Datenphase nicht? */
    } else {
        d->window_ok = 0u;                      /* zweite Wiederholung: auch das Adressfenster neu setzen */
    }
    return 0;
}

static void irq_step(bcm_drv_t *d, uint32_t now)
{
    uint32_t st = 0u;

    d->t_poll = now;
    if (!d->mail_due) {
        if (sb_read(d, SB_INTSTATUS, &st) != 0) {
            reg_failed(d, 1u);
            return;
        }
        if (d->rec_tries == 0u) {
            d->rec_row = 0u;
        }
        reg_ok(d);
        if (st != 0u && sb_write(d, SB_INTSTATUS, st) != 0) {
            bus_error(d);
            return;
        }
        d->mail_due = (uint8_t)((st & INT_HOST) != 0u);
        d->st_last = st;
        if ((st & INT_ANY) != 0u) {
            d->look = 1u;
        }
    }
    if (d->mail_due) {
        if (sb_read(d, SB_MAILDATA, &st) != 0) {
            reg_failed(d, 2u);
            return;
        }
        reg_ok(d);
        d->mail_due = 0u;
        d->mail = st;
        d->mail_n++;
        (void)sb_write(d, SB_MAILBOX, 2u);
    }
    /* Ohne Meldung nur selten nachsehen: Jedem Ausfall am Board ging ein gescheitertes Lesen des Empfangskanals voraus.
     * Beim Start, beim Join und waehrend einer Anfrage weiter bei jeder Abfrage. */
    if (d->look == 0u && d->state == BCM_ST_UP && d->cmd == C_NONE && now - d->t_look < BCM_LOOK_MS) {
        return;
    }
    d->rx_cls = d->look == 1u ? 0u : 2u;
    d->look = 0u;
    d->t_look = now;
    d->rx_more = 1u;
}
#else
static void irq_step(bcm_drv_t *d, uint32_t now)
{
    uint32_t st = 0u;
    uint32_t v;

    d->t_poll = now;
    if (sb_read(d, SB_INTSTATUS, &st) != 0 || (st != 0u && sb_write(d, SB_INTSTATUS, st) != 0)) {
        bus_error(d);
        return;
    }
    if ((st & INT_HOST) != 0u) {
        (void)sb_read(d, SB_MAILDATA, &v);
        (void)sb_write(d, SB_MAILBOX, 2u);
    }
    d->rx_more = 1u;                            /* immer nachsehen, auch ohne Rahmenmeldung */
}
#endif

/* --- Schnittstelle --- */

int bcm_country_valid(const char country[3])
{
    return country != NULL && country[0] >= 'A' && country[0] <= 'Z' && country[1] >= 'A' && country[1] <= 'Z' &&
           country[2] == '\0' && !(country[0] == 'X' && country[1] == 'X');
}

uint8_t bcm_tx_qdbm(const char country[3], int8_t dbm)
{
    static const char k_eu[] = "ATBEBGCYCZDEDKEEESFIFRGRHRHUIEITLTLULVMTNLPLPTROSESISK";
    uint32_t max = BCM_TX_OTHER_QDBM;
    uint32_t i;

    if (!bcm_country_valid(country) || dbm < 1) {
        return 0u;
    }
    for (i = 0u; i + 1u < sizeof k_eu; i += 2u) {
        if (k_eu[i] == country[0] && k_eu[i + 1u] == country[1]) {
            max = BCM_TX_EU_EIRP_QDBM - BCM_TX_ANT_QDB;
        }
    }
    if (max > BCM_TX_MODULE_QDBM) {
        max = BCM_TX_MODULE_QDBM;
    }
    return (uint8_t)((uint32_t)dbm * 4u < max ? (uint32_t)dbm * 4u : max);
}

int bcm_drv_init(bcm_drv_t *d, const bcm_bus_t *bus, const bcm_config_t *cfg)
{
    if (d == NULL || bus == NULL || cfg == NULL || bus->power == NULL || bus->enumerate == NULL ||
        bus->write == NULL || bus->read == NULL || bus->irq == NULL || (cfg->probe && cfg->scan_only)) {
        return -1;
    }
    if (d->magic == DRV_MAGIC) {
        return 1;
    }
    if (!cfg->probe && !bcm_country_valid(cfg->country)) {
        return BCM_INIT_COUNTRY;
    }
    if (!cfg->probe && cfg->tx_dbm < 1) {
        return BCM_INIT_TXPOWER;
    }
    memset(d, 0, sizeof *d);
    d->magic = DRV_MAGIC;
    d->bus = *bus;
    d->cfg = *cfg;
    d->tx_qdbm = cfg->probe ? 0u : bcm_tx_qdbm(cfg->country, cfg->tx_dbm);
#if BCM_NET
    d->tx_max = d->tx_want = d->tx_qdbm;
#endif
    d->join_rc = -1;
    boot_begin(d);
    return 0;
}

void bcm_drv_step(bcm_drv_t *d, uint32_t now_ms)
{
    if (d == NULL) {
        return;
    }
#if BCM_HOST_WPA2
    if (d->pmk == 1u) {                         /* laeuft neben dem Chipstart her */
        d->pmk_steps++;
        d->pmk = (uint8_t)(1 + wpa2_pmk_step(&d->wpa, BCM_PMK_ROUNDS));
    }
#endif
#if BCM_NET
    if (d->post != 0u) {
        if (d->post == 1u) {
            d->post = 2u;
            d->t_post = now_ms;
        }
        if (now_ms - d->t_post > BCM_POST_MS) {
            post_end(d);
        } else {
            boot_step(d, now_ms);
        }
        return;
    }
#endif
    if (d->state == BCM_ST_BOOT) {
        boot_step(d, now_ms);
        return;
    }
    if (d->state < BCM_ST_CONFIG || d->state > BCM_ST_UP) {
        return;
    }
#if BCM_NET
    if (d->rec_wait != 0u) {
        if (!rec_waiting(d, now_ms)) {
            irq_step(d, now_ms);
        }
    } else if (d->flush != 0u) {
        flush_step(d, now_ms);
        stable_step(d, now_ms);
        return;
    } else if (!d->rx_more && d->look == 2u) {
        irq_step(d, now_ms);
    } else
#endif
    if (!d->rx_more && (d->bus.irq(d->bus.ctx) != 0 || now_ms - d->t_poll >= BCM_POLL_MS)) {
        irq_step(d, now_ms);
    }
#if BCM_NET
    if (d->rec_wait != 0u) {                    /* bis zum Ende der Wartezeit kein weiterer Zugriff */
        stable_step(d, now_ms);
        return;
    }
#endif
    if (d->rx_more && !failed(d)) {
        rx_step(d);
    }
#if BCM_NET
    if (d->flush != 0u) {
        stable_step(d, now_ms);
        return;
    }
#endif
    if (!failed(d)) {
        cmd_step(d, now_ms);
    }
    stable_step(d, now_ms);
}

int bcm_drv_join(bcm_drv_t *d, const char *ssid, const char *psk)
{
    size_t ns;
    size_t np;
#if BCM_HOST_WPA2
    sys_sha1_t h;
    uint8_t    id[20];
#endif

    if (d == NULL || ssid == NULL || psk == NULL || d->bus.power == NULL || d->state == BCM_ST_LOCKED ||
        d->cfg.probe || d->cfg.scan_only) {
        return -1;
    }
    ns = strlen(ssid);
    np = strlen(psk);
    if (ns < 1u || ns > 32u || np < 8u || np > 63u) {
        return -1;
    }
#if BCM_HOST_WPA2
    if (!d->cfg.net || d->cfg.rng == NULL) {
        return -1;                              /* braucht die eigene Adresse und Zufall */
    }
#endif
    if (d->state == BCM_ST_OFF || d->state == BCM_ST_FAILED) {
        boot_begin(d);
    } else if (d->state > BCM_ST_READY) {
        d->state = BCM_ST_READY;
    }
    memcpy(d->ssid, ssid, ns + 1u);
#if BCM_HOST_WPA2
    wipe_psk(d);
    sys_sha1_begin(&h);
    sys_sha1_add(&h, (const uint8_t *)ssid, (uint32_t)ns + 1u);
    sys_sha1_add(&h, (const uint8_t *)psk, (uint32_t)np);
    sys_sha1_end(&h, id);
    sys_wipe(&h, sizeof h);
    if (d->pmk == 0u || memcmp(id, d->pmk_id, sizeof id) != 0) {
        memcpy(d->pmk_id, id, sizeof id);
        d->pmk = 1u;
        d->pmk_steps = 0u;
        wpa2_pmk_begin(&d->wpa, ssid, psk);
    }
#else
    memcpy(d->psk, psk, np + 1u);
#endif
    d->join_pending = 1u;
    d->join_rc = 1;
    join_reason(d, BCM_JOIN_NONE);
    return 0;
}

#if BCM_NET
int bcm_drv_set_tx(bcm_drv_t *d, uint8_t qdbm)
{
    if (d == NULL || !d->cfg.net || qdbm < BCM_TX_MIN_QDBM || qdbm > d->tx_max) {
        return -1;
    }
    d->tx_want = qdbm;
    return 0;
}

int bcm_drv_tx_status(const bcm_drv_t *d)
{
    return d->tx_want != d->tx_qdbm || d->tx_read == 0u ? 1 : d->tx_refused != 0u ? -1 : 0;
}
#endif

int bcm_drv_join_status(const bcm_drv_t *d) { return d != NULL ? d->join_rc : -1; }

int bcm_drv_is_up(const bcm_drv_t *d) { return d != NULL && d->state == BCM_ST_UP; }

void bcm_drv_leave(bcm_drv_t *d)
{
    if (d == NULL) {
        return;
    }
    d->join_pending = 0u;
    d->join_rc = -1;
#if BCM_HOST_WPA2
    if (d->state == BCM_ST_JOINING && d->wpa.last == 1u) {
        join_reason(d, BCM_JOIN_KEY);           /* Frist des Aufrufers um, und der Router hat Nachricht 2 nie bestaetigt */
    }
#endif
    wipe_psk(d);
    if (d->state == BCM_ST_JOINING || d->state == BCM_ST_UP) {
        d->state = BCM_ST_READY;
        d->leave_pending = 1u;
    }
}

void bcm_drv_off(bcm_drv_t *d)
{
    if (d == NULL || d->bus.power == NULL || d->state == BCM_ST_LOCKED) {
        return;
    }
    stop(d, BCM_ST_OFF, BCM_ERR_NONE);          /* gewollt: zaehlt nicht als Ausfall */
}

void bcm_drv_lock_reset(bcm_drv_t *d)
{
    if (d == NULL) {
        return;
    }
    d->start_fails = 0u;
    d->fails = 0u;
    d->lock = BCM_LOCK_NONE;
    if (d->state == BCM_ST_LOCKED) {
        d->state = BCM_ST_OFF;
        d->err = BCM_ERR_NONE;
    }
}

int bcm_drv_send(bcm_drv_t *d, const uint8_t *eth, uint16_t len)
{
    int n;

    if (d == NULL || d->state != BCM_ST_UP) {
        return BCM_E_ARG;
    }
#if BCM_NET
    if (d->rec_wait != 0u || d->flush != 0u) {
        return BCM_E_CREDIT;                    /* Bus erholt sich: der Rahmen bleibt in der Warteschlange */
    }
    if (d->cfg.net && (uint8_t)(d->link.tx_max - d->link.tx_seq) < 2u) {
        d->tx_wait = 1u;
        return BCM_E_CREDIT;
    }
    d->tx_wait = 0u;
#endif
    n = bcm_build_data(&d->link, eth, len, d->buf, BCM_TX_MAX);
    if (n < 0) {
        return n;
    }
    return send_buf(d, (uint32_t)n) == 0 ? 0 : BCM_E_ARG;
}
