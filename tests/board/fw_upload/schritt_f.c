/*
 * schritt_f.c - Schritt F: einmal mit dem WLAN verbinden, kurz halten, trennen, Funk aus (SCHRITT_F.md).
 *
 * GESPERRT bis zur ausdruecklichen Freigabe fuer Lizenz und SWD. Laeuft nur im RAM des STM32F412.
 * Nicht enthalten sind Firmware, NVRAM und Zugangsdaten. Alle drei werden getrennt geladen. Die Zugangsdaten kommen
 * als Datensatz nach firmware/app/config/edge_config.h. Ohne gueltigen Datensatz bleibt der Chip im Reset.
 * Der Treiber laeuft unveraendert aus firmware/drivers/bcm43362, im Netzbetrieb (cfg.net).
 * Zweite Sperre, unabhaengig vom Treiber: gate_ok() laesst nur die 23 Anfragen aus k_step durch, Byte fuer Byte und in
 * dieser Reihenfolge. Land, Leistung, Netzname und Kennwort muessen dem Datensatz gleichen. Datenrahmen sind gesperrt:
 * Gesendet wird nur, was die Chip-Firmware fuer Anmeldung und Schluessel selbst braucht.
 * Ausgegeben werden nie Netzname, Kennwort oder MAC-Adressen. Alle Kopien werden am Ende geloescht.
 * Zeitgeber, Versorgung und Abschalten wie in Schritt E (funk.h). Ein Start, ein Verbindungsversuch je Lauf.
 * Auf dem Host laeuft derselbe Ablauf gegen den simulierten Chip (tests/host/test_schritt_f.c).
 */
#define BCM_HOST_WPA2 0          /* Anmeldung im Chip, wie damals am Board geprueft */
#define BCM_RSSI_MS    0          /* die zweite Sperre kennt nur die 23 Anfragen */
#define BUFW      512u           /* 2048 Byte */
#define FW_LEN    213732u
#define NV_LEN    1066u
#ifdef SCHRITT_F_HOST
#define FUNK_HOST
#include "schritt_a_host.h"
static uint32_t g_blob[FW_LEN / 4u];
static uint32_t g_nv[(NV_LEN + 3u) / 4u];
static uint8_t  g_rec[324];                 /* Fassung 2 hat 316 Byte, mit MAC-Adresse (Fassung 3) 324 */
static uint8_t  g_want[32], g_want_nv[32];
#else
#define FAULT_CHIP_OFF
#define TICK_HANDLER tick_isr
static void tick_isr(void);
#include "../common/sdio_hw.h"
extern uint32_t __blob[], __nvram[];
extern uint8_t  __config[];
#define g_blob __blob
#define g_nv   __nvram
#define g_rec  __config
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
#include "../../../firmware/app/config/edge_config.c"

#ifdef SCHRITT_F_HOST      /* der Puffer muss genau ein Datensatz sein (Fassung 2: 316 Byte); auf dem Board gibt der Linkerskript 2 KB vor */
typedef char rec_len_matches[(sizeof g_rec == CFG_RECORD_LEN) ? 1 : -1];
#endif

#define RADIO_MAX_MS 30000u
#define JOIN_MS      15000u      /* wie WIFI_JOIN_TIMEOUT_MS */
#define HOLD_MS      5000u

#include "funk.h"

static edge_config_t g_c;        /* Zugangsdaten. Das Kennwort verschwindet, sobald der Chip es angenommen hat */
static uint8_t       g_q;        /* Grenze der Sendeleistung in Viertel-dBm fuer Land und Wunsch */
static uint32_t      g_eth;      /* empfangene Datenrahmen, nur gezaehlt */
#define COUNTRY g_c.country
#define TX_QDBM g_q

/* --- Zweite Sperre vor dem Bus --- */

