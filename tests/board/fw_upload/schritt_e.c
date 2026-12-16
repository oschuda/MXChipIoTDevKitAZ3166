/*
 * schritt_e.c - Schritt E: Funk zum ersten Mal kurz einschalten und einmal passiv suchen (SCHRITT_E.md).
 *
 * GESPERRT bis zur ausdruecklichen Freigabe fuer Lizenz und SWD. Laeuft nur im RAM des STM32F412.
 * Firmware und NVRAM sind hier NICHT enthalten. Beide werden getrennt geladen. Enthalten sind nur Laenge und SHA-256.
 * Der Treiber laeuft unveraendert aus firmware/drivers/bcm43362, im Suchmodus (cfg.scan_only). Kein Join, keine
 * Zugangsdaten. Netznamen und Adressen fremder Geraete werden weder gespeichert noch ausgegeben.
 * Zweite Sperre, unabhaengig vom Treiber: scan_ok() laesst nur die 20 Anfragen aus k_step durch, Byte fuer Byte
 * und in dieser Reihenfolge, die naechste erst nach einer selbst geprueften Antwort.
 * Solange der Funk an ist, laeuft ein Zeitgeber: Er setzt PA9 nach RADIO_MAX_MS oder bei zu wenig Spannung low.
 * Abgeschaltet wird immer zuerst, ausgegeben danach. Ein Start je Lauf, keine Wiederholung.
 * Auf dem Host laeuft derselbe Ablauf mit Zufallsbytes gegen den simulierten Chip (tests/host/test_schritt_e.c).
 */
#define BUFW      512u           /* 2048 Byte */
#define FW_LEN    213732u
#define NV_LEN    1066u
#ifdef SCHRITT_E_HOST
#include "schritt_a_host.h"
static uint32_t g_blob[FW_LEN / 4u];
static uint32_t g_nv[(NV_LEN + 3u) / 4u];
static uint8_t  g_want[32], g_want_nv[32];
#else
#define FAULT_CHIP_OFF
#define TICK_HANDLER tick_isr
static void tick_isr(void);
#include "../common/sdio_hw.h"
extern uint32_t __blob[], __nvram[];
#define g_blob __blob
#define g_nv   __nvram
static const uint8_t g_want[32] = {
    0xbd, 0xda, 0x2a, 0xd3, 0x34, 0x08, 0x1d, 0x53, 0x94, 0xbb, 0x7a, 0x3c, 0x8b, 0x73, 0x1e, 0xb7,
    0xcf, 0xad, 0x73, 0xa0, 0xf5, 0xc8, 0x9c, 0xd4, 0xf4, 0x63, 0xff, 0xd9, 0x50, 0x22, 0xb5, 0x1f
};
static const uint8_t g_want_nv[32] = {
    0xe2, 0xfc, 0xa9, 0xd5, 0x49, 0x00, 0xc3, 0x50, 0x42, 0x01, 0x03, 0x64, 0xd9, 0x87, 0x99, 0x1f,
    0xbb, 0x37, 0x79, 0x4c, 0xe6, 0x8d, 0xc6, 0x93, 0x48, 0xf2, 0x94, 0x6f, 0x27, 0xd8, 0x4f, 0xe4
};
#endif
#include "../common/sdio_card.h"
#include "ablauf.h"
#include "fw_ram.h"
#include "fw_start.h"

#include "../../../firmware/drivers/bcm43362/bcm_frame.c"
#include "../../../firmware/drivers/bcm43362/bcm_drv.c"

#ifndef SCHRITT_E_HOST           /* Abbild ohne C-Bibliothek */
void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t       *a = d;
    const uint8_t *b = s;

    while (n-- != 0u) *a++ = *b++;
    return d;
}
void *memset(void *d, int c, size_t n)
{
    uint8_t *a = d;

    while (n-- != 0u) *a++ = (uint8_t)c;
    return d;
}
int memcmp(const void *x, const void *y, size_t n)
{
    const uint8_t *a = x, *b = y;

    for (; n != 0u; n--, a++, b++) if (*a != *b) return *a < *b ? -1 : 1;
    return 0;
}
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
#endif

