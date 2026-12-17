#include "sys_blob.h"
#include "sys_sha256.h"

/* SHA-256 der bekannten Dateien (docs/phase2-vorbereitung.md). Nur die Pruefsummen, nicht die Dateien.
 * Mit SYS_BLOB_REF_HEADER (sys_blob.h) kommen Laengen und Pruefsummen stattdessen aus einer lokalen Datei. */
#ifdef SYS_BLOB_REF_HEADER
static const uint8_t H_FW[32] = { SYS_BLOB_REF_FW_HASH };
static const uint8_t H_NV[32] = { SYS_BLOB_REF_NV_HASH };
#else
static const uint8_t H_FW[32] = {
    0xbd,0xda,0x2a,0xd3,0x34,0x08,0x1d,0x53,0x94,0xbb,0x7a,0x3c,0x8b,0x73,0x1e,0xb7,
    0xcf,0xad,0x73,0xa0,0xf5,0xc8,0x9c,0xd4,0xf4,0x63,0xff,0xd9,0x50,0x22,0xb5,0x1f };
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

sys_blob_err_t sys_blob_check_ref(const uint8_t *a, uint32_t size, const sys_blob_ref_t *ref, const uint8_t **fw,
                                  uint32_t *fw_len, const uint8_t **nv, uint32_t *nv_len)
{
    uint32_t fl, nl, i, blank = 1u;

    if (size < 16u) return SYS_BLOB_HEADER;
    for (i = 0; i < 16u; i++) if (a[i] != 0xFFu) blank = 0u;
    if (blank) return SYS_BLOB_EMPTY;
    if (a[0] != 'W' || a[1] != 'B' || a[2] != 'L' || a[3] != 'B' || le32(a + 12) != 0u) return SYS_BLOB_HEADER;
    fl = le32(a + 4); nl = le32(a + 8);
    if (fl != ref->fw_len || nl != ref->nv_len) return SYS_BLOB_LENGTH;
    if (16u + up4(fl) + up4(nl) > size) return SYS_BLOB_LENGTH;
    if (!hash_is(a + 16u, fl, ref->h_fw)) return SYS_BLOB_HASH_FW;
    if (!hash_is(a + 16u + up4(fl), nl, ref->h_nv)) return SYS_BLOB_HASH_NVRAM;
    *fw = a + 16u; *fw_len = fl;
    *nv = a + 16u + up4(fl); *nv_len = nl;
    return SYS_BLOB_OK;
}

sys_blob_err_t sys_blob_check(const uint8_t *a, uint32_t size, const uint8_t **fw, uint32_t *fw_len,
                              const uint8_t **nv, uint32_t *nv_len)
{
    static const sys_blob_ref_t ref = { SYS_BLOB_FW_LEN, SYS_BLOB_NV_LEN, H_FW, H_NV };

    return sys_blob_check_ref(a, size, &ref, fw, fw_len, nv, nv_len);
}
