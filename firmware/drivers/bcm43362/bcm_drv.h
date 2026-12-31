/*
 * bcm_drv.h - Ablauf des WLAN-Treibers fuer BCM43362: Chipstart, Firmware-Upload, Anfragen, Join.
 *
 * Eigener Code (C99). Kein SDIO-Zugriff: der Bus kommt ueber bcm_bus_t herein. Kein Heap, keine
 * Warteschleife. bcm_drv_step() macht hoechstens BCM_STEP_BUS_MAX Buszugriffe und kehrt zurueck.
 * Abfolge und Registerwerte aus Apache NuttX, Commit baa5099495546c2a960ce028f02ab3277ed99ca7,
 * drivers/wireless/ieee80211/bcm43xxx (nur gelesen, kein Quelltext uebernommen, ADR-08 Regel 4).
 * Nicht Teil eines Firmware-Builds. Nur gegen einen simulierten Chip geprueft, kein Nachweis am Chip.
 *
 * Firmware und NVRAM des Chips sind nicht enthalten. Sie kommen als Zeiger von aussen (ADR-08 Regel 5).
 */
#ifndef BCM_DRV_H
#define BCM_DRV_H

#include <stdint.h>
#include "bcm_frame.h"

/* 1 = Netzbetrieb (cfg.net) eingebaut. 0 laesst ihn weg, damit das schon gepruefte Testprogramm schritt_e
 * bitgleich bleibt. */
#ifndef BCM_NET
#define BCM_NET 1
#endif
/* 1 = WPA2-Anmeldung auf dem Mikrocontroller (wpa2.c), nur im Netzbetrieb. 0 = der Chip meldet sich selbst an, wie bis 0.8.0:
 * fuer die geprueften Testprogramme und zum Vergleich. Im Abbild steckt immer nur einer der beiden Wege. */
#ifndef BCM_HOST_WPA2
#define BCM_HOST_WPA2 BCM_NET
#endif
#if BCM_HOST_WPA2
#include "wpa2.h"
#endif

#define BCM_RAM_SIZE          0x3C000u
#define BCM_NVRAM_MAX         4096u
#define BCM_UPLOAD_CHUNK      2048u
#define BCM_BUF_SIZE          1600u
#define BCM_RX_MAX            1534u
#define BCM_TX_MAX            1532u
#define BCM_STEP_BUS_MAX      14u

#define BCM_CTRL_RESEND_MS    1000u   /* eine Wiederholung, wie NuttX */
#define BCM_CTRL_TIMEOUT_MS   3000u   /* eigene Wahl; NuttX wartet 10000 */
#define BCM_POLL_MS           100u    /* Nachsehen auch ohne Interrupt */
#define BCM_BUS_ERR_MAX       3u      /* Busfehler in Folge im Betrieb */
#define BCM_REC_TRIES         2u      /* Netzbetrieb: so oft wird ein gescheitertes Lesen eines Statusregisters wiederholt */
#define BCM_REC_WAIT_MS       2u      /* Ruhe auf dem Bus nach dem Abbruchbefehl, wird nie unterschritten */
#define BCM_REC_ROW_MAX       8u      /* so viele Abfragen in Folge duerfen eine Wiederholung brauchen, dann Neustart des Chips */
#define BCM_LOOK_MS           1000u   /* Netzbetrieb, verbunden: so selten wird ohne Meldung nach Rahmen gesehen */
#define BCM_FLUSH_MS          20u     /* so lange darf der Chip brauchen, einen abgebrochenen Rahmen zu verwerfen */
#define BCM_RX_ERR_MAX        8u      /* unlesbare Rahmen in Folge */
#define BCM_SCAN_DWELL_MS     150u    /* passive Suche: so lange je Kanal zuhoeren */
#define BCM_SCAN_TIMEOUT_MS   4000u   /* bis dahin muss die Firmware das Ende der Suche melden */
#define BCM_IDLE_CHECK_MS     30000u  /* Netzbetrieb: so lange nichts gehoert, dann nachfragen, ob der Chip noch lebt */
#ifndef BCM_RSSI_MS
#define BCM_RSSI_MS           10000u  /* Netzbetrieb: Abstand der Abfragen des Empfangspegels, die erste 2 s nach dem Verbinden. 0 = nie */
#endif
#define BCM_CREDIT_CHECK_MS   1000u   /* Netzbetrieb: Senden wartet so lange auf Guthaben, dann nachfragen; die Antwort erneuert es */
#define BCM_PMK_ROUNDS        8u      /* Runden der Kennwortrechnung je Schritt, von 8192 */
#define BCM_POST_MS            300u    /* so lange darf das Auslesen nach einem Ausfall dauern, danach wird der Chip ausgeschaltet */
#define BCM_DUMP_LOG           1024u   /* so viel vom Ende des Chipprotokolls wird aufgehoben */
#define BCM_COUNTRY_TRIES     3u      /* Ruecklesen des Landes; der Chip darf kurz nach dem Setzen ablehnen */
#define BCM_INIT_COUNTRY      (-2)    /* bcm_drv_init(): Laendercode fehlt oder ist ungueltig */
#define BCM_INIT_TXPOWER      (-3)    /* bcm_drv_init(): Sendeleistung fehlt oder ist ungueltig */