#define COUNTRY      "DE"        /* Aufstellort des Boards, Angabe des Nutzers */
#define TX_DBM       3
#define TX_QDBM      12u
#define RADIO_MAX_MS 8000u
#define VDD_MIN_MV   3000u       /* Mindestspannung des EMW3166 laut Datenblatt */

static bcm_drv_t g_d;
static uint32_t  g_ups;          /* Einschaltvorgaenge */
static uint32_t  g_blocked;      /* von scan_ok() abgewiesene Rahmen */
static uint32_t  g_hdr;          /* 1 = Rahmenkopf gelesen, der Rest folgt */
static uint32_t  g_sent;         /* auf den Bus gelassene Anfragen */
static uint32_t  g_ms, g_last;
static struct { uint32_t n, rc, wr, fn, addr, len; } g_bus;      /* gescheiterte Buszugriffe: Anzahl und der erste */

static uint32_t now_ms(void)     /* laeuft ueber den Ueberlauf von CYCCNT hinweg */
{
    uint32_t n = (CYCCNT - g_last) / 16000u;

    g_ms += n;
    g_last += n * 16000u;
    return g_ms;
}

/* --- Versorgung: interne Referenz ueber den AD-Wandler --- */

#ifndef SCHRITT_E_HOST
#define ADC1       0x40012000u
#define VREF_CAL   (*(volatile uint16_t *)0x1FFF7A2Au)      /* Wert der Referenz bei 3,3 V, vom Hersteller hinterlegt */
#define IRQ_OFF()  __asm volatile("cpsid i" : : : "memory")
#define IRQ_ON()   __asm volatile("cpsie i" : : : "memory")

static void adc_start(void) { R(ADC1 + 0x08u) = 1u << 30 | 1u; }
static uint32_t adc_value(void)                 /* 0 = keine Messung fertig */
{
    return (R(ADC1) & 2u) ? R(ADC1 + 0x4Cu) & 0xFFFu : 0u;
}
static void adc_on(void)
{
    RCC_APB2ENR |= 1u << 8;
    (void)RCC_APB2ENR;
    R(ADC1 + 0x304u) = 1u << 23;                /* Referenz ein, Takt 8 MHz */
    R(ADC1 + 0x0Cu) = 7u << 21;                 /* Kanal 17: 480 Takte, rund 62 us */
    R(ADC1 + 0x2Cu) = 0u;
    R(ADC1 + 0x34u) = 17u;
    R(ADC1 + 0x08u) = 1u;
    wait_us(100);
}
static void timer_on(void)                      /* SysTick, 1 ms. Interrupts gibt erst die Aufrufstelle frei */
{
    R(0xE000E014u) = 16000u - 1u;
    R(0xE000E018u) = 0u;
    R(0xE000E010u) = 7u;
}
static void timer_off(void) { R(0xE000E010u) = 0u; }
#else
static uint32_t g_adc, g_adc_dip_from, g_adc_dip_to;        /* Einbruch der Spannung, ms ab UP */
#define VREF_CAL   1500u
#define IRQ_OFF()  do { } while (0)
#define IRQ_ON()   do { } while (0)
static uint32_t g_hang_at;       /* Stoerung: Hauptprogramm haengt, sobald diese Anfrage gesendet ist (ab 1) */
static void hang_here(void);
static void tick_isr(void);
static void adc_start(void) { }
static uint32_t adc_value(void);
static void adc_on(void) { }
static void timer_on(void) { g_on_ms = tick_isr; }
static void timer_off(void) { g_on_ms = NULL; }
#endif

static uint32_t mv(uint32_t raw) { return raw != 0u ? 3300u * VREF_CAL / raw : 0u; }

