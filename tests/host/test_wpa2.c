/*
 * test_wpa2.c - WPA2-Anmeldung (wpa2.c) gegen den Testrouter wpa_ap.c: guter Ablauf, jede Sicherheitsregel, Zufallsrahmen.
 * Jeder Rahmen liegt in einem eigenen, genau passenden Speicherblock, damit AddressSanitizer jedes Lesen dahinter meldet.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wpa2.h"
#include "wpa_ap.h"

#ifndef FUZZ
#define FUZZ 100000u                         /* Zufallsrahmen */
#endif
#define SSID "TESTNETZ"
#define PSK  "testpass123"

static unsigned g_n, g_bad;
#define CHECK(what, c) do { g_n++; if (!(c)) { g_bad++; printf("FEHLER %s (Zeile %d)\n", what, __LINE__); } } while (0)

static const uint8_t AA[6] = { 0x02, 0x10, 0x20, 0x30, 0x40, 0x50 }, SPA[6] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static uint32_t g_rng = 1, g_rng_calls;
static int      g_rng_fail;
static wpa2_t   w;
static wpa_ap_t a;
static uint8_t  out[WPA2_TX_MAX];
static uint32_t out_len;

static uint32_t rnd(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }
static int rng(void *c, uint8_t *o, uint32_t n)
{
    (void)c; g_rng_calls++;
    if (g_rng_fail) return -1;
    while (n--) *o++ = (uint8_t)(rnd() >> 11);
    return 0;
}
static uint32_t raw(const uint8_t *f, uint32_t len)
{
    uint8_t *p = malloc(len ? len : 1), z = 0;
    uint32_t r, i;
    memcpy(p, f, len);
    r = wpa2_rx(&w, p, len, out, &out_len);
    for (i = 0; i < len; i++) z |= p[i];
    CHECK("Rahmen danach geloescht", z == 0);
    CHECK("Laenge und Bit gehoeren zusammen", ((r & WPA2_SEND) != 0) == (out_len != 0) && out_len <= WPA2_TX_MAX && ((r == 0) == (out_len == 0)));
    free(p);
    return r;
}
static uint32_t rx(const ap_frame_t *f) { return raw(f->f, f->len); }
static int back(void) { return ap_rx(&a, out, out_len); }

static void assoc(const char *psk)
{
    static char have[64];
    static uint8_t key[32];
    if (strcmp(have, psk) != 0) {                               /* einmal echt rechnen, danach aus dem Speicher */
        wpa2_pmk_begin(&w, SSID, psk);
        while (!wpa2_pmk_step(&w, 64)) { }
        strcpy(have, psk); memcpy(key, w.kdf.key, 32);
    }
    memset(&w, 0, sizeof w);
    memcpy(w.kdf.key, key, 32); w.rng = rng;
    ap_init(&a, SSID, PSK, AA, SPA);
    wpa2_start(&w, AA, SPA);
}
static int all(void)                                            /* 1 = Anmeldung vollstaendig */
{
    ap_frame_t f;
    ap_m1(&a, &f);
    if (rx(&f) != WPA2_SEND || back() != 2) return 0;
    ap_m3(&a, &f); ap_seal(&a, &f);
    if (rx(&f) != (WPA2_SEND | WPA2_SET_PTK | WPA2_SET_GTK) || back() != 4) return 0;
    return memcmp(w.tk, a.ptk + 32, 16) == 0 && memcmp(w.gtk, a.gtk, 16) == 0 && w.gtk_index == a.gtk_index && memcmp(w.gtk_rsc, a.rsc, 6) == 0;
}

