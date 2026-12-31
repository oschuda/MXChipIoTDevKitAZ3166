/*
 * live.c - firmware/drivers/bcm43362/wpa2.c als Teilnehmer an einem echten hostapd (Linux, simulierte Funkkarten mac80211_hwsim).
 *
 * Der Kern macht nur Funk und Verschluesselung (wie auf dem Board der WLAN-Chip), die Anmeldung rechnet allein wpa2.c.
 * nl80211 wird direkt ueber Netlink angesprochen, ohne libnl. Aufruf durch lauf.sh, braucht root.
 *
 *     live <Schnittstelle> <SSID> <Kennwort> <Router-MAC> <MHz> <Sekunden> [m2|m4]     m2/m4: erste solche Nachricht nicht senden
 *
 * Letzte Zeile: "ERGEBNIS verbunden=.. n1=.. n3=.. n5=.. ptk=.. gtk=.. bad=.. err=.. fern=.."  (fern: Trennungen durch den Router)
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <linux/genetlink.h>
#include <linux/if_ether.h>
#include <linux/if_packet.h>
#include <linux/netlink.h>
#include <linux/nl80211.h>
#include <net/if.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "wpa2.h"

#define CCMP 0x000FAC04u
#define PSK  0x000FAC02u

typedef struct { union { struct nlmsghdr h; char b[4096]; }; } msg_t;

static int g_nl, g_ev, g_fam, g_ifi;
static uint32_t g_mlme;

static void die(const char *t) { printf("ABBRUCH %s: %s\n", t, strerror(errno)); exit(2); }

static void put(msg_t *m, int type, const void *d, uint32_t n)
{
    struct nlattr *a = (struct nlattr *)(m->b + NLMSG_ALIGN(m->h.nlmsg_len));
    a->nla_type = (uint16_t)type;
    a->nla_len = (uint16_t)(NLA_HDRLEN + n);
    if (n) memcpy((char *)a + NLA_HDRLEN, d, n);
    m->h.nlmsg_len = NLMSG_ALIGN(m->h.nlmsg_len) + NLA_ALIGN(a->nla_len);
}

static void put32(msg_t *m, int type, uint32_t v) { put(m, type, &v, 4); }

static void begin(msg_t *m, int fam, int cmd)
{
    struct genlmsghdr *g;
    memset(m, 0, sizeof *m);
    m->h.nlmsg_type = (uint16_t)fam;
    m->h.nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
    m->h.nlmsg_len = NLMSG_LENGTH(GENL_HDRLEN);
    g = NLMSG_DATA(&m->h);
    g->cmd = (uint8_t)cmd;
    g->version = 1;
    if (fam != GENL_ID_CTRL) put32(m, NL80211_ATTR_IFINDEX, (uint32_t)g_ifi);
}

/* sendet und wartet auf die Quittung. 0 oder -errno; Nutzantwort (falls vorhanden) in out */
static int talk(msg_t *m, char *out, int *outlen)
{
    static uint32_t seq;
    char buf[16384];
    if (outlen) *outlen = 0;
    m->h.nlmsg_seq = ++seq;
    if (send(g_nl, m->b, m->h.nlmsg_len, 0) < 0) return -errno;
    for (;;) {
        int n = (int)recv(g_nl, buf, sizeof buf, 0);
        struct nlmsghdr *h = (struct nlmsghdr *)buf;
        if (n < 0) return -errno;
        for (; NLMSG_OK(h, n); h = NLMSG_NEXT(h, n)) {
            if (h->nlmsg_seq != seq) continue;
            if (h->nlmsg_type == NLMSG_ERROR) return ((struct nlmsgerr *)NLMSG_DATA(h))->error;
            if (out && h->nlmsg_len <= 8192u) { memcpy(out, h, h->nlmsg_len); *outlen = (int)h->nlmsg_len; }
        }
    }
}

static const struct nlattr *find(const void *p, int len, int type)
{
    const char *c = p;
    while (len >= NLA_HDRLEN) {
        const struct nlattr *a = (const struct nlattr *)c;
        if (a->nla_len < NLA_HDRLEN || a->nla_len > len) return 0;
        if ((a->nla_type & NLA_TYPE_MASK) == type) return a;
        c += NLA_ALIGN(a->nla_len);
        len -= NLA_ALIGN(a->nla_len);
    }
    return 0;
}