/* --- Funk: ein und sofort aus --- */

enum { CUT_NONE = 0, CUT_TIME, CUT_VDD };
static volatile uint32_t g_on;       /* 1 = UP ging hinaus und PA9 ist noch high */
static volatile uint32_t g_cut;      /* Grund, aus dem der Zeitgeber abgeschaltet hat */
static volatile uint32_t g_on_ticks; /* ms seit UP */
static volatile uint32_t g_raw_max;  /* hoechster Wert = niedrigste Spannung */
static volatile uint32_t g_raw_at;   /* ... ms nach UP */
static volatile uint32_t g_low;      /* Messungen unter der Grenze in Folge */
static uint32_t          g_raw_0;    /* vor UP */
static uint32_t          g_samples;

#ifdef SCHRITT_E_HOST
static uint32_t adc_value(void) { return g_on && g_on_ticks >= g_adc_dip_from && g_on_ticks < g_adc_dip_to ? g_adc * 5u / 4u : g_adc; }
#endif

/* Einmal je ms, solange der Funk an ist. Wirkt auch, wenn das Hauptprogramm haengt. */
static void tick_isr(void)
{
    uint32_t raw = adc_value();

    if (!g_on) return;
    g_on_ticks++;
    if (raw != 0u) {
        g_samples++;
        if (raw > g_raw_max) { g_raw_max = raw; g_raw_at = g_on_ticks; }
        g_low = raw * VDD_MIN_MV > 3300u * VREF_CAL ? g_low + 1u : 0u;
    }
    if (g_on_ticks >= RADIO_MAX_MS || g_low >= 2u) {
        chip_reset(1);
        g_cut = g_low >= 2u ? CUT_VDD : CUT_TIME;
        g_on = 0u;
        return;
    }
    adc_start();
}
static void radio_begin(void)                   /* unmittelbar vor UP */
{
    g_on_ticks = g_low = 0u;
    g_raw_max = g_raw_0;
    g_on = 1u;
    adc_start();
    timer_on();
}
static void chip_off(void)                      /* PA9 zuerst, alles andere danach */
{
    chip_reset(1);
    g_on = 0u;
    timer_off();
    IRQ_OFF();
}

/* --- Zweite Sperre vor dem Bus --- */

enum { X_NONE = 0, X_COUNTRY, X_POWER, X_OFF, X_ON };       /* was die Antwort enthalten muss */
typedef struct {
    uint16_t    cmd;
    uint8_t     set, len, tries, expect;
    const char *name;
    uint8_t     data[8];                        /* Anfang der Nutzlast, Rest 0. Sonderfall Suche: k_escan */
} step_t;
#define ESCAN_AT  17u
#define EVENTS_AT 7u
#define UP_AT     13u
#define STEPS     20u
static const step_t k_step[STEPS] = {
    { 263, 1, 4,  2, X_NONE,    "bus:txglom", { 0 } },
    { 86,  1, 4,  2, X_NONE,    "", { 0 } },
    { 110, 1, 4,  2, X_NONE,    "", { 1 } },
    { 20,  1, 4,  2, X_NONE,    "", { 1 } },
    { 263, 1, 4,  2, X_NONE,    "roam_off", { 1 } },
    { 263, 1, 8,  2, X_NONE,    "bsscfg:sup_wpa2_eapver", { 0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF } },
    { 262, 0, 64, 2, X_NONE,    "ver", { 0 } },
    { 263, 1, BCM_EVENT_MASK_LEN, 2, X_NONE, "event_msgs", { 0 } },     /* nur Ereignis 69 = Byte 8, Bit 5 */
    { 263, 1, 4,  2, X_NONE,    "country", { 'D', 'E' } },
    { 262, 0, 4,  6, X_COUNTRY, "country", { 0 } },
    { 263, 1, 4,  2, X_NONE,    "qtxpower", { TX_QDBM } },
    { 262, 0, 4,  2, X_POWER,   "qtxpower", { 0 } },
    { 162, 0, 4,  2, X_OFF,     "", { 0 } },
    { 2,   1, 0,  2, X_NONE,    "", { 0 } },
    { 162, 0, 4,  2, X_ON,      "", { 0 } },
    { 262, 0, 4,  2, X_POWER,   "qtxpower", { 0 } },
    { 49,  1, 4,  2, X_NONE,    "", { 1 } },
    { 263, 1, 74, 2, X_NONE,    "escan", { 1, 0, 0, 0, 1, 0, 1, 0 } },
    { 3,   1, 0,  2, X_NONE,    "", { 0 } },
    { 162, 0, 4,  2, X_OFF,     "", { 0 } }
};
/* Suche ab Byte 8: kein Name, jede Station, jede Netzart, PASSIV (Byte 51), 150 ms je Kanal, keine Kanalliste */
static const uint8_t k_escan[32] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 150, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF
};
static struct {
    uint32_t at;                                /* zuletzt gesendeter Schritt + 1 */
    uint32_t tries;
    uint32_t id;                                /* Kennung der letzten Anfrage */
    uint8_t  done[STEPS];                       /* Antwort da und richtig */
    uint8_t  seen[STEPS];
    uint32_t status[STEPS], value[STEPS];
    uint32_t t_up, t_scan, t_end;               /* ms */
} g_k;