#define EVENTS_AT  7u
#define COUNTRY_AT 8u
#define POWER_AT   10u
#define UP_AT      12u
#define MAC_AT     14u
#define DIS_AT     19u
#define PMK_AT     20u
#define SSID_AT    21u
#define LEAVE_AT   22u
#define STEPS      23u
static const step_t k_step[STEPS] = {
    { 263, 1, 4,  2, X_NONE,    "bus:txglom", { 0 } },
    { 86,  1, 4,  2, X_NONE,    "", { 0 } },
    { 110, 1, 4,  2, X_NONE,    "", { 1 } },
    { 20,  1, 4,  2, X_NONE,    "", { 1 } },
    { 263, 1, 4,  2, X_NONE,    "roam_off", { 1 } },
    { 263, 1, 8,  2, X_NONE,    "bsscfg:sup_wpa2_eapver", { 0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF } },
    { 262, 0, 64, 2, X_NONE,    "ver", { 0 } },
    { 263, 1, BCM_EVENT_MASK_LEN, 2, X_NONE, "event_msgs", { 0x61, 0x18, 0x01, 0, 0, 0x40, 0, 0 } },    /* 0, 5, 6, 11, 12, 16, 46 */
    { 263, 1, 4,  2, X_NONE,    "country", { 0 } },             /* aus dem Datensatz */
    { 262, 0, 4,  6, X_COUNTRY, "country", { 0 } },
    { 263, 1, 4,  2, X_NONE,    "qtxpower", { 0 } },            /* Grenze, siehe g_q */
    { 262, 0, 4,  2, X_POWER,   "qtxpower", { 0 } },
    { 2,   1, 0,  2, X_NONE,    "", { 0 } },
    { 262, 0, 4,  2, X_POWER,   "qtxpower", { 0 } },
    { 262, 0, 6,  2, X_NONE,    "cur_etheraddr", { 0 } },
    { 263, 1, 8,  2, X_NONE,    "bsscfg:sup_wpa", { 0, 0, 0, 0, 1, 0, 0, 0 } },
    { 165, 1, 4,  2, X_NONE,    "", { 0x80 } },                 /* WPA2-PSK */
    { 134, 1, 4,  2, X_NONE,    "", { 4 } },                    /* AES */
    { 22,  1, 4,  2, X_NONE,    "", { 0 } },
    { 52,  1, 12, 2, X_NONE,    "", { 0 } },                    /* Trennen ohne Verbindung darf scheitern */
    { 268, 1, 68, 2, X_NONE,    "", { 0 } },                    /* Kennwort aus dem Datensatz */
    { 26,  1, 36, 2, X_NONE,    "", { 0 } },                    /* Netzname aus dem Datensatz: ab hier verbindet der Chip */
    { 52,  1, 12, 2, X_NONE,    "", { 0 } }
};
static uint8_t text_byte(const char *s, uint32_t i, uint32_t head2)     /* Laenge, 0, head2, 0, Text, Rest 0 */
{
    uint32_t n = (uint32_t)strlen(s);

    return (uint8_t)(i == 0u ? n : i == 2u ? head2 : i >= 4u && i - 4u < n ? (uint32_t)(uint8_t)s[i - 4u] : 0u);
}
static uint8_t want_byte(uint32_t step, uint32_t i)
{
    switch (step) {
    case COUNTRY_AT: return i < 2u ? (uint8_t)g_c.country[i] : 0u;
    case POWER_AT:   return i == 0u ? g_q : 0u;
    case PMK_AT:     return text_byte(g_c.psk, i, 1u);
    case SSID_AT:    return text_byte(g_c.ssid, i, 0u);
    default:         return i < sizeof k_step[0].data ? k_step[step].data[i] : 0u;
    }
}
#define STATUS_OK(s, st) ((st) == 0u || (s) == DIS_AT)
#define ANSWER_HOOK(s) answer_hook(s)
#define SENT_HOOK(len) do { if (fn == 2u) memset(g_a, 0, len); } while (0)      /* kein Kennwort im Sendepuffer */
static void answer_hook(uint32_t s);

#include "funk_bus.h"

static void answer_hook(uint32_t s)
{
    /* sonst stuenden 4 Byte der MAC-Adresse oder die Laenge von Kennwort und Netzname in der Ausgabe */
    if (s == MAC_AT || s == PMK_AT || s == SSID_AT) g_k.value[s] = 0u;
    if (s == PMK_AT) {
        cfg_wipe(g_b, sizeof g_b);              /* die Antwort kann die Anfrage wiederholen */
        if (g_k.done[s]) cfg_wipe(g_c.psk, sizeof g_c.psk);
    }
}

