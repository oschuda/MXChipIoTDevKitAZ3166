/* wpa2.c - siehe wpa2.h. Feldnamen und Aufbau nach IEEE 802.11-2016, Abschnitt 12.7 */
#include "wpa2.h"
#include "sys_aes.h"
#include <string.h>

/* Stellen im Ethernet-Rahmen */
#define O_EAPOL    14u                        /* Fassung, Art, Laenge: hier beginnt die Pruefsumme */
#define O_LEN      16u
#define O_DESC     18u
#define O_INFO     19u
#define O_KEYLEN   21u
#define O_REPLAY   23u
#define O_NONCE    31u
#define O_RSC      79u
#define O_MIC      95u
#define O_DLEN     111u
#define O_DATA     113u

#define I_VERSION  0x0007u                    /* 2 = HMAC-SHA1 und AES Key Wrap */
#define I_PAIR     0x0008u
#define I_INSTALL  0x0040u
#define I_ACK      0x0080u
#define I_MIC      0x0100u
#define I_SECURE   0x0200u
#define I_ERROR    0x0400u
#define I_REQUEST  0x0800u
#define I_ENC      0x1000u
#define I_ALL      0x1FCFu

const uint8_t wpa2_rsn[WPA2_RSN_LEN] = {
    0x30, 20, 1, 0,
    0x00, 0x0F, 0xAC, 4,                      /* Gruppe: CCMP */
    1, 0, 0x00, 0x0F, 0xAC, 4,                /* Paar: CCMP */
    1, 0, 0x00, 0x0F, 0xAC, 2,                /* Anmeldung: PSK */
    0, 0
};

static uint32_t g16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t l16(const uint8_t *p) { return (uint32_t)p[1] << 8 | p[0]; }

void wpa2_pmk_begin(wpa2_t *w, const char *ssid, const char *psk)
{
    sys_pbkdf2_begin(&w->kdf, psk, (uint32_t)strlen(psk), (const uint8_t *)ssid, (uint32_t)strlen(ssid));
}

int wpa2_pmk_step(wpa2_t *w, uint32_t rounds) { return sys_pbkdf2_step(&w->kdf, rounds); }

void wpa2_stop(wpa2_t *w)
{
    sys_wipe(w->snonce, sizeof w->snonce);
    sys_wipe(w->tptk, sizeof w->tptk);
    sys_wipe(w->kck, sizeof w->kck);
    sys_wipe(w->kek, sizeof w->kek);
    sys_wipe(w->tk, sizeof w->tk);
    sys_wipe(w->gtk, sizeof w->gtk);
    w->have_t = w->have_ptk = w->have_gtk = w->have_replay = 0u;
}

void wpa2_start(wpa2_t *w, const uint8_t aa[6], const uint8_t spa[6])
{
    wpa2_stop(w);
    memcpy(w->aa, aa, 6u);
    memcpy(w->spa, spa, 6u);
    w->err = w->last = 0u;
    w->n1 = w->n3 = w->n5 = w->bad = 0u;
}

void wpa2_tk_done(wpa2_t *w) { sys_wipe(w->tk, sizeof w->tk); }

/* PTK = PRF-384(PMK, "Pairwise key expansion", Adressen und Zufallszahlen, je die kleinere zuerst) */
static void derive(wpa2_t *w)
{
    static const char label[] = "Pairwise key expansion";
    uint8_t d[76];
    int     a = memcmp(w->aa, w->spa, 6u) < 0;
    int     n = memcmp(w->anonce, w->snonce, 32u) < 0;

    memcpy(d,      a ? w->aa : w->spa, 6u);
    memcpy(d + 6,  a ? w->spa : w->aa, 6u);
    memcpy(d + 12, n ? w->anonce : w->snonce, 32u);
    memcpy(d + 44, n ? w->snonce : w->anonce, 32u);
    sys_prf(w->kdf.key, 32u, label, d, sizeof d, w->tptk, sizeof w->tptk);
}

static void mic(const uint8_t kck[16], const uint8_t *eapol, uint32_t len, uint8_t out[20])
{
    sys_hmac_t m;

    sys_hmac_begin(&m, kck, 16u);
    sys_sha1_add(&m.in, eapol, len);
    sys_hmac_end(&m, out);
}