static uint8_t want_byte(uint32_t step, uint32_t i)
{
    if (step == EVENTS_AT) return i == 8u ? 0x20u : 0u;
    if (step == ESCAN_AT && i >= 44u && i < 44u + sizeof k_escan) return k_escan[i - 44u];
    return i < sizeof k_step[0].data ? k_step[step].data[i] : 0u;
}
/* Ist dieser Rahmen genau die Anfrage "step"? Liest nur f. */
static int is_step(const uint8_t *f, uint32_t len, uint32_t step)
{
    const step_t *k = &k_step[step];
    uint32_t      n, nl_ = 0, i;

    if (len < 28u) return 0;
    n = (uint32_t)f[0] | (uint32_t)f[1] << 8;
    if (k->name[0] != '\0') nl_ = (uint32_t)strlen(k->name) + 1u;
    if (n > len || f[7] != 12u || (f[5] & 15u) != 0u || n != 28u + nl_ + k->len) return 0;
    if (le32(f + 12) != k->cmd || le32(f + 16) != nl_ + k->len || (le32(f + 20) & 0xFFFFu) != (k->set ? 2u : 0u)) return 0;
    if (nl_ != 0u && memcmp(f + 28, k->name, nl_) != 0) return 0;
    for (i = 0; i < k->len; i++) if (f[28u + nl_ + i] != want_byte(step, i)) return 0;
    return 1;
}
/* Wiederholung des letzten Schritts, solange seine Antwort fehlt, oder der naechste nach richtiger Antwort */
static int scan_ok(const uint8_t *f, uint32_t len)
{
    uint32_t s = g_k.at;

    if (s != 0u && !g_k.done[s - 1u]) {
        if (g_k.tries >= k_step[s - 1u].tries || !is_step(f, len, s - 1u)) return 0;
        g_k.tries++;
    } else {
        if (s >= STEPS || !is_step(f, len, s)) return 0;
        g_k.at = s + 1u;
        g_k.tries = 1u;
    }
    g_k.id = le32(f + 20) >> 16;
    return 1;
}
/* Eigene Pruefung jeder Antwort. h = erste 4 Byte, f = Rest des Rahmens ab Byte 4. */
static void answer_seen(const uint8_t *h, const uint8_t *f, uint32_t room)
{
    uint32_t s = g_k.at, n = (uint32_t)h[0] | (uint32_t)h[1] << 8, off = f[3], v, st, dl;
    int      ok;

    if (s == 0u || n < 28u || n > room + 4u || (f[1] & 15u) != 0u || off < 12u || n < off + 16u) return;
    f += off - 4u;
    dl = n - off - 16u;
    s--;
    if (g_k.done[s] || le32(f) != k_step[s].cmd || le32(f + 8) >> 16 != g_k.id) return;
    st = le32(f + 12);
    v = dl >= 4u ? le32(f + 16) : 0u;
    switch (k_step[s].expect) {
    case X_COUNTRY: ok = dl >= 2u && f[16] == (uint8_t)COUNTRY[0] && f[17] == (uint8_t)COUNTRY[1]; break;
    case X_POWER:   ok = dl >= 4u && v >= 1u && v <= TX_QDBM; break;
    case X_OFF:     ok = dl >= 4u && v == 0u; break;
    case X_ON:      ok = dl >= 4u && v != 0u; break;
    default:        ok = 1; break;
    }
    g_k.seen[s] = 1u;
    g_k.status[s] = st;
    g_k.value[s] = v;
    g_k.done[s] = (uint8_t)(st == 0u && ok);
    if (s == ESCAN_AT) g_k.t_scan = now_ms();
}