static void t_good(void)
{
    ap_frame_t f;
    int i;
    assoc(PSK);
    CHECK("Anmeldung", all());
    CHECK("Zaehler", w.n1 == 1 && w.n3 == 1 && w.n5 == 0 && w.bad == 0 && w.last == 3 && w.err == 0);
    wpa2_tk_done(&w);
    for (i = 0; i < 16 && w.tk[i] == 0; i++) { }
    CHECK("tk geloescht", i == 16);
    for (i = 0; i < 5; i++) {                                   /* Router erneuert den Gruppenschluessel */
        a.gtk_index = (uint8_t)(3 - a.gtk_index); a.gtk[i]++; a.rsc[0]++;
        ap_g1(&a, &f); ap_seal(&a, &f);
        CHECK("Gruppenschluessel", rx(&f) == (WPA2_SEND | WPA2_SET_GTK) && back() == 5 && memcmp(w.gtk, a.gtk, 16) == 0 &&
              w.gtk_index == a.gtk_index && memcmp(w.gtk_rsc, a.rsc, 6) == 0);
    }
    a.anonce[0]++;                                              /* Router erneuert den Paarschluessel, Gruppenschluessel bleibt */
    ap_m1(&a, &f); CHECK("Neuer Handschlag N1", rx(&f) == WPA2_SEND && back() == 2);
    ap_m3(&a, &f); ap_seal(&a, &f);
    CHECK("Neuer Handschlag N3", rx(&f) == (WPA2_SEND | WPA2_SET_PTK) && back() == 4 && memcmp(w.tk, a.ptk + 32, 16) == 0);
    ap_g1(&a, &f); ap_seal(&a, &f); CHECK("Gruppe mit neuem Schluessel", rx(&f) == WPA2_SEND && back() == 5);
    wpa2_stop(&w);
    { uint8_t z = 0; for (i = 0; i < 16; i++) z |= (uint8_t)(w.tk[i] | w.gtk[i] | w.kck[i] | w.kek[i] | w.snonce[i] | w.snonce[i + 16] | w.tptk[i] | w.tptk[i + 16] | w.tptk[i + 32]);
      CHECK("nach dem Ende keine Schluessel mehr", z == 0 && !w.have_ptk && !w.have_t && !w.have_gtk); }
    ap_g1(&a, &f); ap_seal(&a, &f); CHECK("nach dem Ende keine Antwort", rx(&f) == 0 && w.err == WPA2_E_STATE);
    wpa2_start(&w, AA, SPA); ap_init(&a, SSID, PSK, AA, SPA);
    CHECK("Wiederverbinden mit demselben PMK, Zaehler beginnt neu", all());
}

static void t_order(void)                                       /* Adressen und Zufallszahlen in jeder Reihenfolge */
{
    static const uint8_t hi[6] = { 0xFE, 1, 2, 3, 4, 5 };
    int i;
    for (i = 0; i < 40; i++) {
        assoc(PSK); g_rng += 77u; if (g_rng == 0) g_rng = 1;
        if (i & 1) { memcpy(a.aa, hi, 6); wpa2_start(&w, hi, SPA); }
        memset(a.anonce, (i & 2) ? 0xFF : 0, 1);
        CHECK("Reihenfolge", all());
    }
}

static void t_mic(void)
{
    ap_frame_t f, g;
    uint32_t i;
    assoc("anderes-kennwort");
    ap_m1(&a, &f); CHECK("falsches Kennwort: Router lehnt Nachricht 2 ab", rx(&f) == WPA2_SEND && back() == 0 && a.m2 == 0);
    assoc(PSK); ap_m1(&a, &f); rx(&f); back(); ap_m3(&a, &f); ap_seal(&a, &f);
    for (i = 14; i < f.len; i++) {                              /* jedes Byte ab dem EAPOL-Kopf */
        g = f; g.f[i] ^= 0x10;
        CHECK("veraenderte Nachricht 3", rx(&g) == 0 && !w.have_ptk && !w.have_gtk && !w.have_replay);
    }
    CHECK("... die echte gilt danach noch", rx(&f) == 7u && back() == 4);
    a.gtk[3]++; ap_g1(&a, &f); ap_seal(&a, &f);
    for (i = 14; i < f.len; i++) {
        g = f; g.f[i] ^= 1;
        CHECK("veraenderte Gruppennachricht", rx(&g) == 0 && w.n5 == 0);
    }
    CHECK("... die echte gilt danach noch", rx(&f) == (WPA2_SEND | WPA2_SET_GTK) && back() == 5);
    /* Pruefsumme fehlt ganz: Bit geloescht */
    ap_g1(&a, &f); ap_seal(&a, &f); f.f[19] &= (uint8_t)~1u; CHECK("Gruppennachricht ohne Pruefsumme", rx(&f) == 0 && w.err == WPA2_E_FORM);
    ap_g1(&a, &f); memset(f.f + 95, 0, 16); CHECK("Gruppennachricht offen", rx(&f) == 0);
}