/* Obergrenzen der Sendeleistung am Antennenanschluss, in Viertel-dBm. Es gilt immer die kleinste. */
#define BCM_TX_MODULE_QDBM    54u     /* 13,5 dBm: kleinste Angabe im Datenblatt des EMW3166 (802.11n) */
#define BCM_TX_EU_EIRP_QDBM   80u     /* 20 dBm Strahlungsleistung: Beschluss (EU) 2019/1345, Zeile 57c */
#define BCM_TX_ANT_QDB        24u     /* 6 dB Abzug fuer den Antennengewinn, eigene Wahl */
#define BCM_TX_OTHER_QDBM     40u     /* 10 dBm fuer Laender ohne geprueften Grenzwert, eigene Wahl */
#define BCM_TX_MIN_QDBM       4u      /* 1 dBm: kleinster Wert im laufenden Betrieb, wie bei tx_dbm */

/* Sperre gegen endlose Neustarts mit Firmware-Upload */
#define BCM_LOCK_STARTS       3u      /* gescheiterte Starts in Folge */
#define BCM_LOCK_FAILS        5u      /* Ausfaelle jeder Art ohne stabilen Betrieb dazwischen */
#define BCM_STABLE_MS         600000u /* so lange nach "bereit" noch gueltige Rahmen = stabil */

/* Bus zum Chip. Alle Funktionen kehren sofort zurueck. 0 = ok, sonst Fehler. */
typedef struct {
    void *ctx;
    int (*power)(void *ctx, int on);          /* 0: aus und Reset aktiv, 1: an und Reset frei, 2: Chip bleibt an, nur die Seite des Mikrocontrollers neu (Netzbetrieb) */
    int (*enumerate)(void *ctx);              /* SDIO-Karte suchen, 4 Bit, Takt. 0 fertig, 1 laeuft, -1 Fehler */
    int (*write)(void *ctx, uint8_t fn, uint32_t addr, const uint8_t *buf, uint32_t len);
    int (*read)(void *ctx, uint8_t fn, uint32_t addr, uint8_t *buf, uint32_t len);
    int (*irq)(void *ctx);                    /* 1 = Chip meldet etwas */
} bcm_bus_t;