#ifdef SCHRITT_E_HOST
static uint32_t g_block_at;      /* Stoerung: ab dieser Anfrage passt der Ablauf nicht mehr zum Treiber */
static void hang_here(void)
{
    if (g_block_at != 0u && g_k.at >= g_block_at) { g_block_at = 0u; g_k.at = 1u; g_k.done[0] = 1u; }
    if (g_hang_at != 0u && g_k.at >= g_hang_at) { g_hang_at = 0u; wait_us(20000000u); }
}
#endif

/* --- Bus fuer den Treiber --- */

static int bus_rc(uint32_t rc, int wr, uint32_t fn, uint32_t addr, uint32_t len)
{
    if (rc == 0u) return 0;
    chip_off();                                 /* der erste Busfehler beendet den Lauf, vor und nach UP */
    if (g_bus.n++ == 0u) { g_bus.rc = rc; g_bus.wr = (uint32_t)wr; g_bus.fn = fn; g_bus.addr = addr; g_bus.len = len; }
    return -1;
}
static int b_power(void *ctx, int on)
{
    (void)ctx;
    if (!on) { chip_off(); return 0; }
    if (g_ups != 0u) { ps("  zweiter Start abgelehnt\r\n"); return -1; }
    g_ups++;
    clk(DIV_400K, 0);
    chip_reset(0);
    return 0;
}
static int b_enumerate(void *ctx)               /* wartet, anders als im spaeteren Betrieb */
{
    uint32_t ms = 0, tries = 0, v = 0, rc;

    (void)ctx;
    rc = enumerate(1000u, &ms, &tries);
    kx("  Kartensuche rc=", rc, 8); kv(" ms=", ms); nl();
    if (!rc) rc = cmd52(0, 0u, 7u, 0, &v);
    if (!rc) rc = cmd52(1, 0u, 7u, (v & ~3u) | 2u, 0);
    if (!rc) clk(0u, 1);
    return bus_rc(rc, 0, 0u, 7u, 1u);
}
/* Abgeschaltet heisst: nichts geht mehr an den Chip */
static int cut(void) { return g_bus.n != 0u || (g_k.t_up != 0u && !g_on); }