static void t_replay(void)
{
    ap_frame_t f3, g, old;
    uint8_t gtk[16];
    assoc(PSK);
    ap_m1(&a, &g); rx(&g); back(); ap_m3(&a, &f3); ap_seal(&a, &f3); rx(&f3); back();
    CHECK("dieselbe Nachricht 3 noch einmal", rx(&f3) == 0 && w.err == WPA2_E_REPLAY);
    a.gtk[0]++; ap_g1(&a, &old); ap_seal(&a, &old); CHECK("Gruppe 1", rx(&old) == 5u && back() == 5);
    a.gtk[0]++; a.gtk_index = 2; ap_g1(&a, &g); ap_seal(&a, &g); CHECK("Gruppe 2", rx(&g) == 5u && back() == 5);
    memcpy(gtk, w.gtk, 16);
    CHECK("alte Gruppennachricht", rx(&old) == 0 && w.err == WPA2_E_REPLAY && memcmp(gtk, w.gtk, 16) == 0 && w.gtk_index == 2);
    a.replay = 1; ap_m1(&a, &g); CHECK("Nachricht 1 mit altem Zaehler", rx(&g) == 0 && w.err == WPA2_E_REPLAY);
    a.replay = 0x100000000ull; ap_g1(&a, &g); ap_seal(&a, &g); CHECK("Zaehler ueber 32 Bit", rx(&g) == WPA2_SEND && back() == 5);
    a.replay = 0xFFFFFFFFull; ap_g1(&a, &g); ap_seal(&a, &g); CHECK("... und wieder kleiner", rx(&g) == 0 && w.err == WPA2_E_REPLAY);
}

static void t_krack(void)
{
    ap_frame_t f;
    int i;
    assoc(PSK); CHECK("Anmeldung", all());
    wpa2_tk_done(&w);
    for (i = 0; i < 3; i++) {                                   /* Nachricht 4 ging verloren: der Router wiederholt mit neuem Zaehler */
        a.done = 0; a.rsc[0]++; ap_m3(&a, &f); ap_seal(&a, &f);
        CHECK("wiederholte Nachricht 3: antworten, nichts setzen", rx(&f) == WPA2_SEND && back() == 4 && w.gtk_rsc[0] == 1);
    }
    { uint8_t z = 0; for (i = 0; i < 16; i++) { z |= w.tk[i]; } CHECK("kein Schluessel aus Nullen (CVE-2017-13077)", z == 0 && w.have_ptk); }
    a.gtk[1]++; ap_g1(&a, &f); ap_seal(&a, &f); CHECK("Gruppe neu", rx(&f) == 5u && back() == 5);
    a.rsc[0] = 0; ap_g1(&a, &f); ap_seal(&a, &f);
    CHECK("wiederholte Gruppennachricht: antworten, nichts setzen", rx(&f) == WPA2_SEND && back() == 5 && w.gtk_rsc[0] != 0);
    /* Nachricht 1 wiederholt, bevor Nachricht 3 kam: gleiche Zufallszahl, damit beide Antworten passen */
    assoc(PSK); g_rng_calls = 0;
    ap_m1(&a, &f); rx(&f); back(); ap_m1(&a, &f); rx(&f);
    CHECK("Nachricht 1 zweimal", back() == 2 && g_rng_calls == 1);
    ap_m3(&a, &f); ap_seal(&a, &f); CHECK("... danach Nachricht 3", rx(&f) == 7u && back() == 4);
    ap_m1(&a, &f); rx(&f); CHECK("neuer Handschlag nimmt eine neue Zufallszahl", back() == 2 && g_rng_calls == 2);
}

