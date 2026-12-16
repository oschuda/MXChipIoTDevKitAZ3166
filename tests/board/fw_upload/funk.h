/*
 * funk.h - gemeinsamer Teil der Testprogramme mit Funk (Schritt E und F): Uhr, Versorgung, Zeitgeber, Abschalten.
 * Wird als Text eingebunden, nach bcm_drv.c. Das Programm legt vorher RADIO_MAX_MS fest, auf dem Host auch FUNK_HOST.
 */
#ifndef FUNK_H
#define FUNK_H

#define VDD_MIN_MV   3000u       /* Mindestspannung des EMW3166 laut Datenblatt */

#ifndef FUNK_HOST           /* Abbild ohne C-Bibliothek */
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

static bcm_drv_t g_d;
static uint32_t  g_ups;          /* Einschaltvorgaenge */
static uint32_t  g_blocked;      /* von gate_ok() abgewiesene Rahmen */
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

#ifndef FUNK_HOST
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

#ifdef FUNK_HOST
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

/* --- Anfragen, die das Programm zulaesst (Tabelle k_step im Programm, Pruefung in funk_bus.h) --- */

enum { X_NONE = 0, X_COUNTRY, X_POWER, X_OFF, X_ON };       /* was die Antwort enthalten muss */
typedef struct {
    uint16_t    cmd;
    uint8_t     set, len, tries, expect;
    const char *name;
    uint8_t     data[8];                        /* Anfang der Nutzlast, Rest 0. Sonderfall Suche: k_escan */
} step_t;

#endif