/* Antwort bauen: Zaehler aus der Anfrage, Zufallszahl und Netzbeschreibung nur in Nachricht 2 */
static uint32_t answer(const wpa2_t *w, const uint8_t kck[16], uint32_t info, const uint8_t *req, uint8_t *o)
{
    uint32_t extra = info == (2u | I_PAIR | I_MIC) ? WPA2_RSN_LEN : 0u;
    uint8_t  h[20];

    memset(o, 0, WPA2_TX_MAX);
    memcpy(o, w->aa, 6u);
    memcpy(o + 6, w->spa, 6u);
    o[12] = (uint8_t)(WPA2_ETHERTYPE >> 8);
    o[13] = (uint8_t)WPA2_ETHERTYPE;
    o[O_EAPOL] = 1u;
    o[O_EAPOL + 1u] = 3u;
    o[O_LEN + 1u] = (uint8_t)(O_DATA - O_DESC + extra);
    o[O_DESC] = 2u;
    o[O_INFO] = (uint8_t)(info >> 8);
    o[O_INFO + 1u] = (uint8_t)info;
    memcpy(o + O_REPLAY, req + O_REPLAY, 8u);
    if (extra != 0u) {
        memcpy(o + O_NONCE, w->snonce, 32u);
        o[O_DLEN + 1u] = (uint8_t)extra;
        memcpy(o + O_DATA, wpa2_rsn, extra);
    }
    mic(kck, o + O_EAPOL, O_DATA - O_EAPOL + extra, h);
    memcpy(o + O_MIC, h, 16u);
    return O_DATA + extra;
}

/* 1 = die Liste (Anzahl, dann je 4 Byte) an *p enthaelt 00-0F-AC-want. Rueckt *p und *n weiter; -1 = Laenge passt nicht */
static int suite(const uint8_t **p, uint32_t *n, uint32_t count, uint8_t want)
{
    int hit = 0;

    if (count > *n / 4u) return -1;
    for (; count != 0u; count--, *p += 4, *n -= 4u) {
        if ((*p)[0] == 0u && (*p)[1] == 0x0Fu && (*p)[2] == 0xACu && (*p)[3] == want) hit = 1;
    }
    return hit;
}

/* Netzbeschreibung des Routers: CCMP als Gruppen- und Paarverfahren, Anmeldung mit PSK */
static int rsn_ok(const uint8_t *p, uint32_t n)
{
    uint32_t c, i;

    if (n < 6u || l16(p) != 1u) return 0;
    p += 2; n -= 2u;
    if (suite(&p, &n, 1u, 4u) != 1) return 0;
    for (i = 0u; i < 2u; i++) {
        if (n < 2u) return 0;
        c = l16(p);
        p += 2; n -= 2u;
        if (suite(&p, &n, c, i == 0u ? 4u : 2u) != 1) return 0;
    }
    return 1;
}

/* Schluesseldaten auspacken und lesen. Nachricht 3 muss die Netzbeschreibung enthalten. Rueckgabe: wpa2_err_t;
 * *k zeigt auf 1 Byte Nummer, 1 Byte frei, 16 Byte Gruppenschluessel */
static wpa2_err_t key_data(const uint8_t kek[16], uint8_t *d, uint32_t n, int need_rsn, const uint8_t **k)
{
    int rsn = 0;

    *k = NULL;
    if (sys_key_unwrap(kek, d, n) != 0) return WPA2_E_KEYDATA;
    d += 8; n -= 8u;
    while (n >= 2u && !(d[0] == 0xDDu && d[1] == 0u)) {         /* DD 00 ... ist Fuellung */
        uint32_t l = d[1];

        if (l > n - 2u) return WPA2_E_KEYDATA;
        if (d[0] == 0x30u) {
            if (!rsn_ok(d + 2, l)) return WPA2_E_CIPHER;
            rsn = 1;
        } else if (d[0] == 0xDDu && l >= 6u && d[2] == 0u && d[3] == 0x0Fu && d[4] == 0xACu && d[5] == 1u) {
            if (l != 22u) return WPA2_E_CIPHER;                 /* 16 Byte = CCMP; TKIP haette 32 */
            *k = d + 6;
        }
        d += 2u + l; n -= 2u + l;
    }
    return *k == NULL || ((*k)[0] & 3u) == 0u || (need_rsn && !rsn) ? WPA2_E_KEYDATA : WPA2_OK;
}

static uint32_t drop(wpa2_t *w, wpa2_err_t e)
{
    w->err = (uint8_t)e;
    w->bad++;
    return 0u;
}

static uint32_t on_m1(wpa2_t *w, const uint8_t *f, uint8_t *out, uint32_t *out_len)
{
    /* Wiederholt der Router Nachricht 1, bleibt die eigene Zufallszahl, sonst passte seine Antwort auf die erste nicht mehr */
    if (!w->have_t || memcmp(w->anonce, f + O_NONCE, 32u) != 0) {
        w->have_t = 0u;
        if (w->rng == NULL || w->rng(w->rng_ctx, w->snonce, 32u) != 0) {
            return drop(w, WPA2_E_RNG);
        }
        memcpy(w->anonce, f + O_NONCE, 32u);
        derive(w);
        w->have_t = 1u;
    }
    *out_len = answer(w, w->tptk, 2u | I_PAIR | I_MIC, f, out);
    w->last = 1u;
    w->n1++;
    return WPA2_SEND;
}

