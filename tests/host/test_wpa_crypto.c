/*
 * test_wpa_crypto.c - SHA-1, HMAC, PBKDF2, PRF, AES und Key Unwrap gegen veroeffentlichte Beispiele. Mit "-z" als Argument
 * nimmt das Programm Aufgaben von der Standardeingabe an; test_wpa_crypto.py vergleicht so mit Python (OpenSSL).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sys_sha1.h"
#include "sys_aes.h"

static unsigned g_n, g_bad;
#define CHECK(what, c) do { g_n++; if (!(c)) { g_bad++; printf("FEHLER %s (Zeile %d)\n", what, __LINE__); } } while (0)

static uint32_t hex(const char *s, uint8_t *o)
{
    uint32_t n = 0;
    unsigned v;
    if (*s == '-') return 0;
    for (; s[0] && s[1] && sscanf(s, "%2x", &v) == 1; s += 2) o[n++] = (uint8_t)v;
    return n;
}
static int is(const uint8_t *b, const char *h)
{
    static uint8_t t[4096];
    uint32_t n = hex(h, t);
    return memcmp(b, t, n) == 0;
}
static void sha1(const uint8_t *p, uint32_t n, uint8_t *o) { sys_sha1_t s; sys_sha1_begin(&s); sys_sha1_add(&s, p, n); sys_sha1_end(&s, o); }
static void hmac(const uint8_t *k, uint32_t kn, const uint8_t *p, uint32_t n, uint8_t *o)
{
    sys_hmac_t m; sys_hmac_begin(&m, k, kn); sys_sha1_add(&m.in, p, n); sys_hmac_end(&m, o);
}
static void pmk(const char *pw, const uint8_t *salt, uint32_t sn, uint32_t step, uint8_t *o)
{
    sys_pbkdf2_t p;
    uint32_t calls = 1;
    sys_pbkdf2_begin(&p, pw, (uint32_t)strlen(pw), salt, sn);
    while (!sys_pbkdf2_step(&p, step)) calls++;
    CHECK("Zahl der Teilschritte", calls == (SYS_PBKDF2_ROUNDS + step - 1u) / step);
    CHECK("fertig bleibt fertig", sys_pbkdf2_step(&p, step) == 1);
    CHECK("Zwischenwerte geloescht", p.in[0] == 0 && p.out[4] == 0 && p.u[2] == 0 && p.t[1] == 0);
    memcpy(o, p.key, 32);
}

static void norm(void)
{
    static uint8_t a[1000];
    uint8_t o[64], k[80], b[64];
    sys_sha1_t s;
    sys_aes_t aes;
    int i, j;

    /* FIPS 180 */
    sha1((const uint8_t *)"abc", 3, o);  CHECK("SHA-1 abc", is(o, "a9993e364706816aba3e25717850c26c9cd0d89d"));
    sha1((const uint8_t *)"", 0, o);     CHECK("SHA-1 leer", is(o, "da39a3ee5e6b4b0d3255bfef95601890afd80709"));
    sha1((const uint8_t *)"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, o);
    CHECK("SHA-1 zwei Bloecke", is(o, "84983e441c3bd26ebaae4aa1f95129e5e54670f1"));
    memset(a, 'a', sizeof a); sys_sha1_begin(&s); for (i = 0; i < 1000; i++) sys_sha1_add(&s, a, 1000); sys_sha1_end(&s, o);
    CHECK("SHA-1 Million", is(o, "34aa973cd4c4daa4f61eeb2bdbad27316534016f"));
    /* RFC 2202 */
    memset(k, 0x0b, 20); hmac(k, 20, (const uint8_t *)"Hi There", 8, o); CHECK("HMAC 1", is(o, "b617318655057264e28bc0b6fb378c8ef146be00"));
    hmac((const uint8_t *)"Jefe", 4, (const uint8_t *)"what do ya want for nothing?", 28, o); CHECK("HMAC 2", is(o, "effcdf6ae5eb2fa2d27416d5f184df9c259a7c79"));
    memset(k, 0xaa, 20); memset(b, 0xdd, 50); hmac(k, 20, b, 50, o); CHECK("HMAC 3", is(o, "125d7342b9ac11cd91a39af48aa17b4f63f175d3"));
    for (i = 0; i < 25; i++) { k[i] = (uint8_t)(i + 1); } memset(b, 0xcd, 50); hmac(k, 25, b, 50, o); CHECK("HMAC 4", is(o, "4c9007f4026250c6bc8414f9bf50c86c2d7235da"));
    memset(k, 0x0c, 20); hmac(k, 20, (const uint8_t *)"Test With Truncation", 20, o); CHECK("HMAC 5", is(o, "4c1a03424b55e07fe7f27be1d58bb9324a9a5a04"));
    /* IEEE 802.11, Anhang M.4: PMK */
    static const uint32_t st[] = { 1, 7, 8, 4095, 4096, 4097, 8192, 100000 };
    for (i = 0; i < 8; i++) {
        pmk("password", (const uint8_t *)"IEEE", 4, st[i], o);
        CHECK("PMK password/IEEE", is(o, "f42c6fc52df0ebef9ebb4b90b38a5f902e83fe1b135a70e23aed762e9710a12e"));
    }
    pmk("ThisIsAPassword", (const uint8_t *)"ThisIsASSID", 11, 16, o);
    CHECK("PMK ThisIsAPassword", is(o, "0dc0d6eb90555ed6419756b9a15ec3e3209b63df707dd508d14581f8982721af"));
    memset(a, 'a', 32); a[32] = 0; memset(k, 'Z', 32);
    pmk((char *)a, k, 32, 16, o); CHECK("PMK 32/32", is(o, "becb93866bb8c3832cb777c2f559807c8c59afcb6eae734885001300a981cc62"));
    /* IEEE 802.11, Anhang M.3: PRF */
    memset(k, 0x0b, 20); sys_prf(k, 20, "prefix", (const uint8_t *)"Hi There", 8, o, 64);
    CHECK("PRF-512", is(o, "bcd4c650b30b9684951829e0d75f9d54b862175ed9f00606e17d8da35402ffee75df78c3d31e0f889f012120c0862beb67753e7439ae242edb8373698356cf5a"));
    memset(o, 0x55, 64); sys_prf(k, 20, "prefix", (const uint8_t *)"Hi There", 8, o, 48);
    CHECK("PRF schreibt nur die verlangte Laenge", is(o, "bcd4c650b30b9684951829e0d75f9d54b862175ed9f00606e17d8da35402ffee75df78c3d31e0f889f012120c0862beb") && o[48] == 0x55);
    /* FIPS 197 */
    hex("000102030405060708090a0b0c0d0e0f", k); sys_aes_key(&aes, k);
    hex("69c4e0d86a7b0430d8cdb78070b4c55a", b); sys_aes_decrypt(&aes, b); CHECK("AES C.1", is(b, "00112233445566778899aabbccddeeff"));
    hex("2b7e151628aed2a6abf7158809cf4f3c", k); sys_aes_key(&aes, k);
    CHECK("AES Rundenschluessel A.1", is((const uint8_t *)(aes.rk + 40), "d014f9a8c9ee2589e13f0cc8b6630ca6"));
    hex("3925841d02dc09fbdc118597196a0b32", b); sys_aes_decrypt(&aes, b); CHECK("AES B", is(b, "3243f6a8885a308d313198a2e0370734"));
    /* RFC 3394 4.1 */
    hex("000102030405060708090a0b0c0d0e0f", k);
    hex("1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5", b);
    CHECK("Unwrap", sys_key_unwrap(k, b, 24) == 0 && is(b + 8, "00112233445566778899aabbccddeeff"));
    for (i = 0; i < 24 * 8; i++) {
        hex("1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5", b); b[i / 8] ^= (uint8_t)(1u << (i % 8));
        CHECK("Unwrap mit gekipptem Bit", sys_key_unwrap(k, b, 24) == -1);
        for (j = 0; j < 24 && b[j] == 0; j++) { }
        CHECK("... Puffer geloescht", j == 24);
    }
    CHECK("Unwrap Laengen", sys_key_unwrap(k, b, 0) == -1 && sys_key_unwrap(k, b, 16) == -1 && sys_key_unwrap(k, b, 25) == -1 &&
          sys_key_unwrap(k, b, SYS_UNWRAP_MAX + 8u) == -1);
    CHECK("Vergleich", sys_differ(k, k, 16) == 0 && sys_differ(k, k + 1, 16) == 1 && sys_differ(k, k + 1, 0) == 0);
}

