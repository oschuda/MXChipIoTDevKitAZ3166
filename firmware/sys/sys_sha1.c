#include "sys_sha1.h"
#include <string.h>

#define ROL(x, n) (((x) << (n)) | ((x) >> (32u - (n))))

/* w wird ueberschrieben */
static void block(uint32_t h[5], uint32_t w[16])
{
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], i, f, t;

    for (i = 0; i < 80u; i++) {
        t = w[i & 15u];
        if (i >= 16u) {
            t ^= w[(i + 13u) & 15u] ^ w[(i + 8u) & 15u] ^ w[(i + 2u) & 15u];
            w[i & 15u] = t = ROL(t, 1);
        }
        t += e + ROL(a, 5);
        if (i < 20u)      f = (d ^ (b & (c ^ d))) + 0x5A827999u;
        else if (i < 40u) f = (b ^ c ^ d) + 0x6ED9EBA1u;
        else if (i < 60u) f = ((b & c) | (d & (b | c))) + 0x8F1BBCDCu;
        else              f = (b ^ c ^ d) + 0xCA62C1D6u;
        t += f;
        e = d; d = c; c = ROL(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

static void put(uint8_t *o, const uint32_t *h, uint32_t len)
{
    uint32_t i;

    for (i = 0; i < len; i++) o[i] = (uint8_t)(h[i / 4u] >> (24u - 8u * (i % 4u)));
}

void sys_sha1_begin(sys_sha1_t *s)
{
    s->h[0] = 0x67452301u; s->h[1] = 0xEFCDAB89u; s->h[2] = 0x98BADCFEu; s->h[3] = 0x10325476u; s->h[4] = 0xC3D2E1F0u;
    s->n = 0u;
}

/* vier Byte, hoechstwertiges zuerst; der Compiler macht daraus einen Befehl */
static uint32_t be(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

void sys_sha1_add(sys_sha1_t *s, const uint8_t *p, uint32_t len)
{
    uint32_t w[16], i, at, k;

    while (len != 0u) {
        at = s->n & 63u;
        k = 64u - at < len ? 64u - at : len;
        memcpy(s->buf + at, p, k);
        s->n += k; p += k; len -= k;
        if (at + k == 64u) {
            for (i = 0; i < 16u; i++) w[i] = be(s->buf + 4u * i);
            block(s->h, w);
        }
    }
}

void sys_sha1_end(sys_sha1_t *s, uint8_t out[20])
{
    static const uint8_t pad[64] = { 0x80u };
    uint32_t bits[2];
    uint8_t  l[8];

    bits[0] = s->n >> 29; bits[1] = s->n << 3;
    put(l, bits, 8u);
    sys_sha1_add(s, pad, 1u + ((55u - s->n) & 63u));
    sys_sha1_add(s, l, 8u);
    put(out, s->h, 20u);
}

void sys_wipe(void *p, uint32_t len)
{
    volatile uint8_t *b = p;

    while (len-- != 0u) *b++ = 0u;
}

int sys_differ(const uint8_t *a, const uint8_t *b, uint32_t len)
{
    volatile uint8_t d = 0u;

    while (len-- != 0u) d = (uint8_t)(d | (*a++ ^ *b++));
    return d != 0u;
}

void sys_hmac_begin(sys_hmac_t *m, const uint8_t *key, uint32_t key_len)
{
    uint8_t  p[64];
    uint32_t i;

    for (i = 0; i < 64u; i++) p[i] = (uint8_t)((i < key_len ? key[i] : 0u) ^ 0x36u);
    sys_sha1_begin(&m->in);
    sys_sha1_add(&m->in, p, 64u);
    for (i = 0; i < 64u; i++) p[i] ^= 0x36u ^ 0x5Cu;
    sys_sha1_begin(&m->out);
    sys_sha1_add(&m->out, p, 64u);
    sys_wipe(p, sizeof p);
}

void sys_hmac_end(sys_hmac_t *m, uint8_t out[20])
{
    sys_sha1_end(&m->in, out);
    sys_sha1_add(&m->out, out, 20u);
    sys_sha1_end(&m->out, out);
    sys_wipe(m, sizeof *m);
}

/* Eine Haelfte von HMAC ueber 20 Byte: genau ein Block, der Schluesselblock steckt schon in key */
static void half(const uint32_t key[5], const uint32_t in[5], uint32_t out[5])
{
    uint32_t w[16] = { 0 };

    memcpy(w, in, 20u);
    w[5] = 0x80000000u;
    w[15] = (64u + 20u) * 8u;
    memcpy(out, key, 20u);
    block(out, w);
}

void sys_pbkdf2_begin(sys_pbkdf2_t *p, const char *pass, uint32_t pass_len, const uint8_t *salt, uint32_t salt_len)
{
    sys_hmac_t m;

    sys_hmac_begin(&m, (const uint8_t *)pass, pass_len);
    memcpy(p->in, m.in.h, 20u);
    memcpy(p->out, m.out.h, 20u);
    sys_wipe(&m, sizeof m);
    p->salt_len = (uint8_t)(salt_len < 32u ? salt_len : 32u);
    memcpy(p->salt, salt, p->salt_len);
    p->left = SYS_PBKDF2_ROUNDS;
}

int sys_pbkdf2_step(sys_pbkdf2_t *p, uint32_t rounds)
{
    sys_sha1_t s;
    uint8_t    b[20];
    uint32_t   i;

    for (; rounds != 0u && p->left != 0u; rounds--) {
        if (p->left % 4096u == 0u) {            /* erste Runde eines Blocks: Salz und Blocknummer */
            const uint8_t nr[4] = { 0u, 0u, 0u, (uint8_t)(p->left == SYS_PBKDF2_ROUNDS ? 1u : 2u) };

            memcpy(s.h, p->in, 20u);
            s.n = 64u;
            sys_sha1_add(&s, p->salt, p->salt_len);
            sys_sha1_add(&s, nr, 4u);
            sys_sha1_end(&s, b);
            memcpy(p->u, s.h, 20u);
            memset(p->t, 0, sizeof p->t);
        } else {
            half(p->in, p->u, p->u);
        }
        half(p->out, p->u, p->u);
        for (i = 0; i < 5u; i++) p->t[i] ^= p->u[i];
        p->left--;
        if (p->left == 4096u) put(p->key, p->t, 20u);
        if (p->left == 0u) {
            put(p->key + 20, p->t, 12u);
            sys_wipe(p->in, sizeof p->in + sizeof p->out + sizeof p->u + sizeof p->t);
        }
    }
    return p->left == 0u;
}

void sys_prf(const uint8_t *key, uint32_t key_len, const char *label, const uint8_t *data, uint32_t data_len,
             uint8_t *out, uint32_t out_len)
{
    sys_hmac_t m, first;
    uint8_t    h[20], i = 0u;
    uint32_t   n;

    sys_hmac_begin(&first, key, key_len);
    while (out_len != 0u) {
        m = first;
        sys_sha1_add(&m.in, (const uint8_t *)label, (uint32_t)strlen(label) + 1u);
        sys_sha1_add(&m.in, data, data_len);
        sys_sha1_add(&m.in, &i, 1u);
        sys_hmac_end(&m, h);
        n = out_len < 20u ? out_len : 20u;
        memcpy(out, h, n);
        out += n;
        out_len -= n;
        i++;
    }
    sys_wipe(&first, sizeof first);
    sys_wipe(h, sizeof h);
}
