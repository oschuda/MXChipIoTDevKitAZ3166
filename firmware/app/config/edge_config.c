/*
 * edge_config.c - siehe edge_config.h.
 *
 * Datensatz (Zahlen mit dem niederwertigen Byte zuerst):
 *   0 "EDGC"   4 Fassung 2 oder 3 (2)   6 Laenge 316 oder 324 (2)   8 laufende Nummer (4)   12 CRC-32 ueber Byte 4-11 und 16 bis Ende (4)
 *  16 Land (2)  18 Leistung dBm (1)  19 IP-Art (1)  20 Broker-Port (2)  22 Optionen (1, Bit 0 = SGP30, Bit 1 = Multichannel-Gassensor, Bit 2 = Modbus ein, Bit 3 = MQTT aus, Bit 4 bis 6 Fernneustart und Sendeleistung, Bit 7 = IPv6)  23 reserviert, 0 (1)
 *  24 IP  28 Maske  32 Gateway  36 DNS (je 4)
 *  40 SSID (32)  72 Kennwort (64)  136 Broker (64)  200 Benutzer (36)  236 Broker-Kennwort (64)  300 Knotenkennung (16)
 * Fassung 3 (nur mit gesetzter MAC-Adresse): 316 MAC-Adresse (6)  322 reserviert, 0 (2). Ohne MAC-Adresse bleibt es bei Fassung 2.
 * Texte sind mit Nullen aufgefuellt. Jedes Byte hinter einem Text muss 0 sein.
 */
#include <stddef.h>
#include <string.h>
#include "edge_config.h"

#define CFG_VERSION CFG_FORMAT

void cfg_wipe(void *p, uint32_t len)
{
    volatile uint8_t *b = p;

    while (len-- != 0u) {
        *b++ = 0u;
    }
}

const char *cfg_err_name(cfg_err_t e)
{
    static const char *const k[] = { "ok", "Datensatz", "Land", "Leistung", "SSID", "Kennwort", "Broker", "Port", "Anmeldung", "IP", "Knoten", "Option", "MAC" };

    return (uint32_t)e < sizeof k / sizeof k[0] ? k[e] : "unbekannt";
}

/* Laenge eines Textes im Feld der Groesse cap, oder cap, wenn das Ende fehlt */
static uint32_t len_of(const char *s, uint32_t cap)
{
    uint32_t n = 0u;

    while (n < cap && s[n] != '\0') {
        n++;
    }
    return n;
}

static int printable(const char *s, uint32_t n)
{
    while (n-- != 0u) {
        if (s[n] < ' ' || s[n] > '~') {
            return 0;
        }
    }
    return 1;
}

int cfg_parse_ip(const char *s, uint8_t out[4])
{
    uint32_t i, v, n;

    for (i = 0u; i < 4u; i++) {
        for (v = n = 0u; *s >= '0' && *s <= '9' && n < 4u; s++, n++) {
            if (n == 1u && v == 0u) {
                return 0;                       /* fuehrende Null: mancher liest das oktal */
            }
            v = v * 10u + (uint32_t)(*s - '0');
        }
        if (n == 0u || v > 255u || *s != (i < 3u ? '.' : '\0')) {
            return 0;
        }
        out[i] = (uint8_t)v;
        if (i < 3u) {
            s++;
        }
    }
    return 1;
}

/* Name: Buchstaben, Ziffern, '-' und '.', kein Teil leer. Was nur aus Ziffern und Punkten besteht, muss eine Adresse sein. */
static int host_ok(const char *s, int *is_ip)
{
    uint8_t  a[4];
    uint32_t n = len_of(s, CFG_HOST_MAX + 1u), i, digits = 0u;

    *is_ip = 0;
    if (n == 0u || n > CFG_HOST_MAX) {
        return 0;
    }
    for (i = 0u; i < n; i++) {
        char c = s[i];
        int  num = c >= '0' && c <= '9';

        if (!num && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && c != '-' && c != '.') {
            return 0;
        }
        if ((c == '.' || c == '-') && (i == 0u || i + 1u == n || s[i - 1u] == '.' || s[i + 1u] == '.')) {
            return 0;
        }
        digits += (uint32_t)(num || c == '.');
    }
    if (digits == n) {
        *is_ip = cfg_parse_ip(s, a) && a[0] != 0u && a[0] != 127u && a[0] < 224u;
        return *is_ip;
    }
    return 1;
}

static uint32_t ip_num(const uint8_t a[4])
{
    return (uint32_t)a[0] << 24 | (uint32_t)a[1] << 16 | (uint32_t)a[2] << 8 | a[3];
}

