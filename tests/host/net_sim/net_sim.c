/* net_sim.c - siehe net_sim.h */
#include <stdio.h>
#include <string.h>
#include "net_sim.h"

#define RTO 600u
enum { F_FIN = 1, F_SYN = 2, F_RST = 4, F_PSH = 8, F_ACK = 16 };
static const uint8_t k_router_mac[6] = { 2, 0, 0, 0, 0, 1 }, k_broker_mac[6] = { 2, 0, 0, 0, 0, 7 };

static uint32_t g16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t g32(const uint8_t *p) { return g16(p) << 16 | g16(p + 2); }
static void     p16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void     p32(uint8_t *p, uint32_t v) { p16(p, v >> 16); p16(p + 2, v & 0xFFFFu); }

static void bad(net_sim_t *s, const char *w, uint32_t v)
{
    if (s->violations++ == 0u) (void)snprintf(s->what, sizeof s->what, "%s (%lu)", w, (unsigned long)v);
}
static uint32_t chance(net_sim_t *s)            /* 0 bis 99 */
{
    s->rnd ^= s->rnd << 13; s->rnd ^= s->rnd >> 17; s->rnd ^= s->rnd << 5;
    return (s->rnd * 0x9E3779B1u >> 12) % 100u;
}
static uint32_t sum(uint32_t a, const uint8_t *p, uint32_t n)
{
    for (; n > 1u; n -= 2u, p += 2) a += g16(p);
    if (n != 0u) a += (uint32_t)p[0] << 8;
    return a;
}
static uint32_t fold(uint32_t a) { while (a >> 16) a = (a & 0xFFFFu) + (a >> 16); return ~a & 0xFFFFu; }

void net_sim_init(net_sim_t *s, ns_send_t send, void *ctx, const uint8_t *mac)
{
    memset(s, 0, sizeof *s);
    s->send = send;
    s->ctx = ctx;
    s->mac = mac;
    s->client_id = "edge-test1";
    s->dns_addr = NS_BROKER;
    s->lease_s = 3600u;
    s->rnd = 0x1234567u;
    s->ra_valid = 86400u;
    s->ra_pref = 14400u;
}

static void out(net_sim_t *s, const uint8_t *f, uint32_t len)
{
    uint8_t  b[1514] = { 0 };
    uint32_t i, n = s->dup != 0u && chance(s) < s->dup ? 2u : 1u;

    memcpy(b, f, len);
    if (len < 60u) len = 60u;                   /* Auffuellung wie im Ethernet: darf das Geraet nicht stoeren */
    for (i = 0; i < n; i++) {
        if (s->loss != 0u && chance(s) < s->loss) continue;
        s->frames_out++;
        (void)s->send(s->ctx, b, len, 2u + 3u * i);
    }
}
static void ip_out(net_sim_t *s, uint32_t from, uint32_t to, uint32_t proto, uint8_t *f, uint32_t n, int bcast)      /* Nutzlast ab f + 34 */
{
    uint32_t a;

    if (bcast) memset(f, 0xFF, 6u); else memcpy(f, s->mac, 6u);
    memcpy(f + 6, from == NS_ROUTER ? k_router_mac : k_broker_mac, 6u);
    p16(f + 12, 0x0800u);
    memset(f + 14, 0, 20u);
    f[14] = 0x45u;
    p16(f + 16, n + 20u);
    f[22] = 64u;
    f[23] = (uint8_t)proto;
    p32(f + 26, from);
    p32(f + 30, to);
    p16(f + 24, fold(sum(0u, f + 14, 20u)));
    a = sum(sum(proto + n, f + 26, 8u), f + 34, n);
    p16(f + 34u + (proto == 6u ? 16u : 6u), fold(a) == 0u && proto == 17u ? 0xFFFFu : fold(a));
    out(s, f, n + 34u);
}

/* --- IPv6 --- */