typedef struct {
    const uint8_t *fw;
    uint32_t       fw_len;
    const uint8_t *nvram;
    uint32_t       nvram_len;
    uint8_t        verify;                    /* 1 = Firmware nach dem Upload zuruecklesen */
    uint8_t        oob_irq;                   /* 1 = eigene Interruptleitung statt SDIO-DAT1 */
    uint8_t        probe;                     /* 1 = Abfragemodus: nach dem Start nur Version, MAC-Adresse und
                                               * Funkzustand lesen. Sendet keine Einstellung, schaltet den Funk
                                               * nicht ein und lehnt jeden Join ab. 0 = normaler Betrieb */
    uint8_t        scan_only;                 /* 1 = Suchmodus: Grundeinstellungen, Funk ein, einmal passiv suchen, Funk aus,
                                               * dann "bereit". Lehnt jeden Join ab. Nicht zusammen mit probe */
    char           country[3];                /* Pflicht im normalen Betrieb, ohne Vorgabe: zwei Grossbuchstaben
                                               * und '\0', z. B. "DE" oder "SI". Geht vor dem Einschalten des
                                               * Funks an den Chip. Im Abfragemodus ohne Bedeutung */
    int8_t         tx_dbm;                    /* Pflicht im normalen Betrieb, ohne Vorgabe: Obergrenze der Sendeleistung
                                               * in ganzen dBm, ab 1. 0 = nicht eingestellt. Zu hohe Werte werden auf
                                               * die Grenze fuer Land und Modul gekuerzt, siehe tx_qdbm */
    void         (*on_eth)(void *ctx, const uint8_t *eth, uint16_t len);   /* NULL erlaubt */
    void          *eth_ctx;
#if BCM_NET
    uint8_t        net;                       /* 1 = Netzbetrieb: liest nach dem Einschalten die MAC-Adresse und fragt bei
                                               * stiller Verbindung nach, ob der Chip noch antwortet. 0 = ohne beides */
    uint8_t        mac_set;                   /* 1 = eigene MAC-Adresse (mac) vor dem Einschalten des Funks setzen und
                                               * zuruecklesen; nur mit net. 0 = die Adresse des Chips bleibt */
    uint8_t        mac[6];
    uint8_t        ipv6;                      /* 1 = Multicast fuer IPv6 empfangen: alle Knoten und die eigene Nachbarsuche; nur mit net */
#endif
#if BCM_HOST_WPA2
    int          (*rng)(void *ctx, uint8_t *out, uint32_t len);            /* Pflicht: gepruefter Zufall, 0 = ok. Sonst scheitert jeder Join */
    void          *rng_ctx;
#endif
} bcm_config_t;

typedef enum {
    BCM_ST_OFF = 0,
    BCM_ST_BOOT,                              /* Chipstart bis Firmware laeuft */
    BCM_ST_CONFIG,                            /* Grundeinstellungen */
    BCM_ST_READY,                             /* bereit, nicht verbunden */
    BCM_ST_JOINING,
    BCM_ST_UP,
    BCM_ST_FAILED,                            /* err sagt warum; der naechste Join startet neu */
    BCM_ST_LOCKED                             /* zu viele Ausfaelle: kein Start mehr bis bcm_drv_lock_reset() */
} bcm_state_t;

typedef enum {
    BCM_LOCK_NONE = 0,
    BCM_LOCK_START,                           /* BCM_LOCK_STARTS Starts in Folge gescheitert */
    BCM_LOCK_UNSTABLE                         /* BCM_LOCK_FAILS Ausfaelle ohne stabilen Betrieb */
} bcm_lock_t;

typedef enum {
    BCM_ERR_NONE = 0,
    BCM_ERR_BUS,
    BCM_ERR_ENUM,                             /* keine SDIO-Karte */
    BCM_ERR_FN1,                              /* Funktion 1 nicht bereit */
    BCM_ERR_ALP,                              /* Grundtakt fehlt */
    BCM_ERR_CHIP,                             /* falsche Chipnummer */
    BCM_ERR_IMAGE,                            /* Firmware oder NVRAM fehlt oder passt nicht */
    BCM_ERR_VERIFY,                           /* zurueckgelesene Firmware weicht ab */
    BCM_ERR_CORE,                             /* Prozessorkern laeuft nicht an */
    BCM_ERR_FN2,                              /* Firmware meldet sich nicht */
    BCM_ERR_HT,                               /* schneller Takt fehlt */
    BCM_ERR_CTRL_TIMEOUT,
    BCM_ERR_CTRL_STATUS,
    BCM_ERR_RX,
    BCM_ERR_COUNTRY,                          /* Chip hat das Land nicht bestaetigt, Funk bleibt aus */
    BCM_ERR_TXPOWER,                          /* Chip hat die Begrenzung der Sendeleistung nicht bestaetigt */
    BCM_ERR_RADIO,                            /* Suchmodus: Funkzustand anders als erwartet */
    BCM_ERR_SCAN,                             /* Suchmodus: Suche nicht oder nicht sauber beendet */
    BCM_ERR_MAC                               /* Netzbetrieb: Chip nennt keine brauchbare MAC-Adresse */
} bcm_err_t;