static void t_forged_m1(void)                                   /* Nachricht 1 ist ungeschuetzt: jeder kann sie senden */
{
    ap_frame_t f, m1;
    wpa_ap_t   evil;
    assoc(PSK); CHECK("Anmeldung", all());
    evil = a; memset(evil.anonce, 0xEE, 32); evil.replay = 0xFFFFFFFFFFFFull;
    ap_m1(&evil, &m1); CHECK("falsche Nachricht 1 bekommt eine Antwort", rx(&m1) == WPA2_SEND);
    a.gtk[2]++; ap_g1(&a, &f); ap_seal(&a, &f); CHECK("... Gruppenschluessel geht weiter", rx(&f) == 5u && back() == 5);
    ap_m3(&a, &f); ap_seal(&a, &f); CHECK("... wiederholte Nachricht 3 auch, ohne neu zu setzen", rx(&f) == WPA2_SEND && back() == 4);
}

static void t_rng(void)
{
    ap_frame_t f;
    assoc(PSK); g_rng_fail = 1;
    ap_m1(&a, &f); CHECK("ohne Zufall keine Antwort", rx(&f) == 0 && w.err == WPA2_E_RNG && !w.have_t);
    w.rng = NULL; ap_m1(&a, &f); CHECK("ohne Quelle keine Antwort", rx(&f) == 0 && w.err == WPA2_E_RNG);
    w.rng = rng; g_rng_fail = 0; CHECK("mit Zufall geht es wieder", all());
    g_rng_fail = 1; a.anonce[5]++; ap_m1(&a, &f); CHECK("im Betrieb ausgefallen", rx(&f) == 0 && w.err == WPA2_E_RNG);
    ap_g1(&a, &f); ap_seal(&a, &f); CHECK("... der geltende Schluessel bleibt", rx(&f) == WPA2_SEND && back() == 5);
    g_rng_fail = 0;
}

static void m3_with(const uint8_t *d, uint32_t n, uint32_t want, const char *what)
{
    ap_frame_t f;
    uint8_t    b[128];
    assoc(PSK); ap_m1(&a, &f); rx(&f); back();
    ap_m3(&a, &f); memcpy(b, d, n); ap_data(&f, b, n); ap_seal(&a, &f);
    { uint32_t r = rx(&f); CHECK(what, want == WPA2_OK ? r == 7u && back() == 4 : r == 0 && w.err == want && !w.have_ptk && !w.have_gtk); }
}
static void t_keydata(void)
{
    uint8_t d[128], g[24] = { 0xDD, 22, 0, 0x0F, 0xAC, 1, 1, 0 };
    static const uint8_t rsn[22] = { 0x30,0x14, 1,0, 0,0x0F,0xAC,4, 1,0, 0,0x0F,0xAC,4, 1,0, 0,0x0F,0xAC,2, 0,0 };
    uint32_t i;
    for (i = 0; i < 16; i++) g[8 + i] = (uint8_t)(0x31u + i * 5u);
#define BASE() (memcpy(d, rsn, 22), memcpy(d + 22, g, 24))
    BASE(); m3_with(d, 46, WPA2_OK, "Vorlage");
    BASE(); d[7] = 2;  m3_with(d, 46, WPA2_E_CIPHER, "Gruppe TKIP");
    BASE(); d[13] = 2; m3_with(d, 46, WPA2_E_CIPHER, "Paar TKIP");
    BASE(); d[19] = 8; m3_with(d, 46, WPA2_E_CIPHER, "nur WPA3");
    BASE(); d[2] = 2;  m3_with(d, 46, WPA2_E_CIPHER, "andere Fassung");
    BASE(); d[8] = 0;  m3_with(d, 46, WPA2_E_CIPHER, "Paarliste leer");
    BASE(); d[8] = 200; m3_with(d, 46, WPA2_E_CIPHER, "Paarliste laenger als das Feld");
    m3_with(g, 24, WPA2_E_KEYDATA, "ohne Netzbeschreibung");
    memcpy(d, rsn, 22); m3_with(d, 22, WPA2_E_KEYDATA, "ohne Gruppenschluessel");
    BASE(); d[28] = 0; m3_with(d, 46, WPA2_E_KEYDATA, "Schluesselnummer 0");
    BASE(); d[23] = 21; m3_with(d, 45, WPA2_E_CIPHER, "Gruppenschluessel zu kurz");
    BASE(); memset(d + 46, 7, 16); d[23] = 38; m3_with(d, 62, WPA2_E_CIPHER, "Gruppenschluessel mit 32 Byte (TKIP)");
    BASE(); d[23] = 90; m3_with(d, 46, WPA2_E_KEYDATA, "Element laenger als die Daten");
    /* gemischtes Netz WPA2/WPA3: PSK steht an zweiter Stelle, dazu unbekannte Elemente */
    { static const uint8_t mix[28] = { 0x30,0x18, 1,0, 0,0x0F,0xAC,4, 1,0, 0,0x0F,0xAC,4, 2,0, 0,0x0F,0xAC,8, 0,0x0F,0xAC,2, 0x80,0, 0,0 };
      memcpy(d, mix, 26); d[26] = 0xDD; d[27] = 4; memset(d + 28, 9, 4); d[32] = 0x36; d[33] = 1; d[34] = 5; memcpy(d + 35, g, 24);
      m3_with(d, 59, WPA2_OK, "WPA2/WPA3 gemischt, fremde Elemente"); }
}

