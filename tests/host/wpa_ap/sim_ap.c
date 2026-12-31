#include "sim_ap.h"
#include <string.h>

#define RETRY_MS 1000u
#define TRIES    4u

static void out(sim_ap_t *a, const ap_frame_t *f, uint32_t delay) { (void)chip_sim_eth(a->s, f->f, f->len, delay); }

static void m1(sim_ap_t *a, uint32_t delay)
{
    ap_frame_t f;
    ap_m1(&a->ap, &f); a->sent_m1++; a->st = 2; a->t = a->s->now + delay;
    if (a->lose_m1 != 0u) a->lose_m1--; else out(a, &f, delay);
}
static void keep(sim_ap_t *a)                                   /* merken, was der Router ausgibt */
{
    memcpy(a->was[a->was_n % 8u].k, a->ap.gtk, 16); a->was[a->was_n % 8u].index = a->ap.gtk_index; memcpy(a->was[a->was_n++ % 8u].rsc, a->ap.rsc, 6);
}
static void m3(sim_ap_t *a)
{
    ap_frame_t f;
    keep(a); memcpy(a->was_tk[a->was_tk_n++ % 8u], a->ap.ptk + 32, 16);
    ap_m3(&a->ap, &f);
    if (a->tkip) f.f[113 + 7] = 2;
    ap_seal(&a->ap, &f); a->sent_m3++; a->st = 4; a->t = a->s->now;
    if (a->lose_m3 != 0u) a->lose_m3--; else out(a, &f, 3u);
}
static void g1(sim_ap_t *a)
{
    ap_frame_t f;
    keep(a);
    ap_g1(&a->ap, &f); ap_seal(&a->ap, &f); a->st = 5; a->t = a->s->now;
    out(a, &f, 3u);
}
static void assoc(void *ctx)
{
    sim_ap_t *a = ctx;
    uint8_t   pmk[32];
    if (strcmp(a->psk, a->s->ap_psk) != 0) {                    /* PMK nur einmal rechnen */
        ap_init(&a->ap, a->s->ap_ssid, a->s->ap_psk, a->s->bssid, a->s->mac);
        strncpy(a->psk, a->s->ap_psk, sizeof a->psk - 1u); memcpy(a->pmk, a->ap.pmk, 32);
    }
    memcpy(pmk, a->pmk, 32); ap_init(&a->ap, "x", "12345678", a->s->bssid, a->s->mac); memcpy(a->ap.pmk, pmk, 32);
    a->nonce++; memcpy(a->ap.anonce, &a->nonce, 4); memcpy(a->ap.gtk, &a->nonce, 4);
    a->assocs++; a->tries = 1; a->have_tk = a->have_gtk = 0; a->t_group = a->t_again = a->s->now;
    m1(a, a->early_m1 ? 150u : 203u);
}
static void eapol(void *ctx, const uint8_t *eth, uint32_t len)
{
    sim_ap_t *a = ctx;
    uint32_t  info = len > 20u ? (uint32_t)eth[19] << 8 | eth[20] : 0u;
    a->seen_m4 += info == 0x030Au;
    if (info == 0x010Au && a->lose_m2 != 0u) { a->lose_m2--; return; }
    if (info == 0x030Au && a->lose_m4 != 0u) { a->lose_m4--; return; }
    switch (ap_rx(&a->ap, eth, len)) {
    case 2: if (a->st == 2 && !a->stop_after_m2) { a->tries = 1; m3(a); } break;
    case 4: if (a->st == 4) { a->st = 9; } break;
    case 5: if (a->st == 5) { a->st = 9; } break;
    default: break;
    }
}
static uint32_t le(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int zero(const uint8_t *p, uint32_t n) { while (n--) if (*p++ != 0u) return 0; return 1; }
static int key(void *ctx, const uint8_t *k)
{
    sim_ap_t *a = ctx;
    uint32_t  i;
    /* gemeinsam: 16 Byte, AES-CCM, sonst alles 0 */
    if (le(k + 4) != 16u || !zero(k + 24, 88) || le(k + 112) != 4u || !zero(k + 120, 12) || !zero(k + 136, 4) || !zero(k + 146, 10) || !zero(k + 162, 2)) return -1;
    if (le(k + 116) == 0u) {
        if (le(k) != 0u || le(k + 132) != 0u || !zero(k + 140, 6) || memcmp(k + 156, a->s->bssid, 6) != 0) return -1;
        for (i = 0; i < 8u && memcmp(k + 8, a->was_tk[i], 16) != 0; i++) { }
        if (i == 8u) return -1;
        a->old_sets += memcmp(k + 8, a->ap.ptk + 32, 16) != 0;
        a->key_before_m4 += a->seen_m4 <= a->ptk_sets;
        if (a->have_tk && memcmp(a->tk, k + 8, 16) == 0) a->reinstalls++;
        memcpy(a->tk, k + 8, 16); a->have_tk = 1; a->ptk_sets++; a->s->keyed |= 1;
        return 0;
    }
    if (le(k + 116) != 2u || le(k + 132) != 1u || !zero(k + 156, 6)) return -1;
    for (i = 0; i < 8u; i++) {
        if (memcmp(k + 8, a->was[i].k, 16) == 0 && le(k) == a->was[i].index && le(k + 140) == le(a->was[i].rsc + 2) && k[144] == a->was[i].rsc[0] && k[145] == a->was[i].rsc[1]) break;
    }
    if (i == 8u) return -1;
    a->old_sets += memcmp(k + 8, a->ap.gtk, 16) != 0;
    if (a->have_gtk && memcmp(a->gtk, k + 8, 16) == 0) a->reinstalls++;
    memcpy(a->gtk, k + 8, 16); a->have_gtk = 1; a->gtk_sets++; a->s->keyed |= 2;
    return 0;
}
static void tick(void *ctx, uint32_t now)
{
    sim_ap_t *a = ctx;
    if (a->st != 9 && a->st != 0) {
        if ((int32_t)(now - a->t) < (int32_t)RETRY_MS) return;
        if (a->tries++ >= TRIES) {                              /* wie hostapd: nach vier Versuchen abmelden */
            a->st = 0; a->deauths++;
            chip_sim_lose(a->s, 6u, 15u);
            return;
        }
        if (a->st == 2) m1(a, 1u); else if (a->st == 4) m3(a); else g1(a);
        return;
    }
    if (a->st == 9 && a->group_ms != 0u && now - a->t_group >= a->group_ms) {
        a->t_group = now; a->tries = 1; a->groups++;
        a->ap.gtk_index = (uint8_t)(3u - a->ap.gtk_index); a->ap.gtk[5]++; a->ap.rsc[0] = (uint8_t)a->groups;
        g1(a);
    } else if (a->st == 9 && a->again_ms != 0u && now - a->t_again >= a->again_ms) {
        a->t_again = now; a->tries = 1; a->nonce++; memcpy(a->ap.anonce, &a->nonce, 4);
        m1(a, 1u);
    }
}

void sim_ap_attach(sim_ap_t *a, chip_sim_t *s)
{
    static const uint8_t bssid[6] = { 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0x01 };
    memset(a, 0, sizeof *a);
    a->s = s;
    memcpy(s->bssid, bssid, 6);
    s->wpa_ctx = a; s->wpa_assoc = assoc; s->wpa_eapol = eapol; s->wpa_key = key; s->wpa_time = tick;
}