/* Warum der letzte Join scheiterte oder die Verbindung endete (nur mit BCM_NET) */
typedef enum {
    BCM_JOIN_NONE = 0,                        /* kein Grund bekannt, auch: laeuft noch oder Frist des Aufrufers */
    BCM_JOIN_NO_NET,                          /* Netz nicht gefunden */
    BCM_JOIN_REFUSED,                         /* Netz lehnt ab */
    BCM_JOIN_KEY,                             /* Schluesselaushandlung gescheitert, meist falsches Kennwort */
    BCM_JOIN_CHIP,                            /* Chip lehnt eine Einstellung ab */
    BCM_JOIN_LOST                             /* Verbindung stand und ging verloren */
} bcm_join_err_t;

#if BCM_NET
/* Was die Firmware des Chips beim letzten Ausfall hinterlassen hat. Nur im Netzbetrieb und nur, wenn der Chip schon lief: Der
 * Treiber setzt die SDIO-Seite des Chips zurueck, haelt dessen Prozessor an, liest und schaltet erst dann aus. Am Board
 * geprueft: Nach dem Aus- und Einschalten ist das RAM verloren. Aufbau: Linux brcmfmac v6.6, sdio.c (sdpcm_shared_le, rte_log_le, brcmf_trap_info). */
typedef struct {
    uint8_t      st;                          /* 0 noch kein Ausfall, 1 RAM lesbar, aber ohne Datenblock, 2 gelesen, 3 RAM nicht lesbar, 4 Chip nicht erreichbar */
    uint8_t      fresh;                       /* 1 = neu; der Leser setzt zurueck */
    uint32_t     step;                        /* bei 3 und 4: Lese- bzw. Startschritt (k_boot), an dem es scheiterte */
    uint32_t     ptr;                         /* letztes Wort des RAM: Adresse des Datenblocks */
    uint32_t     sh[6];                       /* Merker (512 Annahme verletzt, 1024 Absturz), Adressen, Zeile, Konsole */
    uint32_t     trap[20];                    /* Art, epc, cpsr, spsr, r0 bis r15; nur bei Absturz */
    char         expr[64];                    /* verletzte Annahme */
    uint32_t     log[3];                      /* Ringpuffer: Adresse, Groesse, Schreibstelle */
    uint32_t     got;                         /* davon schon gelesen */
    uint32_t     n;                           /* Zeichen in text */
    char         text[BCM_DUMP_LOG + 1u];
} bcm_dump_t;
#endif

