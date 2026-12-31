#include "sys_blob.h"
#include "sys_sha256.h"
#include <string.h>

/* SHA-256 der bekannten Dateien (docs/phase2-vorbereitung.md). Nur die Pruefsummen, nicht die Dateien.
 * Mit SYS_BLOB_REF_HEADER (sys_blob.h) kommen Laengen und Pruefsummen stattdessen aus einer lokalen Datei. */
#ifdef SYS_BLOB_REF_HEADER
static const uint8_t H_FW[32] = { SYS_BLOB_REF_FW_HASH };
static const uint8_t H_NV[32] = { SYS_BLOB_REF_NV_HASH };
#else
static const uint8_t H_FW[32] = {
    0xbd,0xda,0x2a,0xd3,0x34,0x08,0x1d,0x53,0x94,0xbb,0x7a,0x3c,0x8b,0x73,0x1e,0xb7,
    0xcf,0xad,0x73,0xa0,0xf5,0xc8,0x9c,0xd4,0xf4,0x63,0xff,0xd9,0x50,0x22,0xb5,0x1f };
static const uint8_t H_FW2[32] = {                                                 /* 5.90.230.24 aus Mbed OS 6.17.0 */
    0xbf,0x86,0x1a,0xb4,0xa3,0xfc,0xae,0x44,0xab,0xe4,0x4e,0x78,0xab,0x93,0xb9,0xf3,
    0x2b,0x9c,0xdb,0x2f,0xce,0x5f,0x72,0x0f,0xa8,0xc1,0x9c,0xbc,0x53,0x7f,0x01,0x74 };
static const uint8_t H_EXT[32] = {                                                 /* 5.90.230.10, Werksbestand im externen Flash */
    0x39,0x0c,0xf2,0x55,0x32,0xda,0x25,0x49,0xe6,0xd0,0x13,0x43,0x2b,0x86,0xee,0xd4,
    0xe0,0x7b,0x10,0xe8,0x17,0xf6,0xbd,0xb9,0x72,0x00,0x1b,0x66,0x57,0xef,0x54,0xee };
static const uint8_t H_NV[32] = {
    0xe2,0xfc,0xa9,0xd5,0x49,0x00,0xc3,0x50,0x42,0x01,0x03,0x64,0xd9,0x87,0x99,0x1f,
    0xbb,0x37,0x79,0x4c,0xe6,0x8d,0xc6,0x93,0x48,0xf2,0x94,0x6f,0x27,0xd8,0x4f,0xe4 };
#endif

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t up4(uint32_t n) { return (n + 3u) & ~3u; }

static void (*g_kick)(void);
void sys_blob_set_kick(void (*kick)(void)) { g_kick = kick; }

static int hash_is(const uint8_t *p, uint32_t len, const uint8_t *want)
{
    sys_sha256_t s;
    uint8_t      d[32];
    uint32_t     i, diff = 0u;

    sys_sha256_begin(&s);
    for (i = 0; i < len; i += 4096u) {
        if (g_kick != 0) g_kick();
        sys_sha256_add(&s, p + i, len - i < 4096u ? len - i : 4096u);
    }
    sys_sha256_end(&s, d);
    for (i = 0; i < 32u; i++) diff |= (uint32_t)(d[i] ^ want[i]);
    return diff == 0u;
}

/* Kalibrierdaten im Werksbestand: Jeder Block beginnt mit diesem Schluessel, entschieden wird allein nach der Pruefsumme. */
static const uint8_t *find_nv(const uint8_t *f, uint32_t len, const sys_blob_ref_t *ref)
{
    static const char key[] = "manfid=";
    uint32_t          i;

    for (i = 0; ref->nv_len >= sizeof key && len >= ref->nv_len && i <= len - ref->nv_len; i++) {
        if ((i & 4095u) == 0u && g_kick != 0) g_kick();
        if (f[i] == (uint8_t)key[0] && memcmp(f + i, key, sizeof key - 1u) == 0 && hash_is(f + i, ref->nv_len, ref->h_nv)) return f + i;
    }
    return 0;
}

sys_blob_err_t sys_blob_load_ref(const uint8_t *a, uint32_t size, const uint8_t *flash, uint32_t flash_len, const sys_blob_ref_t *ref,
                                 uint32_t refs, const uint8_t **fw, uint32_t *fw_len, const uint8_t **nv, uint32_t *nv_len)
{
    const uint8_t *n;
    uint32_t       fl, nl, i, blank = 1u;

    if (size < 16u) return SYS_BLOB_HEADER;
    for (i = 0; i < 16u; i++) if (a[i] != 0xFFu) blank = 0u;
    if (blank) return SYS_BLOB_EMPTY;
    if (a[0] != 'W' || a[1] != 'B' || a[2] != 'L' || a[3] != 'B' || le32(a + 12) != 0u) return SYS_BLOB_HEADER;
    fl = le32(a + 4); nl = le32(a + 8);
    while (refs != 0u && (fl != ref->fw_len || (nl != 0u && nl != ref->nv_len))) { ref++; refs--; }
    if (refs == 0u) return SYS_BLOB_LENGTH;
    if (16u + up4(fl) + up4(nl) > size) return SYS_BLOB_LENGTH;
    if (!hash_is(a + 16u, fl, ref->h_fw)) return SYS_BLOB_HASH_FW;
    n = a + 16u + up4(fl);
    if (nl != 0u) {
        if (!hash_is(n, nl, ref->h_nv)) return SYS_BLOB_HASH_NVRAM;
    } else {
        n = flash != 0 ? find_nv(flash, flash_len, ref) : 0;
        if (n == 0) return SYS_BLOB_NO_NVRAM;
    }
    *fw = a + 16u; *fw_len = fl;
    *nv = n; *nv_len = ref->nv_len;
    return SYS_BLOB_OK;
}

