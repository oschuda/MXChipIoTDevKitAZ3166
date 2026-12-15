/* bcm_frame.c - siehe bcm_frame.h. Byteweiser Zugriff: unabhaengig von Ausrichtung und Bytefolge. */
#include "bcm_frame.h"
#include <string.h>

#define CH_CONTROL 0u
#define CH_EVENT   1u
#define CH_DATA    2u

#define CDC_SET         0x02u
#define CDC_IF_SHIFT    12
#define CDC_REQID_SHIFT 16
#define BDC_VERSION     0x20u

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put32(uint8_t *p, uint32_t v)
{
    put16(p, v & 0xFFFFu);
    put16(p + 2, v >> 16);
}

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return le16(p) | (le16(p + 2) << 16); }
static uint32_t be16(const uint8_t *p) { return ((uint32_t)p[0] << 8) | (uint32_t)p[1]; }
static uint32_t be32(const uint8_t *p) { return (be16(p) << 16) | be16(p + 2); }

/* SDPCM-Kopf samt Fuellung bis data_offset; verbraucht eine Sendenummer */
static void put_sdpcm(bcm_link_t *l, uint8_t *out, size_t total, uint8_t channel, uint8_t offset)
{
    memset(out, 0, offset);
    put16(out, (uint32_t)total);
    put16(out + 2, ~(uint32_t)total & 0xFFFFu);
    out[4] = l->tx_seq++;
    out[5] = channel;
    out[7] = offset;
}

int bcm_build_control(bcm_link_t *l, const bcm_request_t *r, uint8_t *out, size_t cap)
{
    size_t   name_len;
    size_t   body;
    size_t   total;
    uint8_t *p;

    if (l == NULL || r == NULL || out == NULL || r->ifidx > 15u ||
        (r->data == NULL && r->data_len != 0u)) {
        return BCM_E_ARG;
    }
    name_len = (r->name != NULL) ? strlen(r->name) + 1u : 0u;
    if (name_len > 0xFFFFu || r->data_len > 0xFFFFu) {
        return BCM_E_SPACE;
    }
    body  = name_len + (size_t)r->data_len;
    total = BCM_SDPCM_HDR + BCM_CDC_HDR + body;
    if (total > cap || total > 0xFFFFu) {
        return BCM_E_SPACE;
    }
    if (l->tx_seq == l->tx_max) {
        return BCM_E_CREDIT;
    }

    put_sdpcm(l, out, total, CH_CONTROL, BCM_SDPCM_HDR);
    l->reqid++;
    l->pending = 1u;

    p = out + BCM_SDPCM_HDR;
    put32(p, r->cmd);
    put32(p + 4, (uint32_t)body);
    put32(p + 8, ((uint32_t)l->reqid << CDC_REQID_SHIFT) |
                 ((uint32_t)r->ifidx << CDC_IF_SHIFT) | (r->set ? CDC_SET : 0u));
    put32(p + 12, 0u);
    p += BCM_CDC_HDR;
    if (name_len != 0u) {
        memcpy(p, r->name, name_len);
    }
    if (r->data_len != 0u) {
        memcpy(p + name_len, r->data, r->data_len);
    }
    return (int)total;
}

int bcm_build_data(bcm_link_t *l, const uint8_t *eth, uint16_t len, uint8_t *out, size_t cap)
{
    size_t total = BCM_DATA_OFFSET + BCM_BDC_HDR + (size_t)len;

    if (l == NULL || eth == NULL || out == NULL) {
        return BCM_E_ARG;
    }
    if (total > cap || total > 0xFFFFu) {
        return BCM_E_SPACE;
    }
    if (l->tx_seq == l->tx_max) {
        return BCM_E_CREDIT;
    }
    put_sdpcm(l, out, total, CH_DATA, BCM_DATA_OFFSET);
    put32(out + BCM_DATA_OFFSET, BDC_VERSION);   /* Prioritaet, Schnittstelle, Offset = 0 */
    memcpy(out + BCM_DATA_OFFSET + BCM_BDC_HDR, eth, len);
    return (int)total;
}

int bcm_rx_length(const uint8_t first4[4], size_t cap)
{
    uint32_t len;

    if (first4 == NULL) {
        return BCM_E_ARG;
    }
    len = le16(first4);
    if (len == 0u) {
        return 0;
    }
    if ((len ^ le16(first4 + 2)) != 0xFFFFu || len < BCM_SDPCM_HDR) {
        return BCM_E_HEADER;
    }
    if (len > cap) {
        return BCM_E_SPACE;
    }
    return (int)len;
}