typedef struct {
    uint32_t     magic;                       /* gesetzt, sobald bcm_drv_init() gelaufen ist */
    bcm_bus_t    bus;
    bcm_config_t cfg;
    bcm_state_t  state;
    bcm_err_t    err;
    uint8_t      pc;                          /* Schritt im Startablauf */
    uint8_t      fresh;                       /* 1 = Schritt beginnt gerade */
    uint8_t      hold;                        /* 1 = Wartezeit nach dem Schritt laeuft */
    uint32_t     t_mark;
    uint32_t     pos;                         /* Fortschritt Upload */
    uint32_t     window;
    uint8_t      window_ok;

    bcm_link_t   link;
    uint8_t      cmd;                         /* laufende Anfrage, 0 = keine */
    uint8_t      sent;                        /* 0, 1 oder 2 Sendungen */
    uint8_t      cmd_fresh;
    uint8_t      country_tries;               /* abgelehnte Versuche, das Land zurueckzulesen */
    uint32_t     t_cmd;
    uint8_t      rx_more;
    uint8_t      bus_errs;
    uint8_t      rx_errs;
    uint8_t      abort_due;
    uint32_t     t_poll;

    uint8_t      join_pending;
    uint8_t      leave_pending;
    uint8_t      ssid_sent;
    uint8_t      assoc;
    uint8_t      keyed;
    int8_t       join_rc;                     /* 0 verbunden, 1 laeuft, -1 Fehler */
    char         ssid[33];
#if BCM_HOST_WPA2
    /* Kennwort und PMK: Das Kennwort selbst wird nicht aufgehoben. pmk_id erkennt, ob der gerechnete PMK noch passt. */
    wpa2_t       wpa;
    uint8_t      pmk_id[20];
    uint8_t      pmk;                         /* 0 keiner, 1 wird gerechnet, 2 fertig */
    uint8_t      bssid_ok;                    /* 1 = Router bekannt, Handschlag laeuft */
    uint8_t      keys;                        /* noch in den Chip: WPA2_SET_PTK, WPA2_SET_GTK */
    uint8_t      eap_len;                     /* Antwort in eap wartet auf den Bus */
    uint8_t      eap_early;                   /* Nachricht 1 in eap kam, bevor der Router bekannt war */
    uint8_t      eap[WPA2_TX_MAX];
    uint32_t     pmk_steps;                   /* Diagnose: Schritte der letzten Kennwortrechnung */
#else
    char         psk[64];
#endif

    uint8_t      tx_qdbm;                     /* geltende Obergrenze der Sendeleistung in Viertel-dBm, nach dem Kuerzen */
    char         version[64];                 /* Versionstext der Chip-Firmware */
    uint8_t      mac[6];                      /* nur im Abfrage- und im Netzbetrieb gefuellt */
    uint8_t      radio_up;                    /* nur im Abfragemodus: 1 = Funk ist an */
    uint8_t      ans_step;                    /* letzte beantwortete Anfrage (Schrittnummer, siehe bcm_drv.c) ... */
    uint8_t      fail_step;                   /* Schritt, bei dem der Treiber aufgab, 0 = keiner */
    uint32_t     ans_status;                  /* ... ihr Status aus Sicht der Firmware ... */
    uint32_t     ans_value;                   /* ... und die ersten 4 Byte ihrer Daten */
    uint8_t      scan_run;                    /* Suchmodus: 0 keine, 1 gerade begonnen, 2 laeuft, 3 beendet */
    uint8_t      scan_n[15];                  /* Suchmeldungen je Kanal 1 bis 14, [0] = anderer Kanal. Hoechstens 255 */
    int8_t       scan_rssi[15];               /* staerkstes Signal je Kanal in dBm, gilt nur bei scan_n > 0 */
    uint32_t     scan_status;                 /* Status, mit dem die Firmware die Suche beendet hat */
    uint32_t     t_scan;
    uint32_t     resends;
    uint32_t     rx_bad;                      /* verworfene Rahmen */
    uint32_t     link_lost;
    /* Diagnose, bleibt ueber einen Neustart des Chips erhalten */
    uint32_t     fail_total;                  /* alle Ausfaelle seit bcm_drv_init() */
    bcm_err_t    fail_err;                    /* Grund des letzten Ausfalls ... */
    bcm_state_t  fail_state;                  /* ... und der Zustand davor (Schritt: fail_step) */
    uint8_t      down_event;                  /* Meldung, die zuletzt eine stehende Verbindung beendete, 0 = keine */
    uint32_t     down_status, down_reason;

    bcm_lock_t   lock;                        /* Grund der Sperre */
    uint8_t      start_fails;                 /* gescheiterte Starts in Folge, 0 nach "bereit" */
    uint8_t      fails;                       /* Ausfaelle seit dem letzten stabilen Betrieb */
    uint8_t      ready_seen;                  /* t_ready gilt fuer den laufenden Start */
    uint8_t      alive;                       /* gueltiger Rahmen in diesem Schritt */
    uint32_t     t_ready;
    uint32_t     starts;                      /* alle Chipstarts seit bcm_drv_init(), nur Anzeige */
    uint32_t     uploads;                     /* davon mit begonnenem Firmware-Upload */
#if BCM_NET
    bcm_join_err_t join_err;
    uint8_t      tx_max;                      /* Obergrenze aus bcm_drv_init(). Im Betrieb nie mehr */
    uint8_t      tx_want;                     /* gewuenscht; gilt, sobald es in tx_qdbm steht */
    uint8_t      tx_read;                     /* vom Chip zurueckgemeldet, 0 = unbekannt. Eine Grenze, keine gemessene Leistung */
    uint8_t      tx_refused;                  /* 1 = Chip hat den letzten Wert im Betrieb nicht uebernommen */
    int8_t       rssi;                        /* Empfangspegel des Routers in dBm, 0 = unbekannt */
    uint32_t     t_rssi;                      /* letzte Abfrage */
    uint8_t      mac_ok;                      /* mac gilt (Netzbetrieb) */
    uint8_t      mcast;                       /* Multicast fuer IPv6: 0 nicht verlangt, 1 vom Chip angenommen, 2 abgelehnt */
    uint32_t     t_alive;                     /* letzter gueltiger Rahmen */
    uint32_t     checks;                      /* Nachfragen bei stiller Verbindung oder fehlendem Guthaben */
    uint8_t      tx_wait;                     /* 1 = ein Datenrahmen wartet auf Sendeguthaben */
    /* Erholung nach gescheitertem Lesen eines Statusregisters. Solange rec_wait gesetzt ist, geht nichts auf den Bus. */
    uint8_t      rec_wait;                    /* 1 = Abbruchbefehl gesendet, 2 = Wartezeit laeuft */
    uint8_t      rec_tries;                   /* Wiederholungen der laufenden Erholung */
    uint8_t      rec_row;                     /* Abfragen in Folge, die eine Wiederholung brauchten */
    uint8_t      mail_due;                    /* Nachricht der Chip-Firmware angezeigt, aber noch nicht gelesen */
    uint32_t     t_rec;
    /* Diagnose, bleibt ueber einen Neustart des Chips erhalten */
    uint32_t     rec_ok[BCM_REC_TRIES];       /* erholt mit der ersten bzw. zweiten Wiederholung */
    uint32_t     rec_fail;                    /* nicht erholt: Neustart des Chips */
    uint32_t     rec_abort_fail;              /* gescheiterte Abbruchbefehle */
    uint8_t      rec_reg;                     /* zuletzt betroffen: 1 = Interruptstatus, 2 = Nachricht */
    uint16_t     rec_ready, rec_clock;        /* Bereitschaft der Funktionen und Takt danach, 256 = nicht lesbar */
    uint16_t     rec_byte;                    /* unterstes Byte des Interruptstatus einzeln gelesen, 256 = nicht lesbar */
    /* Empfang. Anlass eines Lesens: 0 = Chip hat etwas gemeldet, 1 = Folge nach einem Rahmen, 2 = ohne Meldung */
    uint8_t      look;                        /* 1 = Meldung liegt vor, 2 = nach dem Aufraeumen noch einmal nachsehen */
    uint8_t      rx_cls;
    uint8_t      flush;                       /* 1 = Aufraeumen beginnt, 2 = laeuft. Solange geht sonst nichts auf den Bus */
    uint32_t     t_look, st_last;
    uint32_t     rx_n[3], rx_f[3];            /* gelesene Rahmenkoepfe je Anlass, davon gescheitert */
    uint32_t     rx_pay_f;                    /* gescheiterte Rahmeninhalte */
    uint32_t     rx_found;                    /* Rahmen, die ohne Meldung gefunden wurden */
    uint32_t     flush_ok, flush_open;        /* Aufraeumen beendet bzw. nach BCM_FLUSH_MS aufgegeben */
    uint32_t     rx_f_st;                     /* letzter Interruptstatus vor dem letzten Fehler */
    uint32_t     rx_f_left;                   /* Restlaenge laut Chip nach dem Abbruch, 65535 = nicht lesbar */
    bcm_dump_t   dump;
    uint32_t     t_post;
    uint8_t      post;                        /* 1, 2 = Auslesen nach dem Ausfall laeuft, der Zustand ist schon BCM_ST_FAILED */
    uint32_t     mail_n, mail;                /* Nachrichten der Chip-Firmware: Zahl und letzter Inhalt */
#endif
    uint8_t      buf[BCM_BUF_SIZE];
} bcm_drv_t;

