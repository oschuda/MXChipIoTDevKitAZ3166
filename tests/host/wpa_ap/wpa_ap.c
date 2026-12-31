#include "wpa_ap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>

static const uint8_t k_rsn[22] = { 0x30,0x14, 1,0, 0,0x0F,0xAC,4, 1,0, 0,0x0F,0xAC,4, 1,0, 0,0x0F,0xAC,2, 0x0C,0 };    /* wie UniFi/hostapd: andere Faehigkeiten als der Teilnehmer */

static void need(int ok) { if (!ok) { puts("wpa_ap: OpenSSL"); exit(2); } }

void ap_init(wpa_ap_t *a, const char *ssid, const char *psk, const uint8_t aa[6], const uint8_t spa[6])
{
    uint32_t i;
    memset(a, 0, sizeof *a);
    need(PKCS5_PBKDF2_HMAC_SHA1(psk, (int)strlen(psk), (const uint8_t *)ssid, (int)strlen(ssid), 4096, 32, a->pmk) == 1);
    memcpy(a->aa, aa, 6); memcpy(a->spa, spa, 6);
    for (i = 0; i < 32; i++) a->anonce[i] = (uint8_t)(0xA0u + i * 7u);
    for (i = 0; i < 16; i++) a->gtk[i] = (uint8_t)(0x31u + i * 5u);
    for (i = 0; i < 6; i++) a->rsc[i] = (uint8_t)(i + 1u);
    a->gtk_index = 1; a->replay = 1;
}

static void head(wpa_ap_t *a, ap_frame_t *o, uint32_t info)
{
    uint32_t i;
    memset(o, 0, sizeof *o);
    memcpy(o->f, a->spa, 6); memcpy(o->f + 6, a->aa, 6); o->f[12] = 0x88; o->f[13] = 0x8E;
    o->f[14] = 2; o->f[15] = 3; o->f[17] = 95; o->f[18] = 2;
    o->f[19] = (uint8_t)(info >> 8); o->f[20] = (uint8_t)info;
    o->f[22] = (info & 8u) ? 16 : 0;
    a->sent = a->replay++;
    for (i = 0; i < 8; i++) o->f[23 + i] = (uint8_t)(a->sent >> (56 - 8 * i));
    o->len = 113;
}
void ap_data(ap_frame_t *o, const uint8_t *d, uint32_t n)
{
    memcpy(o->f + 113, d, n);
    o->f[111] = (uint8_t)(n >> 8); o->f[112] = (uint8_t)n;
    o->f[16] = (uint8_t)((95 + n) >> 8); o->f[17] = (uint8_t)(95 + n);
    o->len = 113 + n;
}
static uint32_t kde(const wpa_ap_t *a, uint8_t *d)
{
    static const uint8_t h[6] = { 0xDD, 22, 0, 0x0F, 0xAC, 1 };
    memcpy(d, h, 6); d[6] = a->gtk_index; d[7] = 0; memcpy(d + 8, a->gtk, 16);
    return 24;
}
void ap_m1(wpa_ap_t *a, ap_frame_t *o) { head(a, o, 0x008A); memcpy(o->f + 31, a->anonce, 32); a->done = 0; }
void ap_m3(wpa_ap_t *a, ap_frame_t *o)
{
    uint8_t d[64];
    head(a, o, 0x13CA); memcpy(o->f + 31, a->anonce, 32); memcpy(o->f + 79, a->rsc, 6);
    memcpy(d, k_rsn, 22);
    ap_data(o, d, 22 + kde(a, d + 22));
}
void ap_g1(wpa_ap_t *a, ap_frame_t *o)
{
    uint8_t d[32];
    head(a, o, 0x1382); memcpy(o->f + 79, a->rsc, 6);
    ap_data(o, d, kde(a, d));
}