static const uint8_t k_ll_router[16] = { 0xFE, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFE, 0, 0, 1 };
static const uint8_t k_all_nodes[16] = { 0xFF, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
static const uint8_t k_none[16];

void net_sim_eui(const net_sim_t *s, const uint8_t *prefix, uint8_t o[16])
{
    memset(o, 0, 16u);
    if (prefix != NULL) memcpy(o, prefix, 8u); else { o[0] = 0xFEu; o[1] = 0x80u; }
    o[8] = (uint8_t)(s->mac[0] ^ 2u); o[9] = s->mac[1]; o[10] = s->mac[2]; o[11] = 0xFFu; o[12] = 0xFEu; o[13] = s->mac[3]; o[14] = s->mac[4]; o[15] = s->mac[5];
}
static int own6(const net_sim_t *s, const uint8_t *a)
{
    uint8_t  e[16];
    uint32_t i;

    net_sim_eui(s, NULL, e);
    if (memcmp(a, e, 16u) == 0) return 1;
    for (i = 0; i < 2u; i++) { net_sim_eui(s, s->prefix[i], e); if (memcmp(a, e, 16u) == 0) return 1; }
    return 0;
}
/* Nutzlast ab f + 54, Pruefsumme an Stelle chk der Nutzlast. ext: 8 Byte Zieloptionen (nur Fuellung) davor */
static void ip6_out(net_sim_t *s, const uint8_t *from, const uint8_t *to, uint32_t next, uint32_t hop, uint8_t *f, uint32_t n, uint32_t chk, int unicast, int ext)
{
    static const uint8_t pad[8] = { 0, 0, 1, 4, 0, 0, 0, 0 };

    if (to[0] == 0xFFu && !unicast) { f[0] = f[1] = 0x33u; memcpy(f + 2, to + 12, 4u); } else memcpy(f, s->mac, 6u);
    memcpy(f + 6, k_router_mac, 6u);
    p16(f + 12, 0x86DDu);
    p32(f + 14, 0x60000000u);
    p16(f + 18, n);
    f[20] = (uint8_t)next;
    f[21] = (uint8_t)hop;
    memcpy(f + 22, from, 16u);
    memcpy(f + 38, to, 16u);
    p16(f + 54u + chk, 0u);
    p16(f + 54u + chk, fold(sum(sum(next + n, f + 22, 32u), f + 54, n)));
    if (ext) {
        memmove(f + 62, f + 54, n);
        memcpy(f + 54, pad, 8u);
        f[54] = (uint8_t)next;
        f[20] = 60u;
        n += 8u;
        p16(f + 18, n);
    }
    out(s, f, n + 54u);
}
void net_sim_ra(net_sim_t *s, int unicast)
{
    uint8_t  f[200], *b = f + 54, *o = b + 16;
    uint32_t i;

    memset(f, 0, sizeof f);
    b[0] = 134u; b[4] = 64u; p16(b + 6, 1800u);
    *o++ = 1u; *o++ = 1u; memcpy(o, k_router_mac, 6u); o += 6;
    for (i = 0; i < s->prefixes; i++, o += 32) {
        o[0] = 3u; o[1] = 4u; o[2] = 64u; o[3] = 0xC0u;
        p32(o + 4, s->ra_valid); p32(o + 8, s->ra_pref);
        memcpy(o + 16, s->prefix[i], 8u);
    }
    s->ras++;
    ip6_out(s, k_ll_router, k_all_nodes, 58u, 255u, f, (uint32_t)(o - b), 2u, unicast, 0);
}
void net_sim_ping6(net_sim_t *s, const uint8_t *from, const uint8_t *to)
{
    uint8_t f[54 + 32];
    /* erst die Nachbarsuche des Routers an die Gruppe des Geraets, darauf muss ein NA kommen */
    uint8_t g[16] = { 0xFF, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0xFF, 0, 0, 0 };

    memcpy(g + 13, to + 13, 3u);
    memset(f, 0, sizeof f);
    f[54] = 135u; memcpy(f + 62, to, 16u); f[78] = 1u; f[79] = 1u; memcpy(f + 80, k_router_mac, 6u);
    ip6_out(s, k_ll_router, g, 58u, 255u, f, 32u, 2u, 0, 0);
    memset(f, 0, sizeof f);
    f[54] = 128u; f[59] = 7u; f[61] = 1u; f[62] = 0x5Au;
    ip6_out(s, from, to, 58u, 64u, f, 16u, 2u, 0, 0);
}
static void na_out(net_sim_t *s, const uint8_t *who, const uint8_t *to)
{
    uint8_t f[54 + 32];

    memset(f, 0, sizeof f);
    f[54] = 136u;
    f[58] = to == k_all_nodes ? 0x20u : 0x60u;
    memcpy(f + 62, who, 16u);
    f[78] = 2u; f[79] = 1u; memcpy(f + 80, k_router_mac, 6u);
    ip6_out(s, who, to, 58u, 255u, f, 32u, 2u, 0, 0);
}
static void mc_in(net_sim_t *s, uint32_t dst, const uint8_t *t, uint32_t n);
static void v6_in(net_sim_t *s, const uint8_t *e, uint32_t len)
{
    const uint8_t *src = e + 22, *dst = e + 38, *b = e + 54;
    uint32_t       n = g16(e + 18), next = e[20];
    int            anon = memcmp(src, k_none, 16u) == 0;

    s->v6_frames++;
    if (!s->v6) { bad(s, "IPv6, obwohl ausgeschaltet", len); return; }
    if (len < 54u || e[14] >> 4 != 6u || n + 54u > len) { bad(s, "IPv6: Kopf", len); return; }
    if (!anon && !own6(s, src)) bad(s, "IPv6: Absender", src[0]);
    if (dst[0] == 0xFFu && (e[0] != 0x33u || e[1] != 0x33u || memcmp(e + 2, dst + 12, 4u) != 0)) bad(s, "IPv6: MAC-Adresse der Gruppe", e[0]);
    if (dst[0] != 0xFFu && memcmp(e, k_router_mac, 6u) != 0) bad(s, "IPv6: MAC-Adresse des Ziels", e[5]);
    if (s->v6_echo && dst[0] == 0xFFu) { s->frames_out++; (void)s->send(s->ctx, e, len, 1u); }
    if (next == 0u && n >= 8u) { if (g32(b + 2) != 0x05020000u) bad(s, "MLD: Router Alert", b[2]); next = b[0]; b += 8; n -= 8u; if (next != 58u || (b[0] != 131u && b[0] != 132u)) bad(s, "IPv6: Hop-by-Hop ohne MLD", next); }
    if (fold(sum(sum(next + n, src, 32u), b, n)) != 0u) { bad(s, "IPv6: Pruefsumme", next); return; }
    if (next == 6u) { if (n < 20u || g16(b) != 502u) bad(s, "IPv6: TCP", g16(b)); else mc_in(s, 0u, b, n); return; }
    if (next != 58u || n < 8u) { bad(s, "IPv6: Protokoll", next); return; }
    switch (b[0]) {
    case 129u: s->echoes++; break;
    case 131u: s->mlds++; memcpy(s->mld_group, b + 8, 16u); break;
    case 132u: break;
    case 133u: s->rs++; if (e[21] != 255u) bad(s, "RS: Hop Limit", e[21]); if (!s->ra_silent) net_sim_ra(s, 0); break;
    case 135u:
        if (e[21] != 255u || n < 24u) { bad(s, "NS: Aufbau", n); break; }
        if (anon) { s->dads++; if (!own6(s, b + 8)) bad(s, "NS: fremde Adresse geprueft", b[8]); if (s->v6_dup) na_out(s, b + 8, k_all_nodes); break; }
        s->ns_asks++;
        if (memcmp(b + 8, k_ll_router, 16u) != 0 && b[8 + 15] != 0x99u) break;        /* alle Gegenstellen im selben Netz enden auf 0x99 */
        na_out(s, b + 8, src);
        break;
    case 136u: s->nas++; break;
    default: if (b[0] >= 128u) bad(s, "ICMPv6: Art", b[0]); break;
    }
}

/* --- TCP --- */

static void seg_out(net_sim_t *s, uint32_t from, uint32_t sport, uint32_t to, uint32_t dport, uint32_t seq, uint32_t ack, uint32_t flags, const uint8_t *d, uint32_t n)
{
    uint8_t f[1514];

    memset(f, 0, 54u);
    p16(f + 34, sport);
    p16(f + 36, dport);
    p32(f + 38, seq);
    p32(f + 42, (flags & F_ACK) != 0u ? ack : 0u);
    f[46] = 0x50u;
    f[47] = (uint8_t)flags;
    p16(f + 48, 2000u);
    if (n != 0u) memcpy(f + 54, d, n);
    ip_out(s, from, to, 6u, f, 20u + n, 0);
}
static void tcp_out(net_sim_t *s, uint32_t seq, uint32_t flags, const uint8_t *d, uint32_t n)
{
    seg_out(s, s->c.my_ip, 1883u, s->c.peer_ip, s->c.peer_port, seq, s->c.rcv, flags, d, n);
}
static void tcp_push(net_sim_t *s)              /* alles ab snd_una (erneut) senden */
{
    uint32_t at = 0, n, seg = s->split != 0u ? s->split : 536u;

    if (s->dead) return;
    if (s->c.st == 1) { tcp_out(s, s->c.snd_una, F_SYN | F_ACK, NULL, 0u); s->c.snd_nxt = s->c.snd_una + 1u; }
    else {
        for (; at < s->c.out_n; at += n) {
            n = s->c.out_n - at < seg ? s->c.out_n - at : seg;
            tcp_out(s, s->c.snd_una + at, F_ACK | F_PSH, s->c.out + at, n);
        }
        if (s->c.fin != 0) { tcp_out(s, s->c.snd_una + at, F_ACK | F_FIN, NULL, 0u); s->c.fin = 2; at++; }
        s->c.snd_nxt = s->c.snd_una + at;
    }
    s->c.t_tx = s->now;
}
static void gone(net_sim_t *s)                  /* Verbindung zu Ende: ohne DISCONNECT gilt der letzte Wille */
{
    if (s->c.mqtt) s->wills++;
    s->c.mqtt = s->online = 0;
    s->c.st = 0;
}
static void reply(net_sim_t *s, const uint8_t *d, uint32_t n)
{
    if (s->c.st != 2 || s->c.fin != 0) return;
    if (s->c.out_n + n > NS_BUF) { bad(s, "Simulator: Sendepuffer voll", n); return; }
    memcpy(s->c.out + s->c.out_n, d, n);
    s->c.out_n += n;
    tcp_push(s);
}
void net_sim_close(net_sim_t *s) { if (s->c.st == 2) { s->c.fin = 1; tcp_push(s); } }
void net_sim_raw(net_sim_t *s, const uint8_t *mqtt, uint32_t len) { s->raw = 1; reply(s, mqtt, len); }

/* --- MQTT --- */

static const uint8_t *field(net_sim_t *s, const uint8_t **p, const uint8_t *end, uint32_t *n)
{
    const uint8_t *d;

    if (end - *p < 2 || (uint32_t)(end - *p) < 2u + g16(*p)) { bad(s, "MQTT: Feld reicht ueber das Ende", 0u); *n = 0u; *p = end; return end; }
    *n = g16(*p);
    d = *p + 2;
    *p = d + *n;
    return d;
}
static int is(const uint8_t *d, uint32_t n, const char *t) { return t != NULL && n == strlen(t) && memcmp(d, t, n) == 0; }

static void mqtt_connect(net_sim_t *s, const uint8_t *p, const uint8_t *end)
{
    const uint8_t *d;
    uint32_t       n, flags;
    uint8_t        a[4] = { 0x20, 2, 0, 0 };
    int            ok = 1;

    s->connects++;
    if (s->c.mqtt) bad(s, "MQTT: zweites CONNECT", 0u);
    if (end - p < 10 || memcmp(p, "\0\4MQTT\4", 7u) != 0) { bad(s, "MQTT: CONNECT-Kopf", 0u); return; }
    flags = p[7];
    if ((flags & 0x3Fu) != 0x2Eu) bad(s, "MQTT: Will QoS 1 retained und Clean Session erwartet", flags);
    if (g16(p + 8) == 0u) bad(s, "MQTT: ohne Keep-Alive", 0u);
    p += 10;
    d = field(s, &p, end, &n);
    if (!is(d, n, s->client_id)) bad(s, "MQTT: Client-Kennung", n);
    d = field(s, &p, end, &n);
    (void)snprintf(s->will_topic, sizeof s->will_topic, "%.*s", (int)n, (const char *)d);
    d = field(s, &p, end, &n);
    (void)snprintf(s->will_msg, sizeof s->will_msg, "%.*s", (int)n, (const char *)d);
    if ((flags & 0x80u) != 0u) { d = field(s, &p, end, &n); ok = is(d, n, s->user); } else ok = s->user == NULL;
    if ((flags & 0x40u) != 0u) { d = field(s, &p, end, &n); ok = ok && is(d, n, s->pass); } else ok = ok && s->pass == NULL;
    if (p != end) bad(s, "MQTT: Rest hinter CONNECT", (uint32_t)(end - p));
    if (s->connack_silent) return;
    a[3] = s->connack != 0u ? s->connack : ok ? 0u : 5u;
    reply(s, a, 4u);
    if (a[3] != 0u) { s->rejects++; net_sim_close(s); return; }
    s->c.mqtt = s->online = 1;
}
static void mqtt_publish(net_sim_t *s, uint32_t head, const uint8_t *p, const uint8_t *end)
{
    const uint8_t *d;
    uint32_t       n, id = 0, k = s->pubs % NS_MSGS;
    uint8_t        a[4] = { 0x40, 2, 0, 0 };

    d = field(s, &p, end, &n);
    if (n == 0u || n > 64u || memchr(d, 0, n) != NULL) { bad(s, "MQTT: Topic", n); return; }
    memset(&s->msg[k], 0, sizeof s->msg[k]);
    memcpy(s->msg[k].topic, d, n);
    s->msg[k].qos = (uint8_t)(head >> 1 & 3u);
    s->msg[k].retain = (uint8_t)(head & 1u);
    if ((head & 8u) != 0u) s->dups++;
    if (s->msg[k].qos != 0u) {
        if (end - p < 2 || g16(p) == 0u) { bad(s, "MQTT: Kennung fehlt", 0u); return; }
        id = g16(p);
        p += 2;
    }
    n = (uint32_t)(end - p);
    if (n > 384u) { bad(s, "MQTT: Nachricht zu lang", n); return; }
    memcpy(s->msg[k].data, p, n);
    s->msg[k].len = n;
    s->pubs++;
    if (s->msg[k].qos == 1u && !s->no_puback) { p16(a + 2, id); reply(s, a, 4u); }
}
static void mqtt_subscribe(net_sim_t *s, uint32_t head, const uint8_t *p, const uint8_t *end)
{
    const uint8_t *d;
    uint32_t       n, id;
    int            no;
    uint8_t        a[5] = { 0x90, 3, 0, 0, 0 };

    if ((head & 15u) != 2u || end - p < 6 || g16(p) == 0u) { bad(s, "MQTT: SUBSCRIBE-Kopf", head); return; }
    id = g16(p);
    p += 2;
    d = field(s, &p, end, &n);
    if (n == 0u || n > 64u || end - p != 1 || p[0] > 2u) { bad(s, "MQTT: Abo", n); return; }
    s->subs++;
    if (s->sub_silent) return;
    no = s->sub_refuse == 1 || (s->sub_refuse == 2 && s->filter[0] != '\0');
    if (!no) { char *f = s->filter[0] == '\0' ? s->filter : s->filter2[0] == '\0' ? s->filter2 : s->filter3; memcpy(f, d, n); f[n] = '\0'; }
    p16(a + 2, id);
    a[4] = no ? 0x80u : p[0];
    reply(s, a, 5u);
}
static int matches(const char *f, const char *t)            /* nur '+' */
{
    for (; *f != '\0'; f++) {
        if (*f == '+') { while (*t != '\0' && *t != '/') t++; }
        else if (*f != *t++) return 0;
    }
    return *t == '\0';
}
int net_sim_publish(net_sim_t *s, const char *topic, const void *data, uint32_t len, int qos, int retain)
{
    uint8_t  b[600];
    uint32_t t = (uint32_t)strlen(topic), rest = 2u + t + (qos ? 2u : 0u) + len, n = 0;

    if (!s->online || !((s->filter[0] != '\0' && matches(s->filter, topic)) || (s->filter2[0] != '\0' && matches(s->filter2, topic)) || (s->filter3[0] != '\0' && matches(s->filter3, topic))) || rest > 500u) return 0;
    b[n++] = (uint8_t)(0x30 | qos << 1 | retain);
    if (rest > 127u) { b[n++] = (uint8_t)(rest % 128u | 0x80u); b[n++] = (uint8_t)(rest / 128u); } else b[n++] = (uint8_t)rest;
    p16(b + n, t); n += 2u;
    memcpy(b + n, topic, t); n += t;
    if (qos) { p16(b + n, ++s->pub_id == 0u ? ++s->pub_id : s->pub_id); n += 2u; }
    if (len != 0u) memcpy(b + n, data, len);
    reply(s, b, n + len);
    return 1;
}
static void mqtt_in(net_sim_t *s)
{
    static const uint8_t pong[2] = { 0xD0, 0 };
    uint32_t len, h, k;

    while (s->c.in_n >= 2u && s->c.st == 2) {
        for (len = 0, h = 1u, k = 0; ; k++) {
            if (k == 4u) { bad(s, "MQTT: Laengenfeld", 0u); s->c.in_n = 0u; return; }
            if (h >= s->c.in_n) return;
            len |= (uint32_t)(s->c.in[h] & 0x7Fu) << 7u * k;
            if ((s->c.in[h++] & 0x80u) == 0u) break;
        }
        if (h + len > NS_BUF) { bad(s, "MQTT: Paket zu lang", len); s->c.in_n = 0u; return; }
        if (h + len > s->c.in_n) return;
        switch (s->c.in[0] >> 4) {
        case 1:  mqtt_connect(s, s->c.in + h, s->c.in + h + len); break;
        case 3:  if (!s->c.mqtt) bad(s, "MQTT: PUBLISH ohne Verbindung", 0u); else mqtt_publish(s, s->c.in[0], s->c.in + h, s->c.in + h + len); break;
        case 8:  if (!s->c.mqtt) bad(s, "MQTT: SUBSCRIBE ohne Verbindung", 0u); else mqtt_subscribe(s, s->c.in[0], s->c.in + h, s->c.in + h + len); break;
        case 12: s->pings++; reply(s, pong, 2u); break;
        case 14: s->discs++; s->c.mqtt = s->online = 0; break;
        case 4:  if (len == 2u && g16(s->c.in + h) != 0u && g16(s->c.in + h) <= s->pub_id) { s->pubacks++; break; }
                 /* FALLTHROUGH */
        case 5: case 6: case 7: if (s->raw) break;      /* sonst hat niemand etwas zu bestaetigen */
                 /* FALLTHROUGH */
        default: bad(s, "MQTT: unerwartetes Paket", s->c.in[0]); break;
        }
        s->c.in_n -= h + len;
        memmove(s->c.in, s->c.in + h + len, s->c.in_n);
    }
}

/* --- Gegenstellen auf Port 502 --- */

static void mc_out(net_sim_t *s, ns_client_t *c, uint32_t seq, uint32_t flags, const uint8_t *d, uint32_t n)
{
    uint8_t f[1514];

    if (!c->v6) { seg_out(s, c->ip, c->port, NS_DEV, 502u, seq, c->rcv, flags, d, n); return; }
    memset(f, 0, 74u);
    p16(f + 54, c->port); p16(f + 56, 502u); p32(f + 58, seq); p32(f + 62, (flags & F_ACK) != 0u ? c->rcv : 0u);
    f[66] = 0x50u; f[67] = (uint8_t)flags; p16(f + 68, 2000u);
    if (n != 0u) memcpy(f + 74, d, n);
    ip6_out(s, c->a6, c->d6, 6u, 64u, f, 20u + n, 16u, 0, c->ext);
}
static void mc_push(net_sim_t *s, ns_client_t *c, uint32_t at)
{
    uint32_t n, seg = s->mc_split != 0u ? s->mc_split : 536u;

    if (c->mute) return;
    if (c->st == 1) { mc_out(s, c, c->snd_una, F_SYN, NULL, 0u); }
    else if (c->st == 2 || c->st == 3) {
        for (; at < c->out_n; at += n) {
            n = c->out_n - at < seg ? c->out_n - at : seg;
            mc_out(s, c, c->snd_una + at, F_ACK | F_PSH, c->out + at, n);
        }
        c->sent = c->out_n;
        if (c->st == 3) mc_out(s, c, c->snd_una + c->out_n, F_ACK | F_FIN, NULL, 0u);
    }
    c->t_tx = s->now;
}
void net_sim_mc_open(net_sim_t *s, uint32_t i, uint32_t ip)
{
    ns_client_t *c = &s->mc[i];

    memset(c, 0, sizeof *c);
    c->st = 1;
    c->ip = ip;
    c->port = (uint16_t)(40000u + ++s->mc_port % 20000u);
    c->snd_una = 0x20000000u + s->now * 1009u + s->mc_port;
    mc_push(s, c, 0u);
}
void net_sim_mc_open6(net_sim_t *s, uint32_t i, const uint8_t *from, const uint8_t *to)
{
    ns_client_t *c = &s->mc[i];
    int          ext = c->ext;                  /* vor dem Oeffnen gesetzt */

    memset(c, 0, sizeof *c);
    c->st = c->v6 = 1;
    c->ext = ext;
    memcpy(c->a6, from, 16u);
    memcpy(c->d6, to, 16u);
    c->port = (uint16_t)(40000u + ++s->mc_port % 20000u);
    c->snd_una = 0x20000000u + s->now * 1009u + s->mc_port;
    mc_push(s, c, 0u);
}
void net_sim_mc_send(net_sim_t *s, uint32_t i, const uint8_t *d, uint32_t n)
{
    ns_client_t *c = &s->mc[i];

    if (c->st != 1 && c->st != 2) return;
    if (c->out_n + n > NS_MC_BUF) { bad(s, "Simulator: Sendepuffer der Gegenstelle voll", n); return; }
    memcpy(c->out + c->out_n, d, n);
    c->out_n += n;
    if (c->st == 2) mc_push(s, c, c->sent);
}
void net_sim_mc_fin(net_sim_t *s, uint32_t i) { ns_client_t *c = &s->mc[i]; if (c->st == 2) { c->st = 3; mc_push(s, c, c->sent); } }
void net_sim_mc_rst(net_sim_t *s, uint32_t i) { ns_client_t *c = &s->mc[i]; if (c->st == 2) { mc_out(s, c, c->snd_una + c->out_n, F_RST | F_ACK, NULL, 0u); c->st = 0; } }

static void mc_in(net_sim_t *s, uint32_t dst, const uint8_t *t, uint32_t n)
{
    uint32_t     seq = g32(t + 4), ack = g32(t + 8), flags = t[13], off = (uint32_t)(t[12] >> 4) * 4u, len = n - off, acked, i;
    ns_client_t *c = NULL;

    for (i = 0; i < NS_MC; i++) if (s->mc[i].st != 0 && s->mc[i].ip == dst && s->mc[i].v6 == (dst == 0u) && s->mc[i].port == g16(t + 2)) c = &s->mc[i];
    if (c == NULL) {
        if ((flags & F_RST) == 0u && dst != 0u) seg_out(s, dst, g16(t + 2), NS_DEV, 502u, ack, seq + len + ((flags & F_FIN) != 0u), F_RST | F_ACK, NULL, 0u);
        return;
    }
    if (c->mute || c->st == 9) return;
    if ((flags & F_RST) != 0u) { if (c->st == 1 || seq == c->rcv || c->no_ack) c->st = 9; return; }
    if (c->st == 1) {
        if ((flags & (F_SYN | F_ACK)) != (F_SYN | F_ACK) || ack != c->snd_una + 1u) { bad(s, "TCP 502: Antwort auf SYN", flags); return; }
        c->rcv = seq + 1u; c->snd_una++; c->st = 2; c->tries = 0u;
        mc_out(s, c, c->snd_una, F_ACK, NULL, 0u);
        mc_push(s, c, 0u);
        return;
    }
    if (c->no_ack) return;
    if ((flags & F_SYN) != 0u) { mc_out(s, c, c->snd_una + c->sent, F_ACK, NULL, 0u); return; }      /* SYN|ACK wiederholt */
    acked = ack - c->snd_una;
    if (acked != 0u && acked <= c->sent + (c->st == 3)) {
        if (acked > c->out_n) acked = c->out_n;
        c->out_n -= acked; c->sent -= acked; c->snd_una += acked;
        memmove(c->out, c->out + acked, c->out_n);
        c->tries = 0u; c->t_tx = s->now;
        if (c->st == 3 && ack == c->snd_una + 1u) { c->st = 4; c->snd_una++; }
    }
    if (len != 0u || (flags & F_FIN) != 0u) {
        if (seq == c->rcv) {
            if (c->in_n + len > NS_MC_BUF) { bad(s, "Simulator: Empfangspuffer der Gegenstelle voll", len); return; }
            memcpy(c->in + c->in_n, t + off, len);
            c->in_n += len;
            c->rcv += len + ((flags & F_FIN) != 0u);
            if ((flags & F_FIN) != 0u) c->fin = 1;
        }
        mc_out(s, c, c->snd_una + c->sent, F_ACK, NULL, 0u);
    }
}

static void tcp_in(net_sim_t *s, uint32_t src, uint32_t dst, const uint8_t *t, uint32_t n)
{
    uint32_t seq, ack, flags, off, len, acked;

    if (n < 20u || (off = (uint32_t)(t[12] >> 4) * 4u) < 20u || off > n) { bad(s, "TCP: Kopf", n); return; }
    if (fold(sum(sum(6u + n, t - 8, 8u), t, n)) != 0u) { bad(s, "TCP: Pruefsumme", 0u); return; }
    seq = g32(t + 4);
    ack = g32(t + 8);
    flags = t[13];
    len = n - off;
    if (g16(t) == 502u) { mc_in(s, dst, t, n); return; }
    if (g16(t + 2) != 1883u || (dst != NS_BROKER && dst != NS_OTHER)) { bad(s, "TCP: fremdes Ziel", g16(t + 2)); return; }
    if (s->tcp_silent || s->dead) return;
    if ((flags & F_SYN) != 0u) {
        s->syns++;
        if (s->c.st != 1 || s->c.peer_port != g16(t)) {
            if (s->c.st != 0) gone(s);          /* Geraet hat neu angefangen */
            memset(&s->c, 0, sizeof s->c);
            s->filter[0] = s->filter2[0] = s->filter3[0] = '\0';
            s->c.snd_una = 0x10000000u + s->now * 977u;
        }
        s->c.peer_ip = src;
        s->c.my_ip = dst;
        s->c.peer_port = (uint16_t)g16(t);
        s->c.rcv = seq + 1u;
        if (s->tcp_reset) { tcp_out(s, 0u, F_RST | F_ACK, NULL, 0u); s->c.st = 0; return; }
        s->c.st = 1;
        tcp_push(s);
        return;
    }
    if (s->c.st == 0 || g16(t) != s->c.peer_port || src != s->c.peer_ip) {
        if ((flags & F_RST) == 0u) {            /* unbekannte Verbindung: abweisen, ohne den Zustand zu veraendern */
            uint16_t port = s->c.peer_port;
            uint32_t rcv = s->c.rcv, ip = s->c.peer_ip, my = s->c.my_ip;
            s->c.peer_port = (uint16_t)g16(t); s->c.rcv = seq + len; s->c.peer_ip = src; s->c.my_ip = dst;
            tcp_out(s, ack, F_RST | F_ACK, NULL, 0u);
            s->c.peer_port = port; s->c.rcv = rcv; s->c.peer_ip = ip; s->c.my_ip = my;
        }
        return;
    }
    if ((flags & F_RST) != 0u) { if (seq == s->c.rcv) gone(s); return; }
    if ((flags & F_ACK) == 0u) { bad(s, "TCP: ohne ACK", flags); return; }
    acked = ack - s->c.snd_una;
    if (acked != 0u && acked <= s->c.snd_nxt - s->c.snd_una) {
        if (s->c.st == 1) { s->c.st = 2; s->c.snd_una++; acked--; }
        if (acked > s->c.out_n) { s->c.snd_una += s->c.out_n + 1u; s->c.out_n = 0u; s->c.st = s->c.fin == 2 ? 3 : s->c.st; }      /* FIN bestaetigt */
        else { s->c.out_n -= acked; memmove(s->c.out, s->c.out + acked, s->c.out_n); s->c.snd_una += acked; }
        s->c.tries = 0u;
        s->c.t_tx = s->now;
    }
    if (s->c.st == 1) return;
    if (len != 0u || (flags & F_FIN) != 0u) {
        if (seq == s->c.rcv) {
            if (s->c.in_n + len > NS_BUF) { bad(s, "Simulator: Empfangspuffer voll", len); return; }
            memcpy(s->c.in + s->c.in_n, t + off, len);
            s->c.in_n += len;
            s->c.rcv += len + ((flags & F_FIN) != 0u);
        } else if ((int32_t)(seq - s->c.rcv) > 0 && s->loss == 0u && s->dup == 0u) {
            bad(s, "TCP: Luecke ohne Verlust", seq - s->c.rcv);
        }
        tcp_out(s, s->c.snd_nxt, F_ACK, NULL, 0u);
        mqtt_in(s);
        if ((flags & F_FIN) != 0u && seq + len + 1u == s->c.rcv) {
            if (s->c.st == 2 && s->c.fin == 0) tcp_out(s, s->c.snd_una + s->c.out_n, F_ACK | F_FIN, NULL, 0u);
            gone(s);
        }
    }
}

/* --- UDP: DHCP und DNS --- */

static void dhcp_in(net_sim_t *s, const uint8_t *d, uint32_t n)
{
    uint8_t  f[34 + 8 + 300];
    uint8_t *b = f + 42, *o;
    uint32_t type = 0, i, req = 0, src_ok = 0;

    if (n < 240u || d[0] != 1u || g32(d + 236) != 0x63825363u || memcmp(d + 28, s->mac, 6u) != 0) { bad(s, "DHCP: Anfrage", n); return; }
    for (i = 240u; i + 1u < n && d[i] != 255u; i += d[i] == 0u ? 1u : 2u + d[i + 1u]) {
        if (d[i] == 53u) type = d[i + 2u];
        if (d[i] == 50u && i + 6u <= n) req = g32(d + i + 2u);
        if (d[i] == 12u) bad(s, "DHCP: Geraetename wird verraten", d[i + 1u]);
    }
    src_ok = g32(d + 12);
    if (type == 7u || s->dhcp_silent) return;
    if (type != 1u && type != 3u) { bad(s, "DHCP: Art", type); return; }
    if (type == 3u && !s->dhcp_nak && (req != 0u ? req : src_ok) != NS_DEV) { bad(s, "DHCP: falsche Adresse verlangt", req); return; }
    memset(f, 0, sizeof f);
    b[0] = 2u; b[1] = 1u; b[2] = 6u;
    memcpy(b + 4, d + 4, 4u);
    if (!(type == 3u && s->dhcp_nak)) p32(b + 16, NS_DEV);
    memcpy(b + 28, s->mac, 6u);
    p32(b + 236, 0x63825363u);
    o = b + 240;
    *o++ = 53u; *o++ = 1u; *o++ = type == 1u ? 2u : s->dhcp_nak ? 6u : 5u;
    *o++ = 54u; *o++ = 4u; p32(o, NS_ROUTER); o += 4;
    if (!(type == 3u && s->dhcp_nak)) {
        *o++ = 51u; *o++ = 4u; p32(o, s->lease_s); o += 4;
        *o++ = 1u;  *o++ = 4u; p32(o, 0xFFFFFF00u); o += 4;
        *o++ = 3u;  *o++ = 4u; p32(o, NS_ROUTER); o += 4;
        *o++ = 6u;  *o++ = 4u; p32(o, NS_ROUTER); o += 4;
        if (type == 3u) { s->dhcp_acks++; s->lease_ip = NS_DEV; }
    }
    *o = 255u;
    p16(f + 34, 67u); p16(f + 36, 68u); p16(f + 38, 308u);
    ip_out(s, NS_ROUTER, NS_DEV, 17u, f, 308u, 0);
}
static void dns_in(net_sim_t *s, uint32_t src, const uint8_t *u, uint32_t n)
{
    static const uint8_t q[] = "\6broker\7example\0\0\1\0";        /* samt Nullbyte am Ende: Klasse 1 folgt unten */
    uint8_t  f[34 + 8 + 80];
    uint8_t *b = f + 42;
    uint32_t ql = 20u;
    int      other = n == 12u + ql && memcmp(u + 21, "ersatz", 6u) == 0;        /* ersatz.example: andere Adresse */

    s->dns_asks++;
    if (n != 12u + ql || g16(u + 12) != 1u || u[20] != 6u || (!other && memcmp(u + 21, q + 1, 6u) != 0) || memcmp(u + 27, q + 7, 11u) != 0 || g16(u + 38) != 1u) { bad(s, "DNS: Anfrage", n); return; }
    if (s->dns_silent) return;
    memset(f, 0, sizeof f);
    memcpy(b, u + 8, 12u + ql);
    p16(b + 2, s->dns_fail ? 0x8183u : 0x8180u);
    if (!s->dns_fail) {
        p16(b + 6, 1u);
        p16(b + 12 + ql, 0xC00Cu); p16(b + 14 + ql, 1u); p16(b + 16 + ql, 1u); p32(b + 18 + ql, 5u); p16(b + 22 + ql, 4u);
        p32(b + 24 + ql, other ? NS_OTHER : s->dns_addr);
    }
    n = 8u + 12u + ql + (s->dns_fail ? 0u : 16u);
    p16(f + 34, 53u); p16(f + 36, g16(u)); p16(f + 38, n);
    ip_out(s, NS_ROUTER, src, 17u, f, n, 0);
}

/* --- Eingang --- */

static void arp_in(net_sim_t *s, const uint8_t *e, uint32_t len)
{
    uint8_t  f[42];
    uint32_t who;

    if (len < 42u || g32(e + 14) != 0x00010800u || g32(e + 18) >> 16 != 0x0604u) { bad(s, "ARP: Aufbau", len); return; }
    if (memcmp(e + 22, s->mac, 6u) != 0) bad(s, "ARP: fremde MAC-Adresse", 0u);
    if (g16(e + 20) != 1u) return;
    who = g32(e + 38);
    if (who == g32(e + 28)) return;             /* Bekanntgabe der eigenen Adresse */
    s->arp_asks++;
    if (who != NS_ROUTER && who != NS_BROKER && who != NS_OTHER) { bad(s, "ARP: Frage nach fremder Adresse", who); return; }
    if (s->arp_silent) return;
    memcpy(f, s->mac, 6u);
    memcpy(f + 6, who == NS_ROUTER ? k_router_mac : k_broker_mac, 6u);
    memcpy(f + 12, e + 12, 8u);
    p16(f + 20, 2u);
    memcpy(f + 22, f + 6, 6u);
    p32(f + 28, who);
    memcpy(f + 32, e + 22, 10u);
    out(s, f, 42u);
}
void net_sim_eth(void *ctx, const uint8_t *e, uint32_t len)
{
    net_sim_t     *s = ctx;
    const uint8_t *u = e + 34;
    uint32_t       tot, src, dst, n;

    s->frames_in++;
    if (len < 14u || memcmp(e + 6, s->mac, 6u) != 0) { bad(s, "Absenderadresse", len); return; }
    if (s->loss != 0u && chance(s) < s->loss) return;
    if (g16(e + 12) == 0x0806u) { arp_in(s, e, len); return; }
    if (g16(e + 12) == 0x86DDu) { v6_in(s, e, len); return; }
    if (g16(e + 12) != 0x0800u || len < 34u || e[14] != 0x45u) { bad(s, "weder ARP noch IPv4", g16(e + 12)); return; }
    tot = g16(e + 16);
    if (tot < 20u || tot + 14u > len || fold(sum(0u, e + 14, 20u)) != 0u) { bad(s, "IPv4-Kopf", tot); return; }
    if ((g16(e + 20) & 0x3FFFu) != 0u) bad(s, "IPv4: zerlegt", g16(e + 20));
    src = g32(e + 26);
    dst = g32(e + 30);
    n = tot - 20u;
    if (e[23] == 17u) {
        if (n < 8u || g16(u + 4) != n || (g16(u + 6) != 0u && fold(sum(sum(17u + n, e + 26, 8u), u, n)) != 0u)) { bad(s, "UDP: Kopf oder Pruefsumme", n); return; }
        if (g16(u + 2) == 67u) { dhcp_in(s, u + 8, n - 8u); return; }
        if (src != NS_DEV) bad(s, "IPv4: Absender", src);
        if (g16(u + 2) == 53u && dst == NS_ROUTER) { dns_in(s, src, u, n - 8u); return; }
        bad(s, "UDP: fremdes Ziel", g16(u + 2));
        return;
    }
    if (src != NS_DEV) bad(s, "IPv4: Absender", src);
    if (e[23] == 1u) return;                    /* Antworten auf Ping und "Port unerreichbar" */
    if (e[23] != 6u) { bad(s, "IPv4: Protokoll", e[23]); return; }
    tcp_in(s, src, dst, u, n);
}

void net_sim_time(net_sim_t *s, uint32_t now_ms)
{
    uint32_t i;

    if (s->seed != 0u) { s->rnd = s->seed * 0x9E3779B1u | 1u; s->seed = 0u; }
    s->now = now_ms;
    for (i = 0; i < NS_MC; i++) {
        ns_client_t *c = &s->mc[i];
        if ((c->st == 1 || c->st == 3 || (c->st == 2 && c->out_n != 0u)) && !c->no_ack && s->now - c->t_tx >= RTO) {
            if (++c->tries > 10u) c->st = 0; else mc_push(s, c, 0u);
        }
    }
    if ((s->c.st == 1 || (s->c.st == 2 && (s->c.out_n != 0u || s->c.fin != 0))) && s->now - s->c.t_tx >= RTO && !s->dead) {
        if (++s->c.tries > 10u) { gone(s); return; }
        tcp_push(s);
    }
    if (s->c.st == 3) gone(s);
}

const uint8_t *net_sim_last(const net_sim_t *s, const char *topic, uint32_t *len, uint8_t *retain, uint8_t *qos)
{
    uint32_t i, k;

    for (i = 0; i < NS_MSGS && i < s->pubs; i++) {
        k = (s->pubs - 1u - i) % NS_MSGS;
        if (strcmp(s->msg[k].topic, topic) != 0) continue;
        if (len != NULL) *len = s->msg[k].len;
        if (retain != NULL) *retain = s->msg[k].retain;
        if (qos != NULL) *qos = s->msg[k].qos;
        return s->msg[k].data;
    }
    return NULL;
}
