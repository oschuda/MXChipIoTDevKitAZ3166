/* chip_sim.c - siehe chip_sim.h */
#include "chip_sim.h"
#include <stdio.h>
#include <string.h>

#define FN1_MS   2u
#define ALP_MS   3u                     /* Board-Test: FN1 und ALP schon nach 0,3 ms, hier absichtlich laenger */
#define ALP_OFF_MS 1u                   /* nur mit bus_needs_alp: so lange laeuft der Grundtakt ohne Anforderung nach */
#define HT_MS    4u
#define RUN_MS   240u                   /* Board-Test Schritt C: Funktion 2 nach 240 ms bereit */
#define CREDIT   6u                     /* Board-Test Schritt C: erster Rahmen erlaubt die Nummern 0 bis 5 */
#define INT_READY 0x00800080u           /* Board-Test Schritt C: Meldung 0x80, dazu 0x00800000 (Bedeutung nicht bekannt) */
#define INT_START 0x00800000u           /* Board-Test Schritt D: nach den ersten Anfragen nicht mehr gesetzt, obwohl nichts geloescht wurde */
#define VERSION  "wl0: Aug 12 2020 08:18:58 version 5.90.230.38 FWID 01-0\n"     /* Board-Test Schritt D */

static void bad(chip_sim_t *s, const char *what, uint32_t v)
{
    if (s->violations++ == 0u) {
        (void)snprintf(s->what, sizeof s->what, "%s (0x%lx) bei Zugriff %lu", what,
                       (unsigned long)v, (unsigned long)s->ops);
    }
}

static uint32_t g32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void p32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void b32(uint8_t *p, uint32_t v)
{
    p[3] = (uint8_t)v; p[2] = (uint8_t)(v >> 8); p[1] = (uint8_t)(v >> 16); p[0] = (uint8_t)(v >> 24);
}

/* CCCR nach dem Reset, gelesen am echten Chip (Adresse, Wert), Rest 0 */
static const uint8_t k_cccr[][2] = {
    { 0x00, 0x32 }, { 0x01, 0x02 }, { 0x07, 0x40 }, { 0x08, 0x02 }, { 0x09, 0x70 }, { 0x0A, 0x10 },
    { 0x12, 0x01 }, { 0x13, 0x01 }, { 0xF1, 0x01 }, { 0xF2, 0x04 }
};

void chip_sim_init(chip_sim_t *s)
{
    static const uint8_t mac[6] = { 0x02, 0x00, 0x00, 0x43, 0x36, 0x2A };       /* erfunden, lokal vergeben */

    memset(s, 0, sizeof *s);
    memcpy(s->mac, mac, sizeof mac);
    s->quiet_min = 0xFFFFFFFFu;
}

/* --- Ausgangsrahmen --- */

static uint8_t *q_new(chip_sim_t *s, uint32_t total, uint8_t channel, uint32_t delay)
{
    uint8_t *f;

    if (s->q_n >= SIM_Q || total > SIM_FRAME) {
        bad(s, "Simulator: Warteschlange voll", total);
        return NULL;
    }
    f = s->q[s->q_n].f;
    memset(f, 0, SIM_FRAME);
    s->q[s->q_n].due = s->now + delay;
    s->q[s->q_n].len = total;
    s->q[s->q_n].seen = 0u;
    s->q_n++;
    f[0] = (uint8_t)total;
    f[1] = (uint8_t)(total >> 8);
    f[2] = (uint8_t)~f[0];
    f[3] = (uint8_t)~f[1];
    f[4] = s->out_seq++;
    f[5] = channel;
    f[7] = 12u;
    f[9] = s->credit;
    return f;
}

static void q_pop(chip_sim_t *s)
{
    if (s->q_n != 0u) {
        s->q_n--;
        memmove(&s->q[0], &s->q[1], s->q_n * sizeof s->q[0]);
    }
    s->q_pos = 0u;
}

void chip_sim_raw(chip_sim_t *s, const uint8_t *f, uint32_t len)
{
    uint8_t *q = q_new(s, len, 0u, 0u);

    if (q != NULL) {
        memcpy(q, f, len);
    }
}

static uint8_t *event_data(chip_sim_t *s, uint32_t type, uint32_t status, uint32_t reason, uint16_t flags, uint32_t delay,
                           uint32_t extra)
{
    uint8_t *f;

    if (((s->evmask[type >> 3] >> (type & 7u)) & 1u) == 0u) {
        return NULL;                            /* nicht abonniert */
    }
    f = q_new(s, 12u + 4u + 72u + extra, 1u, delay);
    if (f == NULL) {
        return NULL;
    }
    f += 16;
    f[12] = 0x88; f[13] = 0x6C;
    f[20] = 0x10; f[21] = 0x18;
    f[25] = 1;
    f[26] = (uint8_t)(flags >> 8);
    f[27] = (uint8_t)flags;
    b32(f + 28, type);
    b32(f + 32, status);
    b32(f + 36, reason);
    b32(f + 44, extra);
    return f + 72;
}

static void event_at(chip_sim_t *s, uint32_t type, uint32_t status, uint32_t reason, uint16_t flags, uint32_t delay)
{
    (void)event_data(s, type, status, reason, flags, delay, 0u);
}

static void radio_off(chip_sim_t *s)
{
    if (s->radio && s->ups != 0u && s->now - s->t_radio > s->radio_ms) {
        s->radio_ms = s->now - s->t_radio;
    }
    s->radio = 0;
}