static void tasks(void)
{
    static char line[9000], w[4][4200];
    static uint8_t a[2100], b[2100], o[2100];
    uint32_t i, n, m;
    while (fgets(line, sizeof line, stdin)) {
        if (sscanf(line, "%4199s %4199s %4199s %4199s", w[0], w[1], w[2], w[3]) != 4) exit(2);
        n = hex(w[1], a); m = hex(w[2], b);
        switch (w[0][0]) {
        case 's': sha1(a, n, o); n = 20; break;
        case 'h': hmac(a, n, b, m, o); n = 20; break;
        case 'p': a[n] = 0; pmk((char *)a, b, m, 1u + n % 40u, o); n = 32; break;
        case 'f': sys_prf(a, n, "Pairwise key expansion", b, m, o, (uint32_t)atoi(w[3])); n = (uint32_t)atoi(w[3]); break;
        case 'u': memcpy(o, b, m); if (sys_key_unwrap(a, o, m) != 0) { puts("-"); continue; } memmove(o, o + 8, m - 8u); n = m - 8u; break;
        default: exit(2);
        }
        for (i = 0; i < n; i++) printf("%02x", o[i]);
        puts("");
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "-z") == 0) { tasks(); return g_bad != 0; }
    norm();
    printf("test_wpa_crypto: %u Pruefungen, %u Fehler\n", g_n, g_bad);
    return g_bad != 0;
}