static void t_form(void)
{
    ap_frame_t f, m1, m3, g;
    uint32_t i;
    static const uint8_t other[6] = { 0x02, 9, 9, 9, 9, 9 };
    assoc(PSK); ap_m1(&a, &m1);
    g = m1; memcpy(g.f + 6, other, 6); CHECK("fremder Absender", rx(&g) == 0 && w.err == WPA2_E_FORM);
    g = m1; memcpy(g.f, other, 6); CHECK("fremdes Ziel", rx(&g) == 0 && w.err == WPA2_E_FORM);
    g = m1; memset(g.f, 0xFF, 6); CHECK("Rundruf", rx(&g) == 0);
    g = m1; g.f[18] = 254; CHECK("WPA statt WPA2", rx(&g) == 0);
    g = m1; g.f[20] = 0x89; CHECK("Fassung 1 (RC4, MD5)", rx(&g) == 0);
    g = m1; g.f[20] = 0x8B; CHECK("Fassung 3 (CMAC)", rx(&g) == 0);
    g = m1; g.f[22] = 32; CHECK("Schluessellaenge TKIP", rx(&g) == 0);
    g = m1; g.f[20] = 0x0A; CHECK("ohne ACK", rx(&g) == 0);
    g = m1; g.f[15] = 0; CHECK("anderes EAPOL", rx(&g) == 0);
    for (i = 0; i < 113; i++) CHECK("Nachricht 1 zu kurz", raw(m1.f, i) == 0);
    g = m1; g.f[16] = 1; CHECK("Laenge groesser als der Rahmen", rx(&g) == 0);
    g = m1; g.f[17] = 94; CHECK("Laenge zu klein", rx(&g) == 0);
    g = m1; g.f[112] = 1; CHECK("Schluesseldaten groesser als der Rahmen", rx(&g) == 0);
    CHECK("nichts davon hat etwas veraendert", !w.have_t && !w.have_ptk && !w.have_replay && w.n1 == 0);
    g = m1; g.len = 160; CHECK("Fuellung am Ende stoert nicht", rx(&g) == WPA2_SEND && back() == 2);
    { static const uint8_t pmkid[22] = { 0xDD, 20, 0, 0x0F, 0xAC, 4 }; g = m1; ap_data(&g, pmkid, 22); CHECK("mit PMKID", rx(&g) == WPA2_SEND && back() == 2); }
    ap_m3(&a, &m3); g = m3; ap_seal(&a, &m3);
    for (i = 0; i < m3.len; i++) CHECK("Nachricht 3 zu kurz", raw(m3.f, i) == 0);
    memcpy(a.anonce, other, 6); f = m3; memcpy(f.f + 31, other, 6); ap_mic(a.ptk, &f); CHECK("andere Zufallszahl in Nachricht 3", rx(&f) == 0 && w.err == WPA2_E_STATE);
    f = m3; f.f[19] &= (uint8_t)~0x10u; ap_mic(a.ptk, &f); CHECK("Schluesseldaten nicht als verschluesselt gemeldet", rx(&f) == 0 && w.err == WPA2_E_FORM);
    f = m3; f.f[19] |= 4; ap_mic(a.ptk, &f); CHECK("Fehlermeldung", rx(&f) == 0 && w.err == WPA2_E_FORM);
    f = m3; f.f[130] ^= 1; ap_mic(a.ptk, &f); CHECK("Pruefwert der Schluesseldaten", rx(&f) == 0 && w.err == WPA2_E_KEYDATA);
    CHECK("nichts gesetzt", !w.have_ptk && !w.have_gtk);
    assoc(PSK); ap_m1(&a, &f); rx(&f); back(); ap_g1(&a, &f); ap_seal(&a, &f);
    CHECK("Gruppennachricht vor Nachricht 3", rx(&f) == 0 && !w.have_gtk);
    assoc(PSK); ap_m3(&a, &f); ap_seal(&a, &f); CHECK("Nachricht 3 ohne Nachricht 1", rx(&f) == 0 && w.err == WPA2_E_STATE);
}