static int b_write(void *ctx, uint8_t fn, uint32_t addr, const uint8_t *buf, uint32_t len)
{
    uint32_t rc;

    (void)ctx;
    if (cut()) return -1;
    if (fn == 2u) {
        if (!scan_ok(buf, len)) {
            chip_off();
            g_blocked++;
            return -1;
        }
        g_sent++;
        if (g_k.at == UP_AT + 1u && g_k.tries == 1u) {
            ps("  FUNK AN\r\n");
            g_k.t_up = now_ms();
            radio_begin();
        }
    }
    if (len != 1u && (len > sizeof g_a || (len & 3u))) return -1;
    if (len != 1u) memcpy(g_a, buf, len);       /* der Treiber garantiert keine Ausrichtung auf 4 Byte */
    IRQ_OFF();                                  /* das FIFO darf nicht leerlaufen; jeder Transfer hat eine eigene Frist */
    rc = len == 1u ? cmd52(1, fn, addr, buf[0], 0) : cmd53(1, fn, addr, g_a, len, len >= 64u, 0);
    if (g_on) IRQ_ON();
    return bus_rc(rc, 1, fn, addr, len);
}
static int b_read(void *ctx, uint8_t fn, uint32_t addr, uint8_t *buf, uint32_t len)
{
    static uint8_t h[4];
    uint32_t       v = 0, rc;

    (void)ctx;
#ifdef SCHRITT_E_HOST
    hang_here();
#endif
    if (cut()) return -1;
    if (len != 1u && (len > sizeof g_b || (len & 3u))) return -1;
    IRQ_OFF();
    rc = len == 1u ? cmd52(0, fn, addr, 0, &v) : cmd53(0, fn, addr, g_b, len, len >= 64u, 0);
    if (g_on) IRQ_ON();
    if (bus_rc(rc, 0, fn, addr, len) != 0) return -1;
    if (len == 1u) { buf[0] = (uint8_t)v; return 0; }
    memcpy(buf, g_b, len);
    if (fn == 2u && len == 4u && g_hdr == 0u) {
        g_hdr = (g_b[0] & 0xFFFFu) != 0u;
        memcpy(h, g_b, 4u);
    } else if (fn == 2u) {
        g_hdr = 0u;
        answer_seen(h, (const uint8_t *)g_b, len);
    }
    return 0;
}
static int b_irq(void *ctx)                     /* keine Interrupts vom Chip: der Treiber sieht alle 100 ms nach */
{
    (void)ctx;
    return 0;
}

/* --- Ergebnisse --- */

static int show_version(void)
{
    uint32_t i;

    ps("  Version: ");
    for (i = 0; i + 1u < sizeof g_d.version && g_d.version[i] >= ' ' && g_d.version[i] <= '~'; i++) putch(g_d.version[i]);
    nl();
    return i >= 4u;
}
static void show_signed(const char *k, int32_t v) { ps(k); if (v < 0) { putch('-'); v = -v; } pd((uint32_t)v); }
static int done(uint32_t from, uint32_t to)
{
    for (; from <= to; from++) if (!g_k.done[from]) return 0;
    return 1;
}
static void show_answer(const char *what, uint32_t s)
{
    ps("  "); ps(what);
    if (!g_k.seen[s]) { ps(": keine Antwort\r\n"); return; }
    kx(": Status ", g_k.status[s], 8); kx(" Wert ", g_k.value[s], 8); nl();
}
static uint32_t show_scan(void)
{
    uint32_t i, n = 0;

    for (i = 0; i < 15u; i++) {
        if (g_d.scan_n[i] == 0u) continue;
        n += g_d.scan_n[i];
        if (i) kv("  Kanal ", i); else ps("  anderer Kanal");
        kv(": Meldungen ", g_d.scan_n[i]); show_signed(", staerkstes Signal dBm ", g_d.scan_rssi[i]); nl();
    }
    return n;
}

/* --- Ablauf --- */

static int hash_ok(const uint32_t *p, uint32_t len, const uint8_t *want)
{
    sha_t s;

    sha_begin(&s);
    sha_add(&s, (const uint8_t *)p, len);
    return sha_is(&s, want);
}

/* Treiber laufen lassen, solange er im Zustand st ist. Keine Ausgabe: Der Funk kann an sein. */
static void drive(bcm_state_t st, uint32_t limit_ms)
{
    uint32_t t = now_ms();

    while (g_d.state == st && now_ms() - t <= limit_ms && !cut()) {
        bcm_drv_step(&g_d, now_ms());
        wait_us(100);
    }
}
static void show_driver(uint32_t t)
{
    kv("  Treiber: Zustand ", (uint32_t)g_d.state); kv(" Fehler ", (uint32_t)g_d.err); kv(" Startschritt ", g_d.pc);
    kv(" Anfrage ", g_k.at); kv(" nach ms ", t); nl();
}