/* Einmal je Neustart des Mikrocontrollers. Uebernimmt Bus und Einstellungen, der Chipstart beginnt mit dem
 * naechsten Schritt. d muss vorher genullt sein (statischer Speicher).
 * 0 = ok, 1 = war schon initialisiert: nichts geaendert, auch keine Sperre aufgehoben, -1 = falscher Aufruf,
 * BCM_INIT_COUNTRY = Laendercode, BCM_INIT_TXPOWER = Sendeleistung fehlt oder ist ungueltig. Bei negativen
 * Werten ist nichts uebernommen: Der Chip wird nicht eingeschaltet, und jeder Join wird abgelehnt, bis ein
 * Aufruf mit gueltigen Angaben gelingt. */
int  bcm_drv_init(bcm_drv_t *d, const bcm_bus_t *bus, const bcm_config_t *cfg);

/* 1 = zwei Grossbuchstaben und Endezeichen. Prueft nur die Form, nicht ob es das Land gibt.
 * "XX" (weltweit) ist kein Land und wird abgelehnt. */
int  bcm_country_valid(const char country[3]);

/* Obergrenze, die der Chip fuer Land und Wunsch in dBm bekommt, in Viertel-dBm. Nie mehr als BCM_TX_MODULE_QDBM.
 * 0 = Land ungueltig oder Wunsch kleiner als 1 dBm. */