static void hm(const uint8_t *k, int kn, const uint8_t *d, uint32_t n, uint8_t *o)
{
    unsigned l = 20;
    need(HMAC(EVP_sha1(), k, kn, d, n, o, &l) != NULL && l == 20);
}
void ap_mic(const uint8_t kck[16], ap_frame_t *o)
{
    uint8_t h[20];
    memset(o->f + 95, 0, 16);
    hm(kck, 16, o->f + 14, 4u + ((uint32_t)o->f[16] << 8 | o->f[17]), h);
    memcpy(o->f + 95, h, 16);
}
void ap_seal(const wpa_ap_t *a, ap_frame_t *o)
{
    uint8_t p[AP_FRAME], c[AP_FRAME];
    uint32_t n = o->len - 113;
    int l = 0, m = 0;
    EVP_CIPHER_CTX *x = EVP_CIPHER_CTX_new();
    memcpy(p, o->f + 113, n);
    if (n % 8 != 0 || n < 16) { p[n++] = 0xDD; while (n % 8 != 0 || n < 16) p[n++] = 0; }
    need(x != NULL);
    EVP_CIPHER_CTX_set_flags(x, EVP_CIPHER_CTX_FLAG_WRAP_ALLOW);
    need(EVP_EncryptInit_ex(x, EVP_aes_128_wrap(), NULL, a->ptk + 16, NULL) == 1);
    need(EVP_EncryptUpdate(x, c, &l, p, (int)n) == 1 && EVP_EncryptFinal_ex(x, c + l, &m) == 1);
    EVP_CIPHER_CTX_free(x);
    ap_data(o, c, (uint32_t)(l + m));
    ap_mic(a->ptk, o);
}

static void ptk(wpa_ap_t *a)
{
    uint8_t d[100] = "Pairwise key expansion", o[60];
    int x = memcmp(a->aa, a->spa, 6) < 0, y = memcmp(a->anonce, a->snonce, 32) < 0, i;
    memcpy(d + 23, x ? a->aa : a->spa, 6); memcpy(d + 29, x ? a->spa : a->aa, 6);
    memcpy(d + 35, y ? a->anonce : a->snonce, 32); memcpy(d + 67, y ? a->snonce : a->anonce, 32);
    for (i = 0; i < 3; i++) { d[99] = (uint8_t)i; hm(a->pmk, 32, d, 100, o + 20 * i); }
    memcpy(a->ptk, o, 48);
}

int ap_rx(wpa_ap_t *a, const uint8_t *f, uint32_t len)
{
    ap_frame_t t;
    uint8_t    old[48], z[17] = { 0 };
    uint32_t   info, dl, i;
    uint64_t   r = 0;

    a->bad++;                                                   /* bis alles stimmt */
    if (len < 113 || len > AP_FRAME || memcmp(f, a->aa, 6) != 0 || memcmp(f + 6, a->spa, 6) != 0 || f[12] != 0x88 || f[13] != 0x8E ||
        f[15] != 3 || f[18] != 2 || ((uint32_t)f[16] << 8 | f[17]) + 18u != len) return 0;
    info = (uint32_t)f[19] << 8 | f[20]; dl = (uint32_t)f[111] << 8 | f[112];
    for (i = 0; i < 8; i++) r = r << 8 | f[23 + i];
    if (dl + 113u != len || r != a->sent || memcmp(f + 63, z, 16) != 0 || memcmp(f + 79, z, 16) != 0) return 0;
    memcpy(t.f, f, len); t.len = len;
    if (info == 0x010A) {
        memcpy(old, a->ptk, 48);
        memcpy(a->snonce, f + 31, 32); ptk(a); ap_mic(a->ptk, &t);
        if (memcmp(t.f, f, len) != 0) { memcpy(a->ptk, old, 48); return 0; }
        if (dl != 22 || memcmp(f + 113, k_rsn, 20) != 0 || f[133] != 0 || f[134] != 0) return 0;
        a->ptk_ok = 1; a->m2++; a->bad--;
        return 2;
    }
    ap_mic(a->ptk, &t);
    if (!a->ptk_ok || memcmp(t.f, f, len) != 0 || dl != 0 || memcmp(f + 31, z, 16) != 0 || memcmp(f + 47, z, 16) != 0) return 0;
    if (info == 0x030A) { a->m4++; a->done = 1; a->bad--; return 4; }
    if (info == 0x0302) { a->g2++; a->bad--; return 5; }
    return 0;
}