static void run(void)
{
    static const bcm_bus_t k_bus = { NULL, b_power, b_enumerate, b_write, b_read, b_irq };
    bcm_config_t c;
    uint32_t     t, i, radio;
    int          ok;

    g_uploads = g_hdr = g_ups = g_blocked = g_sent = g_ms = 0u;
    g_on = g_cut = g_on_ticks = g_raw_max = g_raw_at = g_low = g_raw_0 = g_samples = 0u;
    g_last = CYCCNT;
    memset(&g_d, 0, sizeof g_d);
    memset(&g_k, 0, sizeof g_k);
    memset(&g_bus, 0, sizeof g_bus);
#ifndef SCHRITT_E_HOST
    uint32_t *p, sum = 0;

    for (p = __image_start; p < __image_end; p++) sum += *p;
    ps("\r\n=== Schritt E AZ3166, RAM-Programm, bcm_drv.c: Funk kurz ein, passive Suche, kein Join\r\n");
    kx("  Abbildsumme=", sum, 8); kv(" Byte=", (uint32_t)((char *)__image_end - (char *)__image_start)); nl();
#endif
    ps("[1] Dateien und Versorgung\r\n");
    ok = hash_ok(g_blob, FW_LEN, g_want);
    check("Firmware, Pruefsumme wie erwartet", ok);
    if (!ok) return;                            /* der Chip bleibt im Reset */
    ok = hash_ok(g_nv, NV_LEN, g_want_nv);
    check("NVRAM, Pruefsumme wie erwartet", ok);
    if (!ok) return;
    adc_on();
    for (i = 0; i < 16u; i++) {
        adc_start();
        wait_us(200);
        t = adc_value();
        if (t == 0u) { g_raw_0 = 0u; break; }
        if (t > g_raw_0) g_raw_0 = t;
    }
    kv("  Versorgung mV: ", mv(g_raw_0)); kv(", Referenzwert ", VREF_CAL); nl();
    ok = mv(g_raw_0) >= 3100u && mv(g_raw_0) <= 3600u;
    check("Versorgung messbar und 3,1 bis 3,6 V", ok);
    if (!ok) return;                            /* ohne Ueberwachung kein Funk */

    ps("[2] Treiber startet den Chip\r\n");
    sdio_pins(1);
    host_on();
    memset(&c, 0, sizeof c);
    c.fw = (const uint8_t *)g_blob;
    c.fw_len = FW_LEN;
    c.nvram = (const uint8_t *)g_nv;
    c.nvram_len = NV_LEN;
    c.verify = 1u;
    c.scan_only = 1u;
    memcpy(c.country, COUNTRY, 3u);
    c.tx_dbm = TX_DBM;
    t = now_ms();
    ok = bcm_drv_init(&g_d, &k_bus, &c) == 0 && g_d.tx_qdbm == TX_QDBM;
    if (ok) drive(BCM_ST_BOOT, 15000u);
    ok = ok && g_d.state == BCM_ST_CONFIG;
    if (!ok) chip_off();
    show_driver(now_ms() - t);
    check("Firmware geladen, geprueft und bereit", ok);

    if (ok) {
        ps("[3] Einstellungen, Funk, Suche\r\n");
        t = now_ms();
        drive(BCM_ST_CONFIG, 20000u);
        chip_off();                             /* vor jeder Ausgabe, auch nach einem guten Lauf */
        g_k.t_end = now_ms();
        radio = g_k.t_up != 0u ? g_on_ticks : 0u;
        if (g_k.t_up != 0u) ps("  FUNK AUS\r\n");
        show_driver(g_k.t_end - t);
        if (g_blocked != 0u) ps("  GESPERRT: Rahmen gehoert nicht zum Ablauf\r\n");
        if (g_cut == CUT_TIME) ps("  ZEITGEBER: Funk lief zu lange\r\n");
        if (g_cut == CUT_VDD) ps("  ZEITGEBER: Versorgung zu niedrig\r\n");
        if (g_d.fail_step != 0u) {
            kv("  Abbruch bei Schritt ", g_d.fail_step); kv(", letzte Antwort Schritt ", g_d.ans_step);
            kx(" Status ", g_d.ans_status, 8); kx(" Wert ", g_d.ans_value, 8); nl();
        }
        check("Grundeinstellungen angenommen", done(0u, 7u));
        if (g_k.seen[6]) (void)show_version();
        show_answer("Land setzen", 8u);
        show_answer("Land lesen", 9u);
        check("Land vor UP angenommen und bestaetigt", done(8u, 9u));
        show_answer("Leistung setzen", 10u);
        show_answer("Leistung lesen", 11u);
        check("Leistung vor UP angenommen und bestaetigt", done(10u, 11u));
        check("Funk vor UP aus", done(12u, 12u));
        show_answer("UP", 13u);
        check("Funk ein", done(13u, 14u));
        show_answer("Leistung nach UP", 15u);
        check("Leistung nach UP weiter begrenzt", done(15u, 15u));
        show_answer("Suche", 17u);
        kv("  Ende der Suche: Status ", g_d.scan_status); kv(", gemeldet ", g_d.scan_run == 3u); nl();
        i = show_scan();
        if (g_d.scan_run == 3u && i == 0u) ps("  HINWEIS kein Netz gehoert\r\n");
        check("passive Suche sauber beendet", done(16u, 17u) && g_d.scan_run == 3u);
        show_answer("DOWN", 18u);
        check("Funk aus", done(18u, 19u) && g_d.state == BCM_ST_READY);
        kv("  Funkzeit ms ", radio); nl();
        check("Funkzeit in der Grenze, PA9 low", g_k.t_up != 0u && g_cut != CUT_TIME && radio < RADIO_MAX_MS);
        kv("  Versorgung mV: vor UP ", mv(g_raw_0)); kv(", niedrigste ", mv(g_raw_max)); kv(" bei ms ", g_raw_at);
        kv(", Messungen ", g_samples); nl();
        check("Versorgung nie unter 3,0 V", g_cut != CUT_VDD && g_samples != 0u && mv(g_raw_max) >= VDD_MIN_MV);
    }

    ps("[4] Abschluss\r\n");
    if (g_bus.n != 0u) {
        ps(g_bus.wr ? "  Busfehler beim Schreiben: Funktion " : "  Busfehler beim Lesen: Funktion "); pd(g_bus.fn);
        kx(" Adresse=", g_bus.addr, 5); kv(" Byte ", g_bus.len); kx(" rc=", g_bus.rc, 8); nl();
    }
    kv("  Starts ", g_d.starts); kv(", Uploads ", g_d.uploads); kv(", Anfragen ", g_sent); kv(", davon wiederholt ", g_d.resends);
    kv(", gesperrt ", g_blocked); kv(", Busfehler ", g_bus.n); kv(", unlesbare Rahmen ", g_d.rx_bad); nl();
    check("ein Start, ein Upload, nur erlaubte Anfragen, kein Busfehler",
          g_d.starts == 1u && g_d.uploads == 1u && g_d.lock == BCM_LOCK_NONE && g_blocked == 0u && g_bus.n == 0u && g_d.rx_bad == 0u);
    memset(g_b, 0, sizeof g_b);                 /* Reste der Suchergebnisse */
    memset(g_d.buf, 0, sizeof g_d.buf);
}

#ifndef SCHRITT_E_HOST
#include "../common/sdio_start.h"
#endif