uint8_t bcm_tx_qdbm(const char country[3], int8_t dbm);

/* Arbeit in kleinen Schritten. In jedem Durchlauf der Hauptschleife aufrufen. */
void bcm_drv_step(bcm_drv_t *d, uint32_t now_ms);

/* Verbindungswunsch (WPA2-PSK). Startet den Chip neu, falls er aus oder ausgefallen ist.
 * 0, oder -1 bei falschen Angaben, im Zustand BCM_ST_LOCKED, im Abfrage- und im Suchmodus. */
int  bcm_drv_join(bcm_drv_t *d, const char *ssid, const char *psk);

/* 0 = verbunden, 1 = laeuft, -1 = fehlgeschlagen. Keine eigene Frist: die setzt der Aufrufer. */
int  bcm_drv_join_status(const bcm_drv_t *d);
int  bcm_drv_is_up(const bcm_drv_t *d);
#if BCM_NET
/* Obergrenze der Sendeleistung im Betrieb aendern (nur Netzbetrieb), in Viertel-dBm: BCM_TX_MIN_QDBM bis tx_max. Ist der Chip gerade
 * nicht bereit, geht der Wert mit dem naechsten Start oder vor dem naechsten Join hinaus. 0 = vorgemerkt, -1 = nicht erlaubt. */
int  bcm_drv_set_tx(bcm_drv_t *d, uint8_t qdbm);
/* 0 = vom Chip bestaetigt, 1 = steht noch aus, -1 = abgelehnt, es gilt tx_read */
int  bcm_drv_tx_status(const bcm_drv_t *d);
#endif
void bcm_drv_leave(bcm_drv_t *d);
void bcm_drv_off(bcm_drv_t *d);               /* im Zustand BCM_ST_LOCKED ohne Wirkung */

/* Hebt die Sperre auf und setzt beide Fehlerzaehler zurueck. Nur fuer einen ausdruecklichen Auftrag der
 * Anwendung oder des Nutzers, nicht fuer automatische Wiederholungen. Startet nichts: das tut der naechste Join. */
void bcm_drv_lock_reset(bcm_drv_t *d);

/* Sendet einen Ethernet-Rahmen. 0, oder BCM_E_* (BCM_E_CREDIT = spaeter erneut versuchen).
 * Im Netzbetrieb bleibt ein Rahmen Guthaben fuer Steuerbefehle frei, wie bei Linux brcmfmac. Sonst koennte ein Netz,
 * das nie antwortet, den Treiber stumm machen: Der Chip erneuert das Guthaben nur mit eigenen Rahmen. */
int  bcm_drv_send(bcm_drv_t *d, const uint8_t *eth, uint16_t len);

#endif