static void family(void)
{
    msg_t m;
    char r[8192];
    int n;
    const struct nlattr *a, *g;
    begin(&m, GENL_ID_CTRL, CTRL_CMD_GETFAMILY);
    put(&m, CTRL_ATTR_FAMILY_NAME, "nl80211", 8);
    if (talk(&m, r, &n) != 0 || n == 0) die("nl80211 fehlt");
    n -= (int)NLMSG_LENGTH(GENL_HDRLEN);
    a = find(r + NLMSG_LENGTH(GENL_HDRLEN), n, CTRL_ATTR_FAMILY_ID);
    g = find(r + NLMSG_LENGTH(GENL_HDRLEN), n, CTRL_ATTR_MCAST_GROUPS);
    if (!a || !g) die("nl80211 ohne Kennung");
    g_fam = *(const uint16_t *)((const char *)a + NLA_HDRLEN);
    {
        const char *c = (const char *)g + NLA_HDRLEN;
        int left = g->nla_len - NLA_HDRLEN;
        while (left >= NLA_HDRLEN) {
            const struct nlattr *e = (const struct nlattr *)c;
            const struct nlattr *nm = find(c + NLA_HDRLEN, e->nla_len - NLA_HDRLEN, CTRL_ATTR_MCAST_GRP_NAME);
            const struct nlattr *id = find(c + NLA_HDRLEN, e->nla_len - NLA_HDRLEN, CTRL_ATTR_MCAST_GRP_ID);
            if (nm && id && strcmp((const char *)nm + NLA_HDRLEN, "mlme") == 0) g_mlme = *(const uint32_t *)((const char *)id + NLA_HDRLEN);
            c += NLA_ALIGN(e->nla_len);
            left -= NLA_ALIGN(e->nla_len);
        }
    }
}

static int nlsock(void)
{
    struct sockaddr_nl a = { .nl_family = AF_NETLINK };
    int s = socket(AF_NETLINK, SOCK_RAW, NETLINK_GENERIC);
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) != 0) die("Netlink");
    return s;
}

static int rng(void *c, uint8_t *o, uint32_t n) { (void)c; return getrandom(o, n, 0) == (ssize_t)n ? 0 : -1; }

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

static int do_connect(const char *ssid, const uint8_t ap[6], uint32_t mhz)
{
    msg_t m;
    begin(&m, g_fam, NL80211_CMD_CONNECT);
    put(&m, NL80211_ATTR_SSID, ssid, (uint32_t)strlen(ssid));
    put(&m, NL80211_ATTR_MAC, ap, 6);
    put32(&m, NL80211_ATTR_WIPHY_FREQ, mhz);
    put32(&m, NL80211_ATTR_AUTH_TYPE, NL80211_AUTHTYPE_OPEN_SYSTEM);
    put(&m, NL80211_ATTR_PRIVACY, 0, 0);
    put(&m, NL80211_ATTR_CONTROL_PORT, 0, 0);
    put32(&m, NL80211_ATTR_WPA_VERSIONS, NL80211_WPA_VERSION_2);
    put32(&m, NL80211_ATTR_CIPHER_SUITES_PAIRWISE, CCMP);
    put32(&m, NL80211_ATTR_CIPHER_SUITE_GROUP, CCMP);
    put32(&m, NL80211_ATTR_AKM_SUITES, PSK);
    put(&m, NL80211_ATTR_IE, wpa2_rsn, WPA2_RSN_LEN);
    return talk(&m, 0, 0);
}

static int set_key(const uint8_t *ap, uint8_t idx, const uint8_t key[16], const uint8_t *rsc)
{
    msg_t m;
    begin(&m, g_fam, NL80211_CMD_NEW_KEY);
    if (ap) put(&m, NL80211_ATTR_MAC, ap, 6);
    put(&m, NL80211_ATTR_KEY_DATA, key, 16);
    put32(&m, NL80211_ATTR_KEY_CIPHER, CCMP);
    put(&m, NL80211_ATTR_KEY_IDX, &idx, 1);
    if (rsc) put(&m, NL80211_ATTR_KEY_SEQ, rsc, 6);
    return talk(&m, 0, 0);
}

static int authorize(const uint8_t ap[6])
{
    msg_t m;
    struct nl80211_sta_flag_update f = { .mask = 1u << NL80211_STA_FLAG_AUTHORIZED, .set = 1u << NL80211_STA_FLAG_AUTHORIZED };
    begin(&m, g_fam, NL80211_CMD_SET_STATION);
    put(&m, NL80211_ATTR_MAC, ap, 6);
    put(&m, NL80211_ATTR_STA_FLAGS2, &f, sizeof f);
    return talk(&m, 0, 0);
}