static int ip_ok(const edge_config_t *c, int host_is_ip)
{
    uint32_t ip = ip_num(c->ip), mask = ip_num(c->mask), gw = ip_num(c->gw), dns = ip_num(c->dns), inv = ~mask;

    if (c->ip_mode == CFG_IP_DHCP) {
        return (ip | mask | gw | dns) == 0u;    /* sonst waere unklar, was gilt */
    }
    if (c->ip_mode != CFG_IP_STATIC) {
        return 0;
    }
    if (inv < 3u || (inv & (inv + 1u)) != 0u || mask == 0u) {
        return 0;                               /* Maske mit Luecken oder ohne Platz fuer Geraete */
    }
    if (c->ip[0] == 0u || c->ip[0] == 127u || c->ip[0] >= 224u || (ip & inv) == 0u || (ip & inv) == inv) {
        return 0;
    }
    if (gw != 0u && ((gw & mask) != (ip & mask) || gw == ip || (gw & inv) == 0u || (gw & inv) == inv)) {
        return 0;
    }
    return host_is_ip || dns != 0u;             /* ein Name braucht einen DNS-Server */
}

/* Knotenkennung: 1 bis CFG_NODE_MAX Zeichen aus a-z, 0-9, '-', '_' */
static int node_ok(const char *s)
{
    uint32_t n = len_of(s, CFG_NODE_MAX + 1u), i;

    if (n == 0u || n > CFG_NODE_MAX) {
        return 0;
    }
    for (i = 0u; i < n; i++) {
        char ch = s[i];

        if (!(ch >= 'a' && ch <= 'z') && !(ch >= '0' && ch <= '9') && ch != '-' && ch != '_') {
            return 0;
        }
    }
    return 1;
}

cfg_err_t cfg_check(const edge_config_t *c)
{
    uint32_t n, u;
    int      host_is_ip;

    if (c == NULL) {
        return CFG_E_RECORD;
    }
    if (c->country[0] < 'A' || c->country[0] > 'Z' || c->country[1] < 'A' || c->country[1] > 'Z' || c->country[2] != '\0' ||
        (c->country[0] == 'X' && c->country[1] == 'X')) {
        return CFG_E_COUNTRY;
    }
    if (c->tx_dbm < 1) {
        return CFG_E_POWER;
    }
    n = len_of(c->ssid, CFG_SSID_MAX + 1u);
    if (n == 0u || n > CFG_SSID_MAX) {
        return CFG_E_SSID;
    }
    n = len_of(c->psk, CFG_PSK_MAX + 1u);
    if (n < CFG_PSK_MIN || n > CFG_PSK_MAX || !printable(c->psk, n)) {
        return CFG_E_PSK;
    }
    if ((c->options & CFG_OPT_MQTT_OFF) != 0u && c->host[0] == '\0' && c->port == 0u) {
        host_is_ip = 1;                         /* kein Broker noetig, also auch kein DNS-Server */
    } else {
        if (!host_ok(c->host, &host_is_ip)) {
            return CFG_E_HOST;
        }
        if (c->port == 0u) {
            return CFG_E_PORT;
        }
    }
    u = len_of(c->user, CFG_USER_MAX + 1u);
    n = len_of(c->pass, CFG_PASS_MAX + 1u);
    if (u > CFG_USER_MAX || n > CFG_PASS_MAX || (u == 0u && n != 0u) || !printable(c->user, u) || !printable(c->pass, n)) {
        return CFG_E_LOGIN;
    }
    if (!ip_ok(c, host_is_ip)) {
        return CFG_E_IP;
    }
    if ((c->options & ~CFG_OPT_ALL) != 0u || (c->options & (CFG_OPT_MODBUS | CFG_OPT_MQTT_OFF)) == CFG_OPT_MQTT_OFF) {
        return CFG_E_OPTION;
    }
    if ((c->mac[0] & 1u) != 0u) {
        return CFG_E_MAC;                       /* Gruppenadresse: kein einzelnes Geraet */
    }
    return node_ok(c->node) ? CFG_OK : CFG_E_NODE;
}

static int mac_set(const uint8_t m[6])
{
    return (m[0] | m[1] | m[2] | m[3] | m[4] | m[5]) != 0u;
}

uint32_t cfg_record_len(const edge_config_t *c)
{
    return c != NULL && mac_set(c->mac) ? CFG_RECORD_V3_LEN : CFG_RECORD_V2_LEN;
}