/* --- Ablauf --- */

static void on_eth(void *ctx, const uint8_t *eth, uint16_t len) { (void)ctx; (void)eth; (void)len; g_eth++; }

static void wipe(void)
{
    cfg_wipe(g_rec, CFG_RECORD_LEN);
    cfg_wipe(&g_c, sizeof g_c);
    cfg_wipe(g_a, sizeof g_a);
    cfg_wipe(g_b, sizeof g_b);
    cfg_wipe(g_d.buf, sizeof g_d.buf);
    cfg_wipe(g_d.ssid, sizeof g_d.ssid);
    cfg_wipe(g_d.psk, sizeof g_d.psk);
    cfg_wipe(g_d.mac, sizeof g_d.mac);
    g_d.ans_value = 0u;                         /* war die letzte Antwort die MAC-Adresse, stehen hier 4 Byte davon */
}

/* Firmware, NVRAM, Datensatz, Versorgung. 0 = der Chip bleibt im Reset. */
static int inputs(void)
{
    uint32_t  i, t;
    cfg_err_t e;
    int       ok;

    ok = hash_ok(g_blob, FW_LEN, g_want);
    check("Firmware, Pruefsumme wie erwartet", ok);
    if (!ok) return 0;
    ok = hash_ok(g_nv, NV_LEN, g_want_nv);
    check("NVRAM, Pruefsumme wie erwartet", ok);
    if (!ok) return 0;
    e = cfg_decode(g_rec, &g_c, NULL);
    cfg_wipe(g_rec, CFG_RECORD_LEN);
    cfg_wipe(g_c.pass, sizeof g_c.pass);        /* Broker-Anmeldung braucht dieser Schritt nicht */
    cfg_wipe(g_c.user, sizeof g_c.user);
    if (e != CFG_OK) { ps("  Datensatz: Mangel bei "); ps(cfg_err_name(e)); nl(); }
    check("Konfiguration vollstaendig und gueltig", e == CFG_OK);
    if (e != CFG_OK) return 0;
    g_q = bcm_tx_qdbm(g_c.country, g_c.tx_dbm);
    ps("  Land "); ps(g_c.country); kv(", Sendeleistung hoechstens Viertel-dBm ", g_q); nl();
    ok = g_q >= 4u && g_q <= BCM_TX_MODULE_QDBM;
    check("Sendeleistung begrenzt", ok);
    if (!ok) return 0;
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
    return ok;
}

/* Verbinden, halten, trennen. Ohne Ausgabe: Der Funk ist an. Rueckgabe: gehaltene Zeit in ms. */
static uint32_t join_hold_leave(uint32_t *t_join)
{
    uint32_t t = now_ms(), held;

    if (bcm_drv_join(&g_d, g_c.ssid, g_c.psk) != 0) return 0u;
    while (bcm_drv_join_status(&g_d) == 1 && now_ms() - t <= JOIN_MS && !cut()) {
        bcm_drv_step(&g_d, now_ms());
        wait_us(100);
    }
    *t_join = now_ms() - t;
    if (!bcm_drv_is_up(&g_d)) return 0u;
    t = now_ms();
    drive(BCM_ST_UP, HOLD_MS);
    held = now_ms() - t;
    if (!bcm_drv_is_up(&g_d) || cut()) return held;
    bcm_drv_leave(&g_d);
    t = now_ms();
    while (!g_k.done[LEAVE_AT] && g_d.state == BCM_ST_READY && now_ms() - t <= BCM_CTRL_TIMEOUT_MS + 500u && !cut()) {
        bcm_drv_step(&g_d, now_ms());
        wait_us(100);
    }
    return held;
}