static uint32_t handle(wpa2_t *w, uint8_t *f, uint32_t len, uint8_t *out, uint32_t *out_len)
{
    uint32_t       body, info, dlen, bits = WPA2_SEND;
    uint8_t        got[16], want[20];
    const uint8_t *kck, *kek, *k;
    wpa2_err_t     e;
    int            pair, fresh = 0;

    if (len < O_DATA || memcmp(f, w->spa, 6u) != 0 || memcmp(f + 6, w->aa, 6u) != 0 || g16(f + 12) != WPA2_ETHERTYPE ||
        f[O_EAPOL + 1u] != 3u || f[O_DESC] != 2u) {
        return drop(w, WPA2_E_FORM);
    }
    body = g16(f + O_LEN);
    dlen = g16(f + O_DLEN);
    info = g16(f + O_INFO) & I_ALL;
    pair = (info & I_PAIR) != 0u;
    if (body > len - O_DESC || body < O_DATA - O_DESC || dlen > body - (O_DATA - O_DESC) || (info & I_VERSION) != 2u ||
        (info & (I_ACK | I_ERROR | I_REQUEST)) != I_ACK || (pair && g16(f + O_KEYLEN) != 16u)) {
        return drop(w, WPA2_E_FORM);
    }
    if (w->have_replay && memcmp(f + O_REPLAY, w->replay, 8u) <= 0) {
        return drop(w, WPA2_E_REPLAY);
    }
    if ((info & ~I_SECURE) == (2u | I_PAIR | I_ACK)) {
        return on_m1(w, f, out, out_len);
    }
    if (info != (2u | I_ACK | I_MIC | I_SECURE | I_ENC | (pair ? I_PAIR | I_INSTALL : 0u))) {
        return drop(w, WPA2_E_FORM);
    }

    memcpy(got, f + O_MIC, 16u);
    memset(f + O_MIC, 0, 16u);
    kck = w->kck;
    kek = w->kek;
    if (pair && w->have_t) {
        mic(w->tptk, f + O_EAPOL, body + 4u, want);
        fresh = !sys_differ(got, want, 16u);
    }
    if (fresh) {
        kck = w->tptk;
        kek = w->tptk + 16;
        if (memcmp(f + O_NONCE, w->anonce, 32u) != 0) {
            return drop(w, WPA2_E_STATE);
        }
    } else {
        if (!w->have_ptk) {
            return drop(w, w->have_t ? WPA2_E_MIC : WPA2_E_STATE);
        }
        mic(kck, f + O_EAPOL, body + 4u, want);
        if (sys_differ(got, want, 16u)) {
            return drop(w, WPA2_E_MIC);
        }
    }
    memcpy(w->replay, f + O_REPLAY, 8u);
    w->have_replay = 1u;

    e = key_data(kek, f + O_DATA, dlen, pair, &k);
    if (e != WPA2_OK) {
        return drop(w, e);
    }
    *out_len = answer(w, kck, pair ? 2u | I_PAIR | I_MIC | I_SECURE : 2u | I_MIC | I_SECURE, f, out);
    if (fresh) {                                /* sonst eine Wiederholung: Der Schluessel ist schon gesetzt und bleibt es */
        memcpy(w->kck, w->tptk, 16u);
        memcpy(w->kek, w->tptk + 16, 16u);
        memcpy(w->tk, w->tptk + 32, 16u);
        sys_wipe(w->tptk, sizeof w->tptk);
        w->have_t = 0u;
        w->have_ptk = 1u;
        bits |= WPA2_SET_PTK;
    }
    if (!w->have_gtk || w->gtk_index != (k[0] & 3u) || sys_differ(w->gtk, k + 2, 16u)) {
        w->gtk_index = k[0] & 3u;
        memcpy(w->gtk, k + 2, 16u);
        memcpy(w->gtk_rsc, f + O_RSC, 6u);
        w->have_gtk = 1u;
        bits |= WPA2_SET_GTK;
    }
    w->last = pair ? 3u : 5u;
    if (pair) w->n3++; else w->n5++;
    return bits;
}

uint32_t wpa2_rx(wpa2_t *w, uint8_t *eth, uint32_t len, uint8_t out[WPA2_TX_MAX], uint32_t *out_len)
{
    uint32_t r;

    *out_len = 0u;
    r = handle(w, eth, len, out, out_len);
    sys_wipe(eth, len);
    return r;
}
