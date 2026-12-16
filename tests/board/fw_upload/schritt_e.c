/*
 * schritt_e.c - Schritt E: Funk zum ersten Mal kurz einschalten und einmal passiv suchen (SCHRITT_E.md).
 *
 * GESPERRT bis zur ausdruecklichen Freigabe fuer Lizenz und SWD. Laeuft nur im RAM des STM32F412.
 * Firmware und NVRAM sind hier NICHT enthalten. Beide werden getrennt geladen. Enthalten sind nur Laenge und SHA-256.
 * Der Treiber laeuft unveraendert aus firmware/drivers/bcm43362, im Suchmodus (cfg.scan_only). Kein Join, keine
 * Zugangsdaten. Netznamen und Adressen fremder Geraete werden weder gespeichert noch ausgegeben.
 * Zweite Sperre, unabhaengig vom Treiber: gate_ok() laesst nur die 20 Anfragen aus k_step durch, Byte fuer Byte
 * und in dieser Reihenfolge, die naechste erst nach einer selbst geprueften Antwort.
 * Solange der Funk an ist, laeuft ein Zeitgeber: Er setzt PA9 nach RADIO_MAX_MS oder bei zu wenig Spannung low.
 * Abgeschaltet wird immer zuerst, ausgegeben danach. Ein Start je Lauf, keine Wiederholung.
 * Auf dem Host laeuft derselbe Ablauf mit Zufallsbytes gegen den simulierten Chip (tests/host/test_schritt_e.c).
 */
#define BCM_NET   0              /* Treiber ohne Netzbetrieb: das Abbild bleibt das gepruefte */
#define BUFW      512u           /* 2048 Byte */
#define FW_LEN    213732u
#define NV_LEN    1066u
#ifdef SCHRITT_E_HOST
#define FUNK_HOST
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

#define COUNTRY      "DE"        /* Aufstellort des Boards, Angabe des Nutzers */
#define TX_DBM       3
#define TX_QDBM      12u
#define RADIO_MAX_MS 8000u

#include "funk.h"

/* --- Zweite Sperre vor dem Bus --- */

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
#define ANSWER_HOOK(s) do { if ((s) == ESCAN_AT) g_k.t_scan = now_ms(); } while (0)
static uint8_t want_byte(uint32_t step, uint32_t i)
{
    if (step == EVENTS_AT) return i == 8u ? 0x20u : 0u;
    if (step == ESCAN_AT && i >= 44u && i < 44u + sizeof k_escan) return k_escan[i - 44u];
    return i < sizeof k_step[0].data ? k_step[step].data[i] : 0u;
}

#include "funk_bus.h"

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
