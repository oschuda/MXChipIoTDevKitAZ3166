/*
 * chip_sim.h - Simulierter BCM43362 am SDIO-Bus fuer Host-Tests (Stufe 2).
 *
 * Eigener Code. Bildet nur nach, was Treiber sehen: Register, RAM, Kernsteuerung, Rahmen, Ereignisse.
 * Nutzt absichtlich NICHT bcm_frame.c, damit sich Fehler dort nicht gegenseitig aufheben.
 * Regelverstoesse des Treibers werden in "violations" gezaehlt. Kein Nachweis am echten Chip.
 * Zustand nach dem Reset, Grundtakt und Registerverhalten folgen den Board-Tests tests/board/sdio_basis
 * und tests/board/fw_upload (Schritt A bis D): bis zu den Antworten auf Version,
 * MAC-Adresse und Funkzustand. Alles andere (Einstellungen, Ereignisse, Join) ist weiter eine Annahme.
 */
#ifndef CHIP_SIM_H
#define CHIP_SIM_H

#include <stdint.h>

#define SIM_RAM      0x3C000u
#define SIM_Q        48u
#define SIM_FRAME    1600u
#define SIM_TRACE    64u

typedef struct {
    /* --- Vorgaben: was ein korrekter Upload enthalten muss --- */
    const uint8_t *fw;
    uint32_t       fw_len;
    const uint8_t *nvram;
    uint32_t       nvram_len;
    const char    *ap_ssid;
    const char    *ap_psk;

    /* --- Stoerungen (0 = aus) --- */
    int      no_card;               /* enumerate schlaegt fehl */
    int      card_silent;           /* enumerate wird nie fertig */
    int      no_fn1;
    int      no_alp;
    int      wrong_chip;
    int      arm_dead;              /* Kern bleibt im Reset */
    int      no_fn2;
    int      no_ht;
    int      corrupt_ram_write;     /* n-ter RAM-Schreibzugriff kippt ein Bit (ab 1) */
    uint32_t bus_fail_at;           /* ab diesem Zugriff (ab 1) ... */
    uint32_t bus_fail_n;            /* ... schlagen so viele Zugriffe fehl */
    int      irq_dead;
    /* Aussetzer: Lesen von Registern des inneren Busses scheitert, Schreiben und Einzelbyte gehen (Board: Zeitablauf der Daten) */
    int      stall;                 /* 1 = bis zum Abbruchbefehl an Funktion 1, 2 = erst wenn danach auch das Fenster neu gesetzt ist, 3 = fuer immer */
    uint32_t stall_reg;             /* ungleich 0: nur dieses Register */
    uint32_t stall_ms;              /* so lange dauert jedes gescheiterte Lesen; der Test stellt seine Uhr um lag vor */
    uint32_t rx_stall;              /* so viele Rahmenkoepfe sind nicht lesbar (Zeitablauf der Daten) */
    uint32_t flush_polls;           /* so oft meldet der Chip nach dem Abbruch noch eine Restlaenge. Wer vorher weiterliest, verklemmt ihn (angenommen) */
    int      abort_refused;         /* Abbruchbefehl an Funktion 1 scheitert, wirkt aber */
    int      no_credit;
    uint8_t  credit_window;         /* 0 = Vorgabe 6 */
    uint32_t drop_at;               /* ab dieser Anfrage (ab 1) ... */
    uint32_t drop_n;                /* ... bleiben so viele unbeantwortet */
    uint32_t slow_at;               /* diese Anfrage wird erst nach slow_ms beantwortet */
    uint32_t slow_ms;
    uint32_t answer_ms;             /* Antwortzeit. 0 = sofort, wie am Chip: beim ersten Nachsehen da (Schritt D) */
    int      dup_answers;
    uint32_t bad_cmd;               /* dieses Kommando bekommt bad_status */
    const char *bad_name;           /* oder diese Variable */
    uint32_t bad_status;
    uint32_t bad_at;                /* oder die wievielte Anfrage (ab 1) */
    uint32_t country_busy;          /* so viele Leseanfragen nach dem Land scheitern mit Fehlerstatus */
    const char *country_other;      /* Chip uebernimmt stillschweigend dieses Land statt des gesetzten */
    uint32_t tx_other;              /* ungleich 0: Chip uebernimmt stillschweigend diesen Leistungswert */
    int      up_ignored;            /* UP wird bestaetigt, der Funk bleibt aus */
    int      down_ignored;          /* DOWN wird bestaetigt, der Funk bleibt an */
    int      scan_silent;           /* Suche beginnt, ihr Ende wird nie gemeldet */
    uint32_t scan_end;              /* Status am Ende der Suche, 0 = ordentlich */
    uint32_t scan_nets;             /* so viele Netze hoert die Suche */
    int      scan_fast;             /* Ergebnisse liegen vor der Antwort auf die Suchanfrage bereit */
    int      tx_zero;               /* Chip meldet als Leistung immer 0 */
    int      tx_reset_at_up;        /* UP setzt die Leistung auf die Vorgabe der Firmware zurueck */
    int      disassoc_error;        /* Trennen ohne Verbindung meldet einen Fehler */
    int      ap_silent;             /* Join bleibt ohne Ereignis */
    uint32_t ap_status;             /* ungleich 0: Netz lehnt mit diesem Status ab */
    uint32_t lose_after;            /* ungleich 0: so viele ms nach dem Verbinden trennt der Access Point ... */
    uint32_t lose_type;             /* ... mit diesem Ereignis, 0 = 5 (Abmeldung) */
    int      psk_first;             /* Ereignisse in anderer Reihenfolge */
    int      cores_running;         /* Kerne laufen nach dem Einschalten (echter Chip: beide im Reset) */
    int      bus_needs_alp;         /* Gegenfall zum echten Chip: Grundtakt endet ohne Anforderung, Bus braucht ihn */
    int      hang;                  /* Chip antwortet auf nichts mehr */

    int      radio_at_boot;         /* Funk ist nach dem Start schon an (soll nicht vorkommen) */
    uint8_t  mac[6];                /* Antwort auf cur_etheraddr, erfundene Vorgabe in chip_sim_init(); ein Setzen aendert sie */
    int      mac_refuse;            /* Setzen von cur_etheraddr wird scheinbar angenommen, die Adresse bleibt */
    uint8_t  mcast[60];             /* zuletzt gesetzte Liste "mcast_list", je 6 Byte. Anderer Multicast fuer IPv6 (33:33:...) kommt nicht durch */
    uint32_t mcast_n, mcast_sets, mcast_lost;
    uint32_t mac_sets;              /* Zahl der Setzen-Anfragen cur_etheraddr */
    uint32_t mac_sets_after_up;     /* davon nach dem ersten UP (darf nicht vorkommen) */
    uint32_t short_answers;         /* ungleich 0: Antworten enthalten hoechstens so viele Datenbyte */
    int      pad_zero;              /* hinter dem Rahmen stehen Nullen statt 0xA5 */
    uint32_t run_ms;                /* Zeit vom Start des ARM-Kerns bis bereit, 0 = Vorgabe 240 */
    int      res_dead;              /* Zuruecksetzen der SDIO-Seite holt den inneren Bus nicht zurueck */
    uint32_t resets;                /* so oft zurueckgesetzt */
    uint32_t shared;                /* ungleich 0: Firmware schreibt beim Start diese Adresse ans RAM-Ende */
    uint32_t shared_flags;          /* ... und diesen Wert dorthin */

    void   (*on_eth)(void *ctx, const uint8_t *eth, uint32_t len);      /* Gegenstelle im Funknetz. NULL = Echo */
    void    *eth_ctx;

    /* Anmeldung durch den Treiber (sim_ap.c setzt das): Der Chip verbindet nur, EAPOL geht durch, Datenrahmen erst mit beiden Schluesseln */
    void    *wpa_ctx;               /* NULL = der Chip meldet sich selbst an */
    void   (*wpa_assoc)(void *ctx);
    void   (*wpa_eapol)(void *ctx, const uint8_t *eth, uint32_t len);
    int    (*wpa_key)(void *ctx, const uint8_t *k);     /* 164 Byte von "wsec_key", 0 = gut */
    void   (*wpa_time)(void *ctx, uint32_t now);
    uint8_t  bssid[6];
    int      keyed;                 /* 1 = Paarschluessel, 2 = Gruppenschluessel */
    int      leak;                  /* 1 = auch Datenrahmen vor den Schluesseln zustellen */

    /* --- Beobachtung --- */
    uint32_t violations;
    char     what[96];              /* erster Verstoss */
    uint32_t ops;                   /* Buszugriffe */
    uint32_t lag;                   /* durch stall_ms verbrauchte Zeit, holt der Test ab */
    uint32_t flush_left;
    uint32_t empty_reads;           /* Rahmenkoepfe gelesen, obwohl nichts bereitlag */
    uint32_t aborts1;               /* Abbruchbefehle an Funktion 1 */
    uint32_t stall_reads;           /* daran gescheiterte Lesezugriffe */
    uint32_t quiet_min;             /* kuerzeste Ruhe auf dem Bus nach einem solchen Abbruch, Vorgabe 0xFFFFFFFF */
    uint32_t t_abort;
    int      quiet;                 /* 1 = seit dem Abbruch noch kein Zugriff */
    uint32_t power_ups;             /* Einschaltvorgaenge */
    uint32_t boots;                 /* erfolgreich gestartete Firmware */
    uint32_t requests;
    uint32_t data_frames;
    uint32_t mail_acks;
    uint32_t ups;                   /* Befehl UP */
    uint32_t up_ops;                /* Buszugriffe bis zum ersten UP, 0 = keines */
    uint32_t radio_ms;              /* laengste Zeit mit eingeschaltetem Funk */
    uint32_t scans;
    uint32_t radio_no_limit;        /* Funk eingeschaltet, ohne dass eine Sendeleistung gesetzt war (NuttX tut das) */
    uint32_t radio_no_country;      /* Funk eingeschaltet, ohne dass ein Land gesetzt war (NuttX tut das) */
    uint32_t rssi_asked;                             /* Abfragen des Empfangspegels, in requests enthalten */
    int32_t  rssi;                                   /* gemeldeter Empfangspegel, 0 = -52 dBm */
    uint32_t trace_n;
    struct { uint32_t cmd; uint8_t set; char name[32]; uint32_t len; uint8_t data[80]; } trace[SIM_TRACE];

    /* --- Zustand --- */
    uint32_t now;
    int      powered;
    uint32_t t_power;
    int      present;
    uint8_t  f0[256];
    uint16_t blk[3];
    uint32_t t_fn1;
    uint8_t  clk;
    uint32_t t_clk;
    int      alp_held;              /* Grundtakt lief beim letzten Schreiben von clk schon */
    int      alp_seen;
    int      fn2_seen;
    uint8_t  win[3];
    uint8_t  ram[SIM_RAM];
    uint32_t ram_writes;
    uint32_t ioctl[2];              /* 0 = ARM, 1 = RAM-Kern */
    uint32_t reset[2];
    int      running;               /* Firmware gueltig und gestartet */
    uint32_t t_run;
    int      announced;
    uint32_t intstatus;
    uint32_t hostmask;
    uint8_t  funcmask;
    uint8_t  rx_seq;                /* naechste erwartete Nummer vom Host */
    uint8_t  credit;
    uint8_t  out_seq;
    uint32_t q_n;
    uint32_t q_pos;
    struct { uint32_t due; uint32_t len; uint8_t seen; uint8_t f[SIM_FRAME]; } q[SIM_Q];
    uint8_t  evmask[17];
    int      radio;
    uint32_t t_radio;
    uint32_t passive;
    uint32_t qtxpower;              /* Viertel-dBm, nach jedem Start 127 = nur Grenzen der Firmware (angenommen) */
    char     country[3];            /* leer nach jedem Start */
    uint32_t infra, wpa_auth, wsec, sup_wpa;
    char     pmk[65];
    uint8_t  wpaie[64];
    uint32_t wpaie_len;
    int      assoc;
    uint32_t t_assoc;
} chip_sim_t;

void chip_sim_init(chip_sim_t *s);              /* alles auf 0, danach Vorgaben setzen */
void chip_sim_time(chip_sim_t *s, uint32_t now_ms);

/* passt auf bcm_bus_t, ctx = chip_sim_t */
int  chip_sim_power(void *ctx, int on);
int  chip_sim_enumerate(void *ctx);
int  chip_sim_write(void *ctx, uint8_t fn, uint32_t addr, const uint8_t *buf, uint32_t len);
int  chip_sim_read(void *ctx, uint8_t fn, uint32_t addr, uint8_t *buf, uint32_t len);
int  chip_sim_irq(void *ctx);

void chip_sim_event(chip_sim_t *s, uint32_t type, uint32_t status, uint32_t reason, uint16_t flags);
void chip_sim_lose(chip_sim_t *s, uint32_t type, uint32_t reason);       /* Access Point trennt: Ereignis und Link weg */
int  chip_sim_eth(chip_sim_t *s, const uint8_t *eth, uint32_t len, uint32_t delay);      /* Rahmen aus dem Funknetz, 0 = angenommen */
void chip_sim_raw(chip_sim_t *s, const uint8_t *f, uint32_t len);

#endif
