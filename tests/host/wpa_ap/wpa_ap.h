/*
 * wpa_ap.h - Router-Seite der WPA2-Anmeldung fuer Host-Tests. Eigener Code, rechnet mit OpenSSL (libcrypto) und nutzt absichtlich
 * weder sys_sha1/sys_aes noch wpa2.c, damit sich Fehler dort nicht gegenseitig aufheben.
 */
#ifndef WPA_AP_H
#define WPA_AP_H

#include <stdint.h>

#define AP_FRAME 512u

typedef struct {
    uint8_t  pmk[32], aa[6], spa[6];
    uint8_t  anonce[32], snonce[32];
    uint8_t  ptk[48];                         /* gilt nach richtiger Nachricht 2 */
    uint8_t  gtk[16], gtk_index, rsc[6];
    uint64_t replay;                          /* des naechsten Rahmens */
    uint64_t sent;                            /* des letzten Rahmens */
    int      ptk_ok, done;                    /* done: Nachricht 4 war richtig */
    uint32_t m2, m4, g2, bad;                 /* richtige Antworten, falsche */
} wpa_ap_t;

typedef struct { uint8_t f[AP_FRAME]; uint32_t len; } ap_frame_t;

void ap_init(wpa_ap_t *a, const char *ssid, const char *psk, const uint8_t aa[6], const uint8_t spa[6]);
/* Rahmen bauen. m3 und g1 enthalten die Schluesseldaten im Klartext, bis ap_seal() sie einpackt und die Pruefsumme setzt.
 * Dazwischen kann der Test sie veraendern. */
void ap_m1(wpa_ap_t *a, ap_frame_t *o);
void ap_m3(wpa_ap_t *a, ap_frame_t *o);
void ap_g1(wpa_ap_t *a, ap_frame_t *o);
void ap_data(ap_frame_t *o, const uint8_t *d, uint32_t n);    /* andere Schluesseldaten (Klartext) */
void ap_seal(const wpa_ap_t *a, ap_frame_t *o);
void ap_mic(const uint8_t kck[16], ap_frame_t *o);            /* nur die Pruefsumme */
/* Antwort pruefen: 2, 4 oder 5 (Gruppe) = richtig, 0 = falsch */
int  ap_rx(wpa_ap_t *a, const uint8_t *eth, uint32_t len);

#endif