int main(int c, char **v)
{
    static wpa2_t w;
    uint8_t ap[6], me[6], out[WPA2_TX_MAX], rx[2048];
    struct ifreq ir;
    struct sockaddr_ll ll = { .sll_family = AF_PACKET, .sll_protocol = htons(ETH_P_PAE) };
    int pk, up = 0, ptk = 0, gtk = 0, fern = 0, drop = 0, on = 1, i, r;
    double t0, end, retry;
    uint32_t mhz;

    setvbuf(stdout, 0, _IOLBF, 0);
    if (c < 7 || sscanf(v[4], "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx", ap, ap + 1, ap + 2, ap + 3, ap + 4, ap + 5) != 6) return 2;
    mhz = (uint32_t)atoi(v[5]);
    if (c > 7) drop = v[7][1] - '0';
    g_ifi = (int)if_nametoindex(v[1]);
    if (g_ifi == 0) die("Schnittstelle");
    g_nl = nlsock();
    g_ev = nlsock();
    family();
    if (setsockopt(g_ev, SOL_NETLINK, NETLINK_ADD_MEMBERSHIP, &g_mlme, sizeof g_mlme) != 0) die("Ereignisse");
    (void)on;
    pk = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_PAE));
    ll.sll_ifindex = g_ifi;
    if (pk < 0 || bind(pk, (struct sockaddr *)&ll, sizeof ll) != 0) die("EAPOL");
    memset(&ir, 0, sizeof ir);
    strncpy(ir.ifr_name, v[1], IFNAMSIZ - 1);
    if (ioctl(pk, SIOCGIFHWADDR, &ir) != 0) die("Adresse");
    memcpy(me, ir.ifr_hwaddr.sa_data, 6);

    w.rng = rng;
    wpa2_pmk_begin(&w, v[2], v[3]);
    while (!wpa2_pmk_step(&w, 8)) { }
    t0 = now();
    end = t0 + atof(v[6]);
    wpa2_start(&w, ap, me);
    r = do_connect(v[2], ap, mhz);
    if (r != 0) { errno = -r; die("Verbinden"); }
    retry = 0;
    while (now() < end) {
        struct pollfd p[2] = { { .fd = pk, .events = POLLIN }, { .fd = g_ev, .events = POLLIN } };
        if (retry != 0 && now() > retry) {
            retry = 0;
            wpa2_start(&w, ap, me);
            r = do_connect(v[2], ap, mhz);
            printf("%.3f neuer Versuch (%d)\n", now() - t0, r);
        }
        poll(p, 2, 50);
        if (p[1].revents & POLLIN) {
            char b[16384];
            int n = (int)recv(g_ev, b, sizeof b, 0);
            struct nlmsghdr *h = (struct nlmsghdr *)b;
            for (; n > 0 && NLMSG_OK(h, n); h = NLMSG_NEXT(h, n)) {
                struct genlmsghdr *g = NLMSG_DATA(h);
                int al = (int)h->nlmsg_len - (int)NLMSG_LENGTH(GENL_HDRLEN);
                const struct nlattr *a = find((char *)g + GENL_HDRLEN, al, NL80211_ATTR_IFINDEX);
                if (!a || *(const int *)((const char *)a + NLA_HDRLEN) != g_ifi) continue;
                if (g->cmd == NL80211_CMD_CONNECT) {
                    a = find((char *)g + GENL_HDRLEN, al, NL80211_ATTR_STATUS_CODE);
                    r = a ? *(const uint16_t *)((const char *)a + NLA_HDRLEN) : 0;
                    printf("%.3f angemeldet am Funk, Status %d\n", now() - t0, r);
                    if (r != 0) retry = now() + 0.5;
                } else if (g->cmd == NL80211_CMD_DISCONNECT) {
                    a = find((char *)g + GENL_HDRLEN, al, NL80211_ATTR_REASON_CODE);
                    printf("%.3f getrennt, Grund %d\n", now() - t0, a ? *(const uint16_t *)((const char *)a + NLA_HDRLEN) : -1);
                    fern++;
                    up = 0;
                    wpa2_stop(&w);
                    retry = now() + 0.5;
                }
            }
        }
        if (p[0].revents & POLLIN) {
            uint32_t ol = 0, bits;
            int n = (int)recv(pk, rx, sizeof rx, 0);
            if (n <= 0) continue;
            bits = wpa2_rx(&w, rx, (uint32_t)n, out, &ol);
            printf("%.3f EAPOL %d Byte: Bits %u Antwort %u letzte N%u Grund %u\n", now() - t0, n, bits, ol, w.last, w.err);
            if (bits & WPA2_SEND) {
                if ((drop == 2 && w.last == 1) || (drop == 4 && w.last == 3)) { printf("      Antwort absichtlich nicht gesendet\n"); drop = 0; }
                else if (send(pk, out, ol, 0) != (ssize_t)ol) die("Senden");
            }
            if (bits & (WPA2_SET_PTK | WPA2_SET_GTK)) usleep(20000);     /* wie im Treiber: Antwort erst draussen, dann Schluessel */
            if (bits & WPA2_SET_PTK) {
                r = set_key(ap, 0, w.tk, 0);
                wpa2_tk_done(&w);
                if (r) { errno = -r; die("PTK"); }
                ptk++;
            }
            if (bits & WPA2_SET_GTK) {
                r = set_key(0, w.gtk_index, w.gtk, w.gtk_rsc);
                if (r) { errno = -r; die("GTK"); }
                gtk++;
            }
            if (!up && (bits & WPA2_SET_PTK)) {
                r = authorize(ap);
                if (r) { errno = -r; die("Freigabe"); }
                up = 1;
                printf("%.3f VERBUNDEN\n", now() - t0);
            }
        }
    }
    i = 0;
    (void)i;
    printf("ERGEBNIS verbunden=%d n1=%u n3=%u n5=%u ptk=%d gtk=%d bad=%u err=%u fern=%d\n", up, w.n1, w.n3, w.n5, ptk, gtk, w.bad, w.err, fern);
    return 0;
}