/* Passive Suche. Aufbau der Anfrage und der Ergebnisse nach NuttX, am Chip nicht geprueft. */
static void scan(chip_sim_t *s, const uint8_t *p, uint32_t len)
{
    static const uint8_t any[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    uint32_t dwell, i, at;

    if (len != 74u || g32(p) != 1u || p[4] != 1u || p[5] != 0u || g32(p + 8) != 0u || memcmp(p + 44, any, 6u) != 0 ||
        p[50] != 2u || g32(p + 68) != 0u || p[72] != 0u || p[73] != 0u) {
        bad(s, "Suche mit falschem Aufbau", len);
        return;
    }
    if (p[51] != 1u || s->passive != 1u) {
        bad(s, "Suche ist nicht passiv", p[51]);
    }
    if (!s->radio) {
        bad(s, "Suche bei ausgeschaltetem Funk", 0u);
    }
    s->scans++;
    dwell = s->scan_fast ? 0u : g32(p + 60);
    for (i = 0u; i < s->scan_nets; i++) {
        uint8_t *e;

        at = i * 13u / s->scan_nets;            /* gleichmaessig auf Kanal 1 bis 13 */
        e = event_data(s, 69u, 8u, 0u, 0u, (at + 1u) * dwell, 12u + 128u);
        if (e == NULL) {
            return;
        }
        p32(e, 140u);
        e[10] = 1u;
        p32(e + 12, 109u);
        p32(e + 16, 128u);
        memset(e + 20, 0x5A, 6u);               /* Adresse und Name muessen im Treiber verschwinden */
        e[30] = 8u;
        memcpy(e + 31, "FREMDNET", 8u);
        e[84] = (uint8_t)(i & 1u ? at + 3u : at + 1u);      /* 802.11n mit 40 MHz: Mitte liegt daneben */
        e[90] = (uint8_t)(0u - 40u - i);
        e[91] = 0xFFu;
        e[93] = (uint8_t)(i & 1u);
        e[100] = (uint8_t)(i & 1u ? at + 1u : 0u);
    }
    if (!s->scan_silent) {
        event_at(s, 69u, s->scan_end, 0u, 0u, 13u * dwell);
    }
}

void chip_sim_event(chip_sim_t *s, uint32_t type, uint32_t status, uint32_t reason, uint16_t flags)
{
    event_at(s, type, status, reason, flags, 0u);
}

void chip_sim_lose(chip_sim_t *s, uint32_t type, uint32_t reason)
{
    s->assoc = s->keyed = 0;
    event_at(s, type, 0u, reason, 0u, 0u);
    event_at(s, 16u, 0u, reason, 0u, 1u);
}

int chip_sim_eth(chip_sim_t *s, const uint8_t *eth, uint32_t len, uint32_t delay)
{
    uint8_t *f;

    if (!s->powered || !s->assoc || s->hang || len + 16u > SIM_FRAME || s->q_n >= SIM_Q - 8u) {
        return -1;                              /* wie im Funk: der Rahmen ist verloren */
    }
    if (eth[0] == 0x33u && eth[1] == 0x33u) {
        uint32_t i;

        for (i = 0; i < s->mcast_n && memcmp(s->mcast + 6u * i, eth, 6u) != 0; i++) { }
        if (i == s->mcast_n) {
            s->mcast_lost++;
            return -1;
        }
    }
    if (s->wpa_ctx != NULL && s->keyed != 3 && !s->leak && !(eth[12] == 0x88u && eth[13] == 0x8Eu)) {
        return -1;                              /* nicht zu entschluesseln */
    }
    f = q_new(s, 16u + len, 2u, delay);
    if (f == NULL) {
        return -1;
    }
    f[12] = 0x20u;
    memcpy(f + 16, eth, len);
    return 0;
}

/* --- Zeit --- */

void chip_sim_time(chip_sim_t *s, uint32_t now_ms)
{
    uint32_t i;

    s->now = now_ms;
    if (s->running && !s->announced && s->now - s->t_run >= (s->run_ms != 0u ? s->run_ms : RUN_MS)) {
        s->announced = 1;
        s->radio = s->radio_at_boot;
        s->intstatus |= INT_READY;              /* Meldung der Firmware an den Host */
        if (!s->no_credit) {
            s->credit = s->credit_window != 0u ? s->credit_window : CREDIT;
        }
        (void)q_new(s, 12u, 1u, 0u);            /* erstes Sendeguthaben: nur Kopf, auf dem Ereigniskanal */
        if (s->shared != 0u) {
            p32(s->ram + SIM_RAM - 4u, s->shared);
            p32(s->ram + s->shared, s->shared_flags);
        }
    }
    if (s->lose_after != 0u && s->assoc && s->now - s->t_assoc >= s->lose_after) {
        chip_sim_lose(s, s->lose_type != 0u ? s->lose_type : 5u, 2u);
    }
    if (s->wpa_ctx != NULL && s->assoc) {
        s->wpa_time(s->wpa_ctx, s->now);
    }
    for (i = 0u; i < s->q_n; i++) {
        if (!s->q[i].seen && (int32_t)(s->now - s->q[i].due) >= 0) {
            s->q[i].seen = 1u;
            s->intstatus |= 0x40u;
        }
    }
}

/* --- Firmware des Chips --- */

static void boot_check(chip_sim_t *s)
{
    uint32_t size = (s->nvram_len + 63u) & ~63u;
    uint32_t at = SIM_RAM - 4u - size;
    uint32_t tok = size / 4u;
    uint32_t i;

    s->running = 0;
    if (memcmp(s->ram, s->fw, s->fw_len) != 0 || memcmp(s->ram + at, s->nvram, s->nvram_len) != 0 ||
        g32(s->ram + SIM_RAM - 4u) != ((~tok << 16) | tok)) {
        return;                                 /* kaputtes Abbild: Kern laeuft, Firmware nicht */
    }
    for (i = s->nvram_len; i < size; i++) {
        if (s->ram[at + i] != 0u) {
            return;
        }
    }
    s->running = 1;
    s->sup_wpa = s->wpa_ctx != NULL;            /* Vorgabe unbekannt: der Treiber muss sie selbst setzen */
    s->wpaie_len = 0u;
    s->announced = 0;
    s->t_run = s->now;
    s->boots++;
}

static void join(chip_sim_t *s, const uint8_t *p, uint32_t len)
{
    uint32_t n = g32(p);

    if (len != 36u || n == 0u || n > 32u) {
        bad(s, "SET_SSID mit falschem Aufbau", len);
        return;
    }
    if (s->wpa_ctx != NULL) {
        static const uint8_t want[22] = { 0x30,0x14, 1,0, 0,0x0F,0xAC,4, 1,0, 0,0x0F,0xAC,4, 1,0, 0,0x0F,0xAC,2, 0,0 };

        if (!s->radio || s->infra != 1u || s->wpa_auth != 0x80u || s->wsec != 4u || s->sup_wpa != 0u || s->pmk[0] != '\0' ||
            s->wpaie_len != 22u || memcmp(s->wpaie, want, 22u) != 0) {
            bad(s, "SET_SSID ohne vollstaendige Vorbereitung (eigene Anmeldung)", n);
        }
    } else if (!s->radio || s->infra != 1u || s->wpa_auth != 0x80u || s->wsec != 4u || s->sup_wpa != 1u || s->pmk[0] == '\0') {
        bad(s, "SET_SSID ohne vollstaendige Vorbereitung", n);
    }
    if (s->ap_silent) {
        return;
    }
    if (s->ap_ssid == NULL || n != strlen(s->ap_ssid) || memcmp(p + 4, s->ap_ssid, n) != 0) {
        event_at(s, 0u, 3u, 0u, 0u, 300u);      /* kein Netz gefunden */
        return;
    }
    if (s->ap_status != 0u) {
        event_at(s, 0u, s->ap_status, 0u, 0u, 300u);
        return;
    }
    if (s->wpa_ctx != NULL) {
        s->assoc = 1;
        s->keyed = 0;
        s->t_assoc = s->now;
        event_at(s, 16u, 0u, 0u, 1u, 200u);
        event_at(s, 0u, 0u, 0u, 0u, 201u);
        s->wpa_assoc(s->wpa_ctx);
        return;
    }
    if (strcmp(s->pmk, s->ap_psk) != 0) {
        event_at(s, 16u, 0u, 0u, 1u, 200u);
        event_at(s, 0u, 0u, 0u, 0u, 201u);
        event_at(s, 46u, 4u, 527u, 0u, 400u);   /* Handschlag gescheitert */
        return;
    }
    s->assoc = 1;
    s->t_assoc = s->now;
    if (s->psk_first) {
        event_at(s, 46u, 6u, 0u, 0u, 200u);
        event_at(s, 16u, 0u, 0u, 1u, 210u);
        event_at(s, 0u, 0u, 0u, 0u, 220u);
    } else {
        event_at(s, 16u, 0u, 0u, 1u, 200u);
        event_at(s, 0u, 0u, 0u, 0u, 201u);
        event_at(s, 46u, 6u, 0u, 0u, 260u);
    }
}

static void control(chip_sim_t *s, const uint8_t *c, uint32_t n)
{
    static const char ver[] = VERSION;
    const char    *name = NULL;
    const uint8_t *p = c + 16;
    uint32_t       cmd, len, flags, plen, status = 0u, delay = s->answer_ms, i, copies;

    if (n < 16u || g32(c + 4) != n - 16u) {
        bad(s, "Steuerrahmen: Laenge passt nicht", n);
        return;
    }
    cmd = g32(c);
    len = plen = g32(c + 4);
    flags = g32(c + 8);
    if (g32(c + 12) != 0u || (flags & 0xFFFDu) != 0u) {
        bad(s, "Steuerrahmen: Flags oder Status", flags);
    }
    if (cmd == 262u || cmd == 263u) {
        const uint8_t *z = memchr(p, 0, plen);
        if (z == NULL) {
            bad(s, "Variable ohne Namensende", cmd);
            return;
        }
        name = (const char *)p;
        plen -= (uint32_t)(z - p) + 1u;
        p = z + 1;
    }
    s->requests++;
    if (cmd == 127u) s->rssi_asked++;
    if (s->trace_n < SIM_TRACE) {
        s->trace[s->trace_n].cmd = cmd;
        s->trace[s->trace_n].set = (uint8_t)((flags & 2u) != 0u);
        (void)snprintf(s->trace[s->trace_n].name, sizeof s->trace[0].name, "%s", name != NULL ? name : "");
        s->trace[s->trace_n].len = plen;
        memset(s->trace[s->trace_n].data, 0, sizeof s->trace[0].data);
        if ((flags & 2u) != 0u) {
            memcpy(s->trace[s->trace_n].data, p, plen < 80u ? plen : 80u);
        }
        s->trace_n++;
    }
    if (s->hang || (s->drop_n != 0u && s->requests >= s->drop_at && s->requests - s->drop_at < s->drop_n)) {
        return;
    }
    if (s->slow_at == s->requests) {
        delay = s->slow_ms;
    }
    if ((s->bad_at != 0u && s->bad_at == s->requests) || (s->bad_cmd != 0u && s->bad_cmd == cmd) || (s->bad_name != NULL && name != NULL && strcmp(s->bad_name, name) == 0)) {
        status = s->bad_status;
    } else if (name != NULL) {
        if (strcmp(name, "event_msgs") == 0 && plen == 17u) {
            memcpy(s->evmask, p, 17u);
        } else if (strcmp(name, "bsscfg:sup_wpa") == 0 && plen == 8u) {
            s->sup_wpa = g32(p + 4);
        } else if (strcmp(name, "wpaie") == 0 && plen <= sizeof s->wpaie) {
            memcpy(s->wpaie, p, plen);
            s->wpaie_len = plen;
        } else if (strcmp(name, "wsec_key") == 0) {
            if (s->wpa_ctx == NULL || !s->assoc || plen != 164u) {
                bad(s, "wsec_key: Aufbau oder Zeitpunkt", plen);
            } else if (s->wpa_key(s->wpa_ctx, p) != 0) {
                bad(s, "wsec_key: falscher Schluessel", s->requests);
            }
        } else if (strcmp(name, "country") == 0 && cmd == 263u) {
            if (plen != 4u || p[2] != 0u || p[3] != 0u) {
                bad(s, "Land mit falschem Aufbau", plen);
            } else {
                memcpy(s->country, s->country_other != NULL ? s->country_other : (const char *)p, 2u);
            }
        } else if (strcmp(name, "cur_etheraddr") == 0 && cmd == 263u) {
            s->mac_sets++;
            if (s->ups != 0u) {
                s->mac_sets_after_up++;
            }
            if (plen != 6u) {
                bad(s, "MAC mit falschem Aufbau", plen);
            } else if (!s->mac_refuse) {
                memcpy(s->mac, p, 6u);
            }
        } else if (strcmp(name, "mcast_list") == 0 && cmd == 263u) {
            s->mcast_sets++;
            if (plen < 4u || g32(p) > 10u || plen != 4u + 6u * g32(p)) {
                bad(s, "mcast_list: Aufbau", plen);
            } else {
                s->mcast_n = g32(p);
                memcpy(s->mcast, p + 4, 6u * s->mcast_n);
            }
        } else if (strcmp(name, "qtxpower") == 0 && cmd == 263u) {
            if (plen != 4u || g32(p) > 127u) {
                bad(s, "Sendeleistung: Aufbau falsch oder Grenzen der Firmware aufgehoben", plen == 4u ? g32(p) : plen);
            } else {
                s->qtxpower = s->tx_other != 0u ? s->tx_other : g32(p);
            }
        } else if (strcmp(name, "country") == 0 && s->country_busy != 0u) {
            s->country_busy--;
            status = 0xFFFFFFF0u;
        }
    } else {
        switch (cmd) {
        case 2u:
            s->ups++;
            if (s->up_ops == 0u) {
                s->up_ops = s->ops;
            }
            if (!s->up_ignored) {
                if (!s->radio) {
                    s->t_radio = s->now;
                }
                s->radio = 1;
            }
            s->radio_no_country += (uint32_t)(s->country[0] == '\0');
            s->radio_no_limit += (uint32_t)(s->qtxpower == 127u);
            if (s->tx_reset_at_up) {
                s->qtxpower = 127u;
            }
            break;
        case 3u:
            if (!s->down_ignored) {
                radio_off(s);
            }
            break;
        case 23u:
            if (!s->assoc) {
                status = 0xFFFFFFEFu;
            }
            break;
        case 49u:  s->passive = g32(p); break;
        case 20u:  s->infra = g32(p); break;
        case 134u: s->wsec = g32(p); break;
        case 165u: s->wpa_auth = g32(p); break;
        case 268u:
            i = (uint32_t)p[0] | (uint32_t)p[1] << 8;
            if (plen != 68u || i < 8u || i > 64u || p[2] != 1u || p[3] != 0u) {
                bad(s, "Kennwort mit falschem Aufbau", plen);
            } else {
                memset(s->pmk, 0, sizeof s->pmk);
                memcpy(s->pmk, p + 4, i);
            }
            break;
        case 52u:
            if (s->assoc) {
                s->assoc = s->keyed = 0;
                event_at(s, 16u, 0u, 2u, 0u, 5u);
            } else if (s->disassoc_error) {
                status = 0xFFFFFFEFu;
            }
            s->pmk[0] = '\0';
            break;
        default: break;
        }
    }
    if (s->short_answers != 0u && len > s->short_answers) {
        len = s->short_answers;
    }
    if (cmd == 263u && status == 0u && s->scan_fast && strcmp(name, "escan") == 0) {
        scan(s, p, plen);                       /* Ergebnisse und Ende liegen vor der Antwort */
    }
    copies = s->dup_answers ? 2u : 1u;
    for (i = 0u; i < copies; i++) {
        uint8_t *f = q_new(s, 12u + 16u + len, 0u, delay);
        if (f == NULL) {
            return;
        }
        memcpy(f + 12, c, 16u + len);
        p32(f + 12 + 4, len);
        p32(f + 12 + 8, (flags & 0xFFFF0000u) | (status != 0u ? 1u : 0u));
        p32(f + 12 + 12, status);
        if (cmd == 262u && strcmp(name, "ver") == 0) {
            memset(f + 28, 0, len);
            memcpy(f + 28, ver, len < sizeof ver ? len : sizeof ver);
        } else if (cmd == 262u && strcmp(name, "cur_etheraddr") == 0) {
            memcpy(f + 28, s->mac, len < 6u ? len : 6u);
        } else if (cmd == 262u && strcmp(name, "country") == 0) {
            memset(f + 28, 0, len);
            memcpy(f + 28, s->country, len < 2u ? len : 2u);
        } else if (cmd == 262u && strcmp(name, "qtxpower") == 0) {
            uint8_t v[4];
            p32(v, s->tx_zero ? 0u : s->qtxpower);
            memcpy(f + 28, v, len < 4u ? len : 4u);
        } else if (cmd == 23u && len >= 6u) {
            memcpy(f + 28, s->bssid, 6u);
        } else if (cmd == 162u && len >= 4u) {
            p32(f + 28, (uint32_t)s->radio);
        } else if (cmd == 127u && len >= 4u) {
            p32(f + 28, (uint32_t)(s->rssi != 0 ? s->rssi : -52));
        }
    }
    if (cmd == 263u && status == 0u && strcmp(name, "escan") == 0 && !s->scan_fast) {
        scan(s, p, plen);
    }
    if (cmd == 26u && status == 0u) {
        join(s, p, plen);
    }
}

static int frame_in(chip_sim_t *s, const uint8_t *f, uint32_t len)
{
    uint32_t n, off;

    if (len < 12u) {
        bad(s, "Rahmen kuerzer als sein Kopf", len);
        return 0;
    }
    n = (uint32_t)f[0] | (uint32_t)f[1] << 8;
    off = f[7];
    if (((n ^ ((uint32_t)f[2] | (uint32_t)f[3] << 8)) != 0xFFFFu) || n < 12u || n > len || off < 12u || off > n) {
        bad(s, "Rahmenkopf ungueltig", n);
        return 0;
    }
    if (f[4] != s->rx_seq) {
        bad(s, "Sendenummer falsch", f[4]);
    }
    if (f[4] == s->credit) {
        bad(s, "gesendet ohne Guthaben", f[4]);
    }
    s->rx_seq = (uint8_t)(f[4] + 1u);
    s->intstatus &= ~INT_START;                 /* genauer Zeitpunkt nicht bekannt */
    if (!s->no_credit) {
        s->credit = (uint8_t)(s->rx_seq + (s->credit_window != 0u ? s->credit_window : CREDIT));
    }
    if (f[5] == 0u) {
        control(s, f + off, n - off);
    } else if (f[5] == 2u && n >= off + 4u && f[off] == 0x20u && f[off + 3] == 0u) {
        uint8_t *e;
        if (s->wpa_ctx != NULL) {
            const uint8_t *q = f + off + 4u;

            if (n - off - 4u >= 14u && q[12] == 0x88u && q[13] == 0x8Eu) {
                if (!s->hang && s->assoc) {
                    s->wpa_eapol(s->wpa_ctx, q, n - off - 4u);
                }
                return 0;
            }
            if (s->assoc && s->keyed != 3) {
                bad(s, "Datenrahmen vor den Schluesseln", s->data_frames);
            }
        }
        s->data_frames++;
        if (s->on_eth != NULL) {
            if (!s->hang && s->assoc) {
                s->on_eth(s->eth_ctx, f + off + 4u, n - off - 4u);
            }
        } else if (!s->hang) {
            e = q_new(s, 12u + n - off, 2u, 0u);        /* Echo */
            if (e != NULL) {
                memcpy(e + 12, f + off, n - off);
            }
        }
    } else {
        bad(s, "unbekannter Kanal oder BDC-Kopf", f[5]);
    }
    return 0;
}

/* --- Bus --- */

int chip_sim_power(void *ctx, int on)
{
    chip_sim_t *s = ctx;
    uint32_t    i;

    if (on == 2) {                              /* nur der Host faengt neu an, der Chip laeuft weiter */
        if (!s->powered) {
            bad(s, "Neuanmeldung ohne Strom", 0u);
        }
        s->t_power = s->now;
        s->present = 0;
        return 0;
    }
    if (on && !s->powered) {
        s->power_ups++;
        s->t_power = s->now;
        s->present = 0;
        memset(s->f0, 0, sizeof s->f0);
        for (i = 0u; i < sizeof k_cccr / sizeof k_cccr[0]; i++) {
            s->f0[k_cccr[i][0]] = k_cccr[i][1];
        }
        memset(s->blk, 0, sizeof s->blk);
        memset(s->win, 0, sizeof s->win);
        memset(s->ram, 0xEE, sizeof s->ram);
        memset(s->evmask, 0, sizeof s->evmask);
        s->clk = 0u;
        s->alp_seen = s->alp_held = s->fn2_seen = 0;
        s->ram_writes = 0u;
        for (i = 0u; i < 2u; i++) {             /* ARM- und RAM-Kern: Takt aus, im Reset */
            s->ioctl[i] = s->cores_running ? 1u : 0u;
            s->reset[i] = s->cores_running ? 0u : 1u;
        }
        s->running = s->announced = 0;
        s->intstatus = 0x00020000u;             /* Bedeutung des Bits nicht bekannt */
        s->hostmask = 0u;
        s->funcmask = 0u;
        s->rx_seq = s->credit = s->out_seq = 0u;
        s->q_n = s->q_pos = 0u;
        s->radio = s->assoc = 0;
        memset(s->country, 0, sizeof s->country);
        s->qtxpower = 127u;
        s->mcast_n = 0u;
        s->passive = 0u;
        s->infra = s->wpa_auth = s->wsec = s->sup_wpa = 0u;
        memset(s->pmk, 0, sizeof s->pmk);
    }
    if (!on) {
        radio_off(s);
    }
    s->powered = on;
    return 0;
}

int chip_sim_enumerate(void *ctx)
{
    chip_sim_t *s = ctx;

    if (!s->powered || s->now - s->t_power < 10u) {
        bad(s, "Kartensuche zu frueh nach dem Einschalten", s->now - s->t_power);
        return -1;
    }
    if (s->no_card) {
        return -1;
    }
    if (s->card_silent || s->now - s->t_power < 15u) {
        return 1;
    }
    s->present = 1;
    return 0;
}

static int access_ok(chip_sim_t *s, uint32_t len)
{
    s->ops++;
    if (s->quiet) {
        s->quiet = 0;
        if ((int32_t)(s->now - s->t_abort) <= 0) {      /* noch im selben Schritt */
            s->quiet_min = 0u;
        } else if (s->now - s->t_abort < s->quiet_min) {
            s->quiet_min = s->now - s->t_abort;
        }
    }
    if (s->bus_fail_n != 0u && s->ops >= s->bus_fail_at && s->ops - s->bus_fail_at < s->bus_fail_n) {
        return 0;
    }
    if (!s->powered || !s->present) {
        bad(s, "Zugriff ohne Karte", len);
        return 0;
    }
    if (len == 0u || (len >= 64u ? (len & 63u) != 0u || len > 511u * 64u : (len & (len - 1u)) != 0u)) {
        bad(s, "ungueltige Transferlaenge", len);
        return 0;
    }
    return 1;
}

static int fn1_ready(const chip_sim_t *s)
{
    return (s->f0[2] & 2u) != 0u && !s->no_fn1 && s->now - s->t_fn1 >= FN1_MS;
}
static int fn2_ready(const chip_sim_t *s)
{
    return (s->f0[2] & 4u) != 0u && s->running && s->announced && !s->no_fn2;
}
/* Ein einmal vorhandener Grundtakt bleibt auch ohne Anforderung gemeldet (Board-Test Schritt A: bis 500 ms
 * geprueft, kein Ende gefunden). Nur im Gegenfall bus_needs_alp endet er nach ALP_OFF_MS. */
static int alp_now(const chip_sim_t *s)
{
    uint32_t t = s->now - s->t_clk;

    if (s->no_alp) {
        return 0;
    }
    return (s->clk & 0x1Bu) != 0u ? s->alp_held || t >= ALP_MS : s->alp_held && (!s->bus_needs_alp || t <= ALP_OFF_MS);
}
static uint8_t clock_now(const chip_sim_t *s)
{
    uint8_t v = s->clk;

    if (alp_now(s)) {
        v |= 0x40u;
    }
    if (!s->no_ht && s->running && (s->clk & 0x12u) != 0u && s->now - s->t_clk >= HT_MS) {
        v |= 0x80u;
    }
    return v;
}

static uint32_t *core_reg(chip_sim_t *s, uint32_t a, int *core, int *is_reset)
{
    *core = (a & 0xFFFFF000u) == 0x18103000u ? 0 : ((a & 0xFFFFF000u) == 0x18104000u ? 1 : -1);
    if (*core < 0 || ((a & 0xFFFu) != 0x408u && (a & 0xFFFu) != 0x800u)) {
        return NULL;
    }
    *is_reset = (a & 0xFFFu) == 0x800u;
    return *is_reset ? &s->reset[*core] : &s->ioctl[*core];
}

static int backplane(chip_sim_t *s, int write, uint32_t addr, uint8_t *rd, const uint8_t *wr, uint32_t len)
{
    uint32_t a = (uint32_t)s->win[0] << 8 | (uint32_t)s->win[1] << 16 | (uint32_t)s->win[2] << 24 | (addr & 0x7FFFu);
    uint32_t v = 0u;
    uint32_t *r;
    int      core, is_reset;

    if (!s->alp_seen) {
        bad(s, "innerer Bus ohne Takt", a);
    }
    if (s->flush_left != 0u && !write && a >= 0x18000000u) {
        s->stall = 3;                           /* Register gelesen, bevor der Rahmen verworfen war */
    }
    if (s->stall != 0 && !write && a >= 0x18000000u && (s->stall_reg == 0u || s->stall_reg == a)) {
        s->stall_reads += (uint32_t)(len == 4u);
        s->lag += s->stall_ms;
        return -1;
    }
    if (s->bus_needs_alp && (clock_now(s) & 0xC0u) == 0u) {
        return -1;
    }
    if ((addr & 0x7FFFu) + len > 0x8000u) {
        bad(s, "Transfer ueber die Fenstergrenze", a);
        return -1;
    }
    if (a < SIM_RAM) {
        if (a + len > SIM_RAM) {
            bad(s, "Transfer hinter dem RAM-Ende", a);
            return -1;
        }
        if (s->reset[1] != 0u || (s->ioctl[1] & 1u) == 0u) {
            bad(s, "RAM-Kern nicht bereit", a);
        }
        if (write) {
            if (s->reset[0] == 0u) {
                bad(s, "RAM beschrieben, waehrend der Kern laeuft", a);
            }
            memcpy(s->ram + a, wr, len);
            if (++s->ram_writes == (uint32_t)s->corrupt_ram_write) {
                s->ram[a] ^= 0x10u;
            }
        } else {
            memcpy(rd, s->ram + a, len);
        }
        return 0;
    }
    if (a == 0x18002034u && len == 1u && write) {
        s->funcmask = wr[0];
        return 0;
    }
    if (!write && a >= 0x18000000u && a + len <= 0x18000004u) {
        /* Die Kennung liefert der Chip auch byteweise und ohne 32-Bit-Kennzeichen in der Adresse.
         * Fuer andere Register ist das nicht geprueft, dort bleibt es ein Verstoss. */
        uint8_t id[4];
        p32(id, s->wrong_chip ? 0x15914330u : 0x1591A962u);
        memcpy(rd, id + (a & 3u), len);
        return 0;
    }
    if (!write && a == 0x18000508u) {
        return -1;                              /* echter Chip: Pruefsummenfehler, danach geht es normal weiter */
    }
    if (!write && a == 0x18002020u && len == 1u) {
        rd[0] = (uint8_t)s->intstatus;          /* angenommen: einzeln lesbar wie die Kennung */
        return 0;
    }
    if (len != 4u || (addr & 0x8000u) == 0u || (a & 3u) != 0u) {
        bad(s, "Register nicht als 32-Bit-Wort angesprochen", a);
        return -1;
    }
    if (write) {
        v = g32(wr);
    }
    r = core_reg(s, a, &core, &is_reset);
    if (r != NULL) {
        if (write) {
            uint32_t old = s->reset[0];
            *r = v;
            if (core == 0 && s->arm_dead) {
                s->reset[0] |= is_reset ? 1u : 0u;
            }
            if (core == 0 && is_reset && old == 1u && s->reset[0] == 0u) {
                boot_check(s);
            } else if (core == 0 && s->reset[0] != 0u) {
                s->running = 0;
            }
        }
        v = *r;
    } else {
        switch (a) {
        case 0x18002020u:
            if (write) {
                s->intstatus &= ~v;
            }
            v = s->intstatus;
            break;
        case 0x18002024u:
            if (write) {
                s->hostmask = v;
            }
            v = s->hostmask;
            break;
        case 0x18002040u:
            if (write && v == 2u) {
                s->mail_acks++;
            }
            break;
        case 0x1800204Cu: v = 0x00040008u; break;
        default: bad(s, "unbekanntes Register", a); break;
        }
    }
    if (!write) {
        p32(rd, v);
    }
    return 0;
}

static int fn1_gate(chip_sim_t *s, uint32_t addr)
{
    if (!fn1_ready(s)) {
        bad(s, "Funktion 1 benutzt, bevor sie bereit ist", addr);
        return 0;
    }
    return 1;
}
static int fn2_gate(chip_sim_t *s, uint32_t addr)
{
    if (s->no_fn2 && s->fn2_seen) {
        return 0;                               /* im Betrieb ausgefallen: kein Fehler des Treibers */
    }
    if (!fn2_ready(s) || (clock_now(s) & 0x80u) == 0u || addr != 0u) {
        bad(s, "Funktion 2 nicht bereit oder ohne schnellen Takt", addr);
        return 0;
    }
    return 1;
}

int chip_sim_write(void *ctx, uint8_t fn, uint32_t addr, const uint8_t *buf, uint32_t len)
{
    chip_sim_t *s = ctx;

    if (!access_ok(s, len)) {
        return -1;
    }
    if (fn == 0u) {
        if (len != 1u || addr > 0x2FFu) {
            bad(s, "Funktion 0: nur einzelne Register", addr);
            return -1;
        }
        if (addr == 2u && (buf[0] & 2u) != 0u && (s->f0[2] & 2u) == 0u) {
            s->t_fn1 = s->now;
        }
        if ((addr & 0xFFu) == 0x10u || (addr & 0xFFu) == 0x11u) {
            uint32_t k = addr >> 8;
            s->blk[k] = (addr & 1u) != 0u ? (uint16_t)((s->blk[k] & 0xFFu) | (uint16_t)(buf[0] << 8))
                                          : (uint16_t)((s->blk[k] & 0xFF00u) | buf[0]);
        } else if (addr < 256u) {
            s->f0[addr] = buf[0];
        }
        if (addr == 6u && buf[0] == 8u) {       /* SDIO-Seite zurueck auf Anfang, RAM und Kerne bleiben (angenommen) */
            s->resets++;
            s->present = 0;
            memset(s->f0, 0, sizeof s->f0);
            memset(s->blk, 0, sizeof s->blk);
            memset(s->win, 0, sizeof s->win);
            s->clk = 0u;
            s->alp_seen = s->alp_held = s->fn2_seen = 0;
            s->q_pos = s->flush_left = 0u;
            s->stall = s->res_dead ? 3 : 0;
            return 0;
        }
        if (addr == 6u && buf[0] == 1u) {
            s->aborts1++;
            s->quiet = 1;
            s->t_abort = s->now + s->lag;
            if (s->stall == 1) {
                s->stall = 0;
            }
            return s->abort_refused ? -1 : 0;
        }
        if (addr == 6u && s->q_pos != 0u) {
            q_pop(s);                           /* angefangener Rahmen ist verloren */
        }
        return 0;
    }
    if (fn > 2u) {
        bad(s, "Funktion gibt es nicht", fn);
        return -1;
    }
    if (len >= 64u && s->blk[fn] != 64u) {
        bad(s, "Blocktransfer ohne eingestellte Blockgroesse", fn);
    }
    if (fn == 2u) {
        return fn2_gate(s, addr) ? frame_in(s, buf, len) : -1;
    }
    if (!fn1_gate(s, addr)) {
        return -1;
    }
    if (addr >= 0x10000u) {
        if (len != 1u) {
            bad(s, "Funktion 1: Register einzeln schreiben", addr);
            return -1;
        }
        switch (addr) {
        case 0x1000Au: case 0x1000Bu: case 0x1000Cu:
            s->win[addr - 0x1000Au] = buf[0];
            if (s->stall == 2 && s->aborts1 != 0u) {
                s->stall = 0;
            }
            break;
        case 0x1000Eu:
            s->alp_held = alp_now(s);
            s->clk = buf[0] & 0x3Fu;
            s->t_clk = s->now;
            break;
        case 0x1000Du:
            if (buf[0] == 1u) {
                s->flush_left = s->flush_polls;
            }
            break;
        case 0x10008u: case 0x1000Fu: break;
        default: bad(s, "unbekanntes Register", addr); break;
        }
        return 0;
    }
    return backplane(s, 1, addr, NULL, buf, len);
}

int chip_sim_read(void *ctx, uint8_t fn, uint32_t addr, uint8_t *buf, uint32_t len)
{
    chip_sim_t *s = ctx;

    if (!access_ok(s, len)) {
        return -1;
    }
    if (fn == 0u) {
        if (len != 1u) {
            bad(s, "Funktion 0: nur einzelne Register", addr);
            return -1;
        }
        if (addr > 0xFFu) {                     /* der Chip meldet auch bei 0x1FFFF keinen Fehler */
            buf[0] = 0u;
            if (addr > 0x2FFu) {
                bad(s, "Funktion 0: Adresse nicht nachgebildet", addr);
            }
        }
        if (addr <= 0x2FFu && (addr & 0xFEu) == 0x10u) {
            buf[0] = (uint8_t)(s->blk[addr >> 8] >> (8u * (addr & 1u)));
            return 0;
        }
        if (addr > 0xFFu) {
            return 0;
        }
        if (addr == 3u && fn2_ready(s)) {
            s->fn2_seen = 1;
        }
        buf[0] = addr == 3u ? (uint8_t)((fn1_ready(s) ? 2u : 0u) | (fn2_ready(s) ? 4u : 0u)) : s->f0[addr];
        return 0;
    }
    if (fn > 2u) {
        bad(s, "Funktion gibt es nicht", fn);
        return -1;
    }
    if (fn == 2u) {
        uint32_t left;

        if (!fn2_gate(s, addr)) {
            return -1;
        }
        memset(buf, 0, len);
        if (s->flush_left != 0u) {
            s->stall = 3;                       /* zu frueh weitergelesen */
        }
        if (s->rx_stall != 0u && s->q_pos == 0u && len == 4u) {
            s->rx_stall--;
            s->lag += s->stall_ms;
            return -1;
        }
        s->empty_reads += (uint32_t)(s->q_n == 0u || (int32_t)(s->now - s->q[0].due) < 0);
        if (s->hang || s->q_n == 0u || (int32_t)(s->now - s->q[0].due) < 0) {
            return 0;
        }
        if (s->q_pos == 0u && len != 4u) {
            bad(s, "Rahmen ohne Laengenabfrage gelesen", len);
        }
        left = s->q[0].len - s->q_pos;
        memset(buf, s->pad_zero ? 0 : 0xA5, len);                 /* hinter dem Rahmen steht Unbekanntes */
        memcpy(buf, s->q[0].f + s->q_pos, len < left ? len : left);
        if (s->q_pos == 0u && s->q[0].len >= 12u) {
            s->q_pos = 4u;
            return 0;
        }
        if (len < left) {
            bad(s, "Rahmen nur teilweise gelesen", len);
        }
        q_pop(s);
        return 0;
    }
    if (!fn1_gate(s, addr)) {
        return -1;
    }
    if (addr >= 0x10000u) {
        buf[0] = addr == 0x1000Eu ? clock_now(s) : 0u;
        if (addr == 0x1001Bu && s->flush_left != 0u) {
            s->flush_left--;
            buf[0] = 64u;
        }
        if (addr == 0x1000Eu && (buf[0] & 0x40u) != 0u) {
            s->alp_seen = 1;
        }
        return 0;
    }
    return backplane(s, 0, addr, buf, NULL, len);
}

int chip_sim_irq(void *ctx)
{
    chip_sim_t *s = ctx;

    return !s->irq_dead && !s->hang && (s->intstatus & s->hostmask) != 0u && (s->f0[4] & 1u) != 0u;
}