static int parse_control(bcm_link_t *l, bcm_rx_t *out)
{
    const uint8_t *p = out->data;
    uint32_t       len;

    if (out->data_len < BCM_CDC_HDR) {
        return BCM_E_SHORT;
    }
    len = le32(p + 4);
    if (len > (uint32_t)out->data_len - BCM_CDC_HDR) {
        return BCM_E_SHORT;
    }
    if (!l->pending || (le32(p + 8) >> CDC_REQID_SHIFT) != l->reqid) {
        return BCM_E_UNEXPECTED;
    }
    l->pending    = 0u;
    out->cmd      = le32(p);
    out->status   = le32(p + 12);
    out->data     = p + BCM_CDC_HDR;
    out->data_len = (uint16_t)len;
    return BCM_RX_CONTROL;
}

/* Ueberspringt BDC-Kopf und Zusatzworte. Der Offset kommt vom Chip und wird geprueft. */
static int skip_bdc(bcm_rx_t *out)
{
    uint32_t skip;

    if (out->data_len < BCM_BDC_HDR) {
        return BCM_E_SHORT;
    }
    skip = BCM_BDC_HDR + (uint32_t)out->data[3] * 4u;
    if (skip > out->data_len) {
        return BCM_E_OFFSET;
    }
    out->data    += skip;
    out->data_len = (uint16_t)(out->data_len - skip);
    return 0;
}

static int parse_event(bcm_rx_t *out)
{
    const uint8_t *p;
    const uint8_t *e;
    int            rc;

    if (out->data_len == 0u) {
        return BCM_RX_EMPTY;
    }
    rc = skip_bdc(out);
    if (rc != 0) {
        return rc;
    }
    if (out->data_len < BCM_EVENT_HDR) {
        return BCM_E_SHORT;
    }
    p = out->data;
    /* Ethertype 0x886C, danach Broadcom-Kopf mit Kennung 00:10:18 */
    if (be16(p + 12) != 0x886Cu || p[19] != 0x00u || p[20] != 0x10u || p[21] != 0x18u) {
        return BCM_E_EVENT;
    }
    e = p + 24;
    if (be32(e + 4) >= BCM_EVENT_COUNT) {
        return BCM_E_EVENT;
    }
    out->event_flags  = (uint16_t)be16(e + 2);
    out->event        = be32(e + 4);
    out->event_status = be32(e + 8);
    out->event_reason = be32(e + 12);
    out->event_len    = be32(e + 20);
    memcpy(out->addr, e + 24, 6u);
    out->data        += BCM_EVENT_HDR;
    out->data_len     = (uint16_t)(out->data_len - BCM_EVENT_HDR);
    return BCM_RX_EVENT;
}

int bcm_rx_parse(bcm_link_t *l, const uint8_t *f, size_t len, bcm_rx_t *out)
{
    int rc;

    if (l == NULL || f == NULL || out == NULL || len < 4u) {
        return BCM_E_ARG;
    }
    memset(out, 0, sizeof(*out));
    rc = bcm_rx_length(f, len);
    if (rc <= 0) {
        return rc;                              /* 0 == BCM_RX_NONE */
    }
    if ((size_t)rc != len) {
        return BCM_E_HEADER;
    }
    if (f[7] < BCM_SDPCM_HDR || f[7] > len) {
        return BCM_E_OFFSET;
    }
    l->tx_max = f[9];
    if (len == BCM_SDPCM_HDR) {
        out->kind = BCM_RX_CREDIT;
        return BCM_RX_CREDIT;
    }

    out->data     = f + f[7];
    out->data_len = (uint16_t)(len - f[7]);
    switch (f[5] & 0x0Fu) {
    case CH_CONTROL: rc = parse_control(l, out); break;
    case CH_EVENT:   rc = parse_event(out); break;
    case CH_DATA:
        rc = skip_bdc(out);
        if (rc == 0) {
            rc = BCM_RX_DATA;
        }
        break;
    default:         rc = BCM_E_CHANNEL; break;
    }
    if (rc < 0) {
        memset(out, 0, sizeof(*out));
        return rc;
    }
    out->kind = (bcm_rx_kind_t)rc;
    return rc;
}

int bcm_event_mask_set(uint8_t mask[BCM_EVENT_MASK_LEN], uint32_t event)
{
    if (mask == NULL || event >= BCM_EVENT_COUNT) {
        return BCM_E_ARG;
    }
    mask[event >> 3] = (uint8_t)(mask[event >> 3] | (1u << (event & 7u)));
    return 0;
}