static uint32_t crc_add(uint32_t crc, const uint8_t *p, uint32_t len)
{
    uint32_t i;

    while (len-- != 0u) {
        crc ^= *p++;
        for (i = 0u; i < 8u; i++) {
            crc = crc >> 1 ^ ((crc & 1u) != 0u ? 0xEDB88320u : 0u);
        }
    }
    return crc;
}
static uint32_t record_crc(const uint8_t *r, uint32_t len)
{
    return ~crc_add(crc_add(0xFFFFFFFFu, r + 4, 8u), r + 16, len - 16u);
}
static void rec_put(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
static uint32_t rec_get(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

cfg_err_t cfg_encode(const edge_config_t *c, uint32_t seq, uint8_t out[CFG_RECORD_LEN])
{
    cfg_err_t e = cfg_check(c);
    uint32_t  len = cfg_record_len(c);

    memset(out, 0, CFG_RECORD_LEN);
    if (e != CFG_OK) {
        return e;
    }
    memcpy(out, "EDGC", 4u);
    out[4] = len == CFG_RECORD_V3_LEN ? CFG_FORMAT_MAC : CFG_VERSION;
    out[6] = (uint8_t)(len & 0xFFu);
    out[7] = (uint8_t)(len >> 8);
    rec_put(out + 8, seq);
    memcpy(out + 16, c->country, 2u);
    out[18] = (uint8_t)c->tx_dbm;
    out[19] = c->ip_mode;
    out[20] = (uint8_t)c->port;
    out[21] = (uint8_t)(c->port >> 8);
    out[22] = c->options;
    memcpy(out + 24, c->ip, 4u);
    memcpy(out + 28, c->mask, 4u);
    memcpy(out + 32, c->gw, 4u);
    memcpy(out + 36, c->dns, 4u);
    memcpy(out + 40, c->ssid, strlen(c->ssid));
    memcpy(out + 72, c->psk, strlen(c->psk));
    memcpy(out + 136, c->host, strlen(c->host));
    memcpy(out + 200, c->user, strlen(c->user));
    memcpy(out + 236, c->pass, strlen(c->pass));
    memcpy(out + 300, c->node, strlen(c->node));
    if (len == CFG_RECORD_V3_LEN) {
        memcpy(out + 316, c->mac, 6u);
    }
    rec_put(out + 12, record_crc(out, len));
    return CFG_OK;
}

/* Textfeld uebernehmen. 0, wenn hinter dem Ende noch etwas steht oder der Text zu lang ist. */
static int take(char *dst, uint32_t max, const uint8_t *src, uint32_t field)
{
    uint32_t n = len_of((const char *)src, field), i;

    for (i = n; i < field; i++) {
        if (src[i] != 0u) {
            return 0;
        }
    }
    if (n > max) {
        return 0;
    }
    memcpy(dst, src, n);
    return 1;
}

cfg_err_t cfg_decode(const uint8_t in[CFG_RECORD_LEN], edge_config_t *c, uint32_t *seq)
{
    cfg_err_t e = CFG_E_RECORD;

    if (c == NULL) {
        return e;
    }
    memset(c, 0, sizeof *c);
    if (in != NULL && memcmp(in, "EDGC", 4u) == 0 && in[5] == 0u && (in[4] == CFG_VERSION || in[4] == CFG_FORMAT_MAC) &&
        ((uint32_t)in[6] | (uint32_t)in[7] << 8) == (in[4] == CFG_FORMAT_MAC ? CFG_RECORD_V3_LEN : CFG_RECORD_V2_LEN) &&
        rec_get(in + 12) == record_crc(in, in[4] == CFG_FORMAT_MAC ? CFG_RECORD_V3_LEN : CFG_RECORD_V2_LEN) &&
        (in[22] & ~CFG_OPT_ALL) == 0u && in[23] == 0u &&
        (in[4] != CFG_FORMAT_MAC || (mac_set(in + 316) && in[322] == 0u && in[323] == 0u))) {
        if (in[4] == CFG_FORMAT_MAC) {
            memcpy(c->mac, in + 316, 6u);
        }
        memcpy(c->country, in + 16, 2u);
        c->tx_dbm = (int8_t)(in[18] < 128u ? in[18] : 0u);
        c->ip_mode = in[19];
        c->port = (uint16_t)(in[20] | (uint32_t)in[21] << 8);
        c->options = in[22];
        memcpy(c->ip, in + 24, 4u);
        memcpy(c->mask, in + 28, 4u);
        memcpy(c->gw, in + 32, 4u);
        memcpy(c->dns, in + 36, 4u);
        if (take(c->ssid, CFG_SSID_MAX, in + 40, 32u) && take(c->psk, CFG_PSK_MAX, in + 72, 64u) &&
            take(c->host, CFG_HOST_MAX, in + 136, 64u) && take(c->user, CFG_USER_MAX, in + 200, 36u) &&
            take(c->pass, CFG_PASS_MAX, in + 236, 64u) &&
            take(c->node, CFG_NODE_MAX, in + 300, 16u)) {
            e = cfg_check(c);
        }
    }
    if (e != CFG_OK) {
        cfg_wipe(c, (uint32_t)sizeof *c);
    } else if (seq != NULL) {
        *seq = rec_get(in + 8);
    }
    return e;
}