sys_blob_err_t sys_blob_check_ref(const uint8_t *a, uint32_t size, const sys_blob_ref_t *ref, const uint8_t **fw,
                                  uint32_t *fw_len, const uint8_t **nv, uint32_t *nv_len)
{
    return sys_blob_load_ref(a, size, 0, 0u, ref, 1u, fw, fw_len, nv, nv_len);
}

sys_blob_err_t sys_blob_load(const uint8_t *a, uint32_t size, const uint8_t *flash, uint32_t flash_len, const uint8_t **fw,
                             uint32_t *fw_len, const uint8_t **nv, uint32_t *nv_len)
{
    static const sys_blob_ref_t ref[] = {
        { SYS_BLOB_FW_LEN, SYS_BLOB_NV_LEN, H_FW, H_NV },
#ifndef SYS_BLOB_REF_HEADER
        { SYS_BLOB_FW2_LEN, SYS_BLOB_NV_LEN, H_FW2, H_NV },
#endif
    };

    return sys_blob_load_ref(a, size, flash, flash_len, ref, (uint32_t)(sizeof ref / sizeof ref[0]), fw, fw_len, nv, nv_len);
}

sys_blob_err_t sys_blob_check(const uint8_t *a, uint32_t size, const uint8_t **fw, uint32_t *fw_len,
                              const uint8_t **nv, uint32_t *nv_len)
{
    return sys_blob_load(a, size, 0, 0u, fw, fw_len, nv, nv_len);
}

sys_blob_err_t sys_blob_raw_ref(const uint8_t *p, const uint8_t *flash, uint32_t flash_len, const sys_blob_ref_t *ref, const uint8_t **fw,
                                uint32_t *fw_len, const uint8_t **nv, uint32_t *nv_len)
{
    const uint8_t *n;

    if (!hash_is(p, ref->fw_len, ref->h_fw)) return SYS_BLOB_HASH_FW;
    n = find_nv(flash, flash_len, ref);
    if (n == 0) return SYS_BLOB_NO_NVRAM;
    *fw = p; *fw_len = ref->fw_len;
    *nv = n; *nv_len = ref->nv_len;
    return SYS_BLOB_OK;
}

int sys_blob_may_replace(sys_blob_err_t e, const uint8_t *a, uint32_t size)
{
    return e == SYS_BLOB_EMPTY || (e == SYS_BLOB_HEADER && (size < 4u || memcmp(a, "WBLB", 4u) != 0));
}

sys_blob_err_t sys_blob_ext_ref(sys_blob_err_t e, const uint8_t *a, uint32_t size, const uint8_t *flash, uint32_t flash_len,
                                const uint8_t *(*ext)(void), const sys_blob_ref_t *ref, const uint8_t **fw, uint32_t *fw_len,
                                const uint8_t **nv, uint32_t *nv_len)
{
    const uint8_t *p;
    sys_blob_err_t x;

    if (!sys_blob_may_replace(e, a, size) || ext == 0) return e;
    p = ext();
    if (p == 0) return e;
    x = sys_blob_raw_ref(p + SYS_BLOB_EXT_OFFSET, flash, flash_len, ref, fw, fw_len, nv, nv_len);
    return x == SYS_BLOB_HASH_FW ? e : x;
}

sys_blob_err_t sys_blob_select(const uint8_t *a, uint32_t size, const uint8_t *flash, uint32_t flash_len, const uint8_t *(*ext)(void),
                               const uint8_t **fw, uint32_t *fw_len, const uint8_t **nv, uint32_t *nv_len)
{
    sys_blob_err_t e = sys_blob_load(a, size, flash, flash_len, fw, fw_len, nv, nv_len);

#ifndef SYS_BLOB_REF_HEADER                   /* mit eigenen Soll-Werten gilt nur der Bereich */
    static const sys_blob_ref_t ref = { SYS_BLOB_EXT_LEN, SYS_BLOB_NV_LEN, H_EXT, H_NV };

    e = sys_blob_ext_ref(e, a, size, flash, flash_len, ext, &ref, fw, fw_len, nv, nv_len);
#else
    (void)ext;
#endif
    return e;
}