static void run(void)
{
    static const bcm_bus_t k_bus = { NULL, b_power, b_enumerate, b_write, b_read, b_irq };
    static const char *const k_why[] = { "kein Grund gemeldet", "Netz nicht gefunden", "Netz lehnt ab", "Schluessel abgelehnt, Kennwort pruefen",
                                         "Chip lehnt Einstellung ab", "Verbindung verloren" };
    bcm_config_t c;
    uint32_t     t, radio, held = 0, t_join = 0;
    int          ok;

    g_uploads = g_hdr = g_ups = g_blocked = g_sent = g_ms = g_eth = 0u;
    g_on = g_cut = g_on_ticks = g_raw_max = g_raw_at = g_low = g_raw_0 = g_samples = 0u;
    g_q = 0u;
    g_last = CYCCNT;
    memset(&g_d, 0, sizeof g_d);
    memset(&g_k, 0, sizeof g_k);
    memset(&g_bus, 0, sizeof g_bus);
#ifndef SCHRITT_F_HOST
    uint32_t *p, sum = 0;

    for (p = __image_start; p < __image_end; p++) sum += *p;
    ps("\r\n=== Schritt F AZ3166, RAM-Programm, bcm_drv.c: ein WLAN-Join, halten, trennen, keine Datenrahmen\r\n");
    kx("  Abbildsumme=", sum, 8); kv(" Byte=", (uint32_t)((char *)__image_end - (char *)__image_start)); nl();
#endif
    ps("[1] Dateien, Konfiguration und Versorgung\r\n");
    if (!inputs()) { wipe(); return; }

    ps("[2] Treiber startet den Chip\r\n");
    sdio_pins(1);
    host_on();
    memset(&c, 0, sizeof c);
    c.fw = (const uint8_t *)g_blob;
    c.fw_len = FW_LEN;
    c.nvram = (const uint8_t *)g_nv;
    c.nvram_len = NV_LEN;
    c.verify = 1u;
    c.net = 1u;
    c.on_eth = on_eth;
    memcpy(c.country, g_c.country, 3u);
    c.tx_dbm = g_c.tx_dbm;
    t = now_ms();
    ok = bcm_drv_init(&g_d, &k_bus, &c) == 0 && g_d.tx_qdbm == g_q;
    if (ok) drive(BCM_ST_BOOT, 15000u);
    ok = ok && g_d.state == BCM_ST_CONFIG;
    if (!ok) chip_off();
    show_driver(now_ms() - t);
    check("Firmware geladen, geprueft und bereit", ok);

    if (ok) {
        ps("[3] Einstellungen, Funk, Verbinden, Trennen\r\n");
        t = now_ms();
        drive(BCM_ST_CONFIG, 20000u);
        if (g_d.state == BCM_ST_READY && !cut()) held = join_hold_leave(&t_join);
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
            kx(" Status ", g_d.ans_status, 8); nl();        /* ohne Wert: siehe answer_hook() */
        }
        check("Grundeinstellungen angenommen", done(0u, 7u));
        if (g_k.seen[6]) (void)show_version();
        show_answer("Land setzen", 8u);
        show_answer("Land lesen", 9u);
        check("Land vor UP angenommen und bestaetigt", done(8u, 9u));
        show_answer("Leistung setzen", 10u);
        show_answer("Leistung lesen", 11u);
        check("Leistung vor UP angenommen und bestaetigt", done(10u, 11u));
        show_answer("UP", 12u);
        show_answer("Leistung nach UP", 13u);
        check("Funk ein, Leistung weiter begrenzt", done(12u, 13u));
        check("MAC-Adresse gueltig (wird nicht ausgegeben)", done(MAC_AT, MAC_AT) && g_d.mac_ok);
        show_answer("Kennwort uebergeben", PMK_AT);
        show_answer("Verbinden", SSID_AT);
        kv("  Verbindungsaufbau ms ", t_join); ps(": ");
        ps(held != 0u ? "verbunden" : k_why[(uint32_t)g_d.join_err < sizeof k_why / sizeof k_why[0] ? g_d.join_err : 0]); nl();
        check("verbunden", done(15u, SSID_AT) && held != 0u);
        kv("  gehalten ms ", held); kv(", Verbindungsverluste ", g_d.link_lost); kv(", empfangene Datenrahmen ", g_eth); nl();
        check("Verbindung gehalten", held >= HOLD_MS && g_d.link_lost == 0u);
        show_answer("Trennen", LEAVE_AT);
        check("getrennt", done(LEAVE_AT, LEAVE_AT) && g_d.state == BCM_ST_READY);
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
    wipe();
}

#ifndef SCHRITT_F_HOST
#include "../common/sdio_start.h"
#endif
