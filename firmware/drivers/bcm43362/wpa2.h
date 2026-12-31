/*
 * wpa2.h - WPA2-Anmeldung als Teilnehmer (IEEE 802.11, 4-Wege- und Gruppenschluessel-Handschlag), eigener Code, C99.
 *
 * Kennt weder Bus noch Chip noch Uhr: bekommt EAPOL-Rahmen, liefert Antwortrahmen und Schluessel. Nur WPA2-PSK mit AES (CCMP),
 * auch fuer den Gruppenschluessel; TKIP, WPA3 und PMF gibt es nicht. Verschluesselt werden die Funkdaten im Chip.
 *
 * Festgelegt (je Punkt ein Test und eine Gegenprobe):
 *  - ab Nachricht 3 gilt nur ein Rahmen mit richtiger Pruefsumme, der Vergleich haengt nicht vom Inhalt ab
 *  - der Wiederholungszaehler muss steigen, er wird erst nach bestandener Pruefsumme uebernommen
 *  - eine wiederholte Nachricht 3 oder Gruppennachricht wird beantwortet, setzt aber keinen Schluessel neu (KRACK, CVE-2017-13077 bis 13082)
 *  - Zufall kommt von aussen; fehlt er, gibt es keine Antwort
 *  - eine unechte Nachricht 1 verwirft keinen geltenden Schluessel
 */
#ifndef WPA2_H
#define WPA2_H

#include <stdint.h>
#include "sys_sha1.h"

#define WPA2_ETHERTYPE   0x888Eu
#define WPA2_RSN_LEN     22u
#define WPA2_TX_MAX      135u                 /* laengste Antwort (Nachricht 2) samt Ethernet-Kopf */

/* Netzbeschreibung des Teilnehmers. Muss gleich in der Anmeldung (Chip-Variable "wpaie") und in Nachricht 2 stehen */
extern const uint8_t wpa2_rsn[WPA2_RSN_LEN];

/* Ergebnis von wpa2_rx(), Bits */
#define WPA2_SEND        1u                   /* Antwort liegt in out. Muss draussen sein, bevor ein Schluessel gesetzt wird */
#define WPA2_SET_PTK     2u                   /* w->tk in den Chip */
#define WPA2_SET_GTK     4u                   /* w->gtk, w->gtk_index, w->gtk_rsc in den Chip */

/* Warum der letzte Rahmen verworfen wurde */
typedef enum {
    WPA2_OK = 0,
    WPA2_E_FORM,                              /* Laenge, Art oder Absender passt nicht */
    WPA2_E_RNG,                               /* kein Zufall */
    WPA2_E_MIC,                               /* Pruefsumme falsch */
    WPA2_E_REPLAY,                            /* Zaehler nicht gestiegen */
    WPA2_E_STATE,                             /* Nachricht passt nicht zum Stand */
    WPA2_E_KEYDATA,                           /* Schluesseldaten nicht auspackbar oder unvollstaendig */
    WPA2_E_CIPHER                             /* Netz verlangt etwas anderes als WPA2-PSK mit AES */
} wpa2_err_t;

typedef struct {
    int (*rng)(void *ctx, uint8_t *out, uint32_t len);       /* 0 = ok */
    void         *rng_ctx;
    sys_pbkdf2_t  kdf;                        /* kdf.key ist nach dem Rechnen der PMK */
    uint8_t       aa[6], spa[6];              /* Router, eigene Adresse */
    uint8_t       anonce[32], snonce[32];     /* des laufenden Handschlags */
    uint8_t       tptk[48];                   /* noch unbestaetigt: KCK, KEK, TK */
    uint8_t       kck[16], kek[16];           /* bestaetigt */
    uint8_t       tk[16];                     /* bis wpa2_tk_done() */
    uint8_t       gtk[16], gtk_rsc[6], gtk_index;
    uint8_t       replay[8];
    uint8_t       have_t, have_ptk, have_gtk, have_replay;
    /* Diagnose, ohne Geheimnisse */
    uint8_t       err;                        /* wpa2_err_t des zuletzt verworfenen Rahmens */
    uint8_t       last;                       /* letzte beantwortete Nachricht: 1, 3, 5 = Gruppenschluessel */
    uint16_t      n1, n3, n5, bad;            /* seit wpa2_start(): beantwortet je Art, verworfen */
} wpa2_t;

/* PMK rechnen: ssid und psk hoechstens 32 und 63 Zeichen. Nach wpa2_pmk_begin() so oft wpa2_pmk_step(), bis 1 kommt.
 * Der PMK bleibt fuer weitere Anmeldungen am selben Netz stehen. */
void wpa2_pmk_begin(wpa2_t *w, const char *ssid, const char *psk);
int  wpa2_pmk_step(wpa2_t *w, uint32_t rounds);

/* Neue Anmeldung am Router aa mit der eigenen Adresse spa. Loescht alle Sitzungsschluessel, nicht den PMK. */
void wpa2_start(wpa2_t *w, const uint8_t aa[6], const uint8_t spa[6]);
/* Verbindung beendet: Sitzungsschluessel loeschen */
void wpa2_stop(wpa2_t *w);

/* Ein Ethernet-Rahmen mit EtherType 0x888E. eth wird veraendert (Pruefsumme genullt, Schluesseldaten ausgepackt) und danach geloescht.
 * Rueckgabe: WPA2_*-Bits oder 0 = verworfen (w->err). Antwort in out, Laenge in *out_len. */
uint32_t wpa2_rx(wpa2_t *w, uint8_t *eth, uint32_t len, uint8_t out[WPA2_TX_MAX], uint32_t *out_len);

void wpa2_tk_done(wpa2_t *w);                 /* tk ist im Chip: hier loeschen */

#endif