static void t_fuzz(uint32_t rounds)
{
    ap_frame_t f, tpl[4];
    uint32_t i, k, n, set = 0;
    assoc(PSK); ap_m1(&a, &tpl[0]); rx(&tpl[0]); back(); ap_m3(&a, &tpl[1]); ap_seal(&a, &tpl[1]); rx(&tpl[1]); back();
    for (i = 0; i < rounds; i++) {
        switch (rnd() % 4u) {
        case 0: ap_m1(&a, &f); break;
        case 1: ap_m3(&a, &f); if (rnd() % 2u) ap_seal(&a, &f); break;
        case 2: ap_g1(&a, &f); if (rnd() % 2u) ap_seal(&a, &f); break;
        default: for (k = 0; k < AP_FRAME; k++) { f.f[k] = (uint8_t)rnd(); } f.len = rnd() % (AP_FRAME + 1u); memcpy(f.f, SPA, 6); memcpy(f.f + 6, AA, 6); f.f[12] = 0x88; f.f[13] = 0x8E; f.f[15] = 3; f.f[18] = 2; break;
        }
        n = rnd() % 5u;
        for (k = 0; k < n; k++) f.f[rnd() % (f.len ? f.len : 1u)] = (uint8_t)rnd();
        if (rnd() % 4u == 0) f.len = rnd() % (f.len + 1u);
        /* richtige Pruefsumme ueber Unsinn: trifft den Teil hinter der Pruefung */
        if (n && f.len >= 113 && rnd() % 2u && ((uint32_t)f.f[16] << 8 | f.f[17]) + 18u <= f.len) ap_mic(a.ptk, &f);
        k = rx(&f);
        set += (k & WPA2_SET_GTK) != 0;
        if (rnd() % 500u == 0) { assoc(PSK); ap_m1(&a, &f); rx(&f); back(); }
    }
    assoc(PSK); CHECK("nach den Zufallsrahmen meldet sich der Automat normal an", all());
    printf("Zufallsrahmen: %u, davon mit neuem Gruppenschluessel %u\n", rounds, set);
}

int main(void)
{
    t_good(); t_order(); t_mic(); t_replay(); t_krack(); t_forged_m1(); t_rng(); t_keydata(); t_form(); t_fuzz(FUZZ);
    printf("test_wpa2: %u Pruefungen, %u Fehler\n", g_n, g_bad);
    return g_bad != 0;
}
