/*
 * net_sim.h - Simuliertes Netz hinter dem simulierten WLAN-Chip: ARP, DHCP, DNS, TCP und ein MQTT-Broker.
 *
 * Eigener Code, ohne lwIP, damit sich Fehler nicht gegenseitig aufheben. Nur Adressen und Namen fuer Dokumentation
 * (RFC 5737, RFC 2606). Regelverstoesse des Geraets stehen in "violations". Alles haengt nur an Zeit und Startwert.
 * Ein Broker mit einer Verbindung, dazu bis zu NS_MC Gegenstellen, die das Geraet auf Port 502 ansprechen (nur Transport).
 * Mit v6 = 1 dazu ein IPv6-Router: Router-Meldungen, Nachbarsuche, MLD, Ping, Gegenstellen auf Port 502. Ohne v6 ist jeder
 * IPv6-Rahmen des Geraets ein Regelverstoss.
 * TCP ohne Optionen, mit Wiederholung, ohne Staukontrolle.
 */
#ifndef NET_SIM_H
#define NET_SIM_H

#include <stdint.h>

#define NS_MSGS   64u
#define NS_BUF    4096u
#define NS_MC     3u
#define NS_MC_BUF 2048u

/* 192.0.2.1 Router, DHCP und DNS; 192.0.2.7 Broker "broker.example"; 192.0.2.8 Ausweichadresse; 192.0.2.50 Geraet (DHCP) */
#define NS_DEV    0xC0000232u
#define NS_ROUTER 0xC0000201u
#define NS_BROKER 0xC0000207u
#define NS_OTHER  0xC0000208u

typedef int (*ns_send_t)(void *ctx, const uint8_t *eth, uint32_t len, uint32_t delay_ms);       /* Rahmen an das Geraet */

/* Gegenstelle, die eine Verbindung zum Geraet aufbaut */
typedef struct {
    int      st;                        /* 0 aus, 1 SYN gesendet, 2 steht, 3 FIN gesendet, 4 vom Geraet geschlossen, 9 zurueckgesetzt */
    uint32_t ip, snd_una, rcv, t_tx, tries;
    int      v6;                        /* 1 = ueber IPv6: a6 spricht d6 an */
    uint8_t  a6[16], d6[16];
    int      ext;                       /* 1 = Segment hinter einem Erweiterungskopf verstecken */
    uint16_t port;
    int      fin;                       /* FIN des Geraets gesehen */
    int      mute;                      /* 1 = verschwunden: sendet nichts mehr und nimmt nichts an */
    int      no_ack;                    /* 1 = sendet, bestaetigt aber nichts */
    uint8_t  out[NS_MC_BUF], in[NS_MC_BUF];
    uint32_t out_n, sent, in_n;         /* sent: davon schon einmal gesendet */
} ns_client_t;

typedef struct {
    ns_send_t   send;
    void       *ctx;
    const uint8_t *mac;                 /* Adresse des Geraets */
    const char *user, *pass;            /* was der Broker erwartet, NULL = ohne */
    const char *client_id;              /* erwartete MQTT-Client-Kennung; net_sim_init setzt "edge-test1" */

    /* --- Stoerungen (0 = aus) --- */
    int      arp_silent, dhcp_silent, dhcp_nak, dns_silent, dns_fail;
    uint32_t dns_addr;                  /* Antwort auf den Namen, Vorgabe NS_BROKER */
    uint32_t lease_s;                   /* Vorgabe 3600 */
    int      tcp_silent, tcp_reset;     /* Broker antwortet nicht, oder lehnt jede Verbindung ab */
    int      dead;                      /* Broker verstummt mitten in der Verbindung */
    int      connack_silent;
    uint8_t  connack;                   /* Antwort auf CONNECT, 0 = angenommen */
    int      no_puback;
    int      sub_refuse, sub_silent;     /* Abo (sub_refuse 2: nur das zweite): abgelehnt (0x80) oder unbeantwortet */
    uint32_t mc_split;                  /* ungleich 0: Gegenstellen senden so viele Byte je Segment */
    uint32_t split;                     /* ungleich 0: Broker sendet so viele Byte je Segment */
    uint32_t loss;                      /* Prozent verlorener Rahmen, je Richtung */
    uint32_t dup;                       /* Prozent doppelt zugestellter Rahmen an das Geraet */
    uint32_t seed;

    /* --- IPv6 --- */
    int      v6;
    uint8_t  prefix[2][16];             /* Praefixe /64 der Router-Meldung */
    uint32_t prefixes, ra_valid, ra_pref;
    int      ra_silent, v6_dup, v6_echo;        /* kein Router; jede Adresse gilt als vergeben; Access Point schickt Multicast zurueck */
    uint32_t rs, ras, dads, ns_asks, nas, mlds, echoes, v6_frames;
    uint8_t  mld_group[16];             /* zuletzt angemeldete Gruppe */

    /* --- Beobachtung --- */
    uint32_t violations;
    char     what[96];
    uint32_t dhcp_acks, dns_asks, arp_asks, syns, connects, rejects, pings, wills, discs, pubs, dups;
    uint32_t frames_in, frames_out;
    uint32_t subs, pubacks;             /* Abos und Bestaetigungen des Geraets */
    char     filter[65];                /* Abo der laufenden Verbindung, leer = keins */
    char     filter2[65];               /* zweites Abo */
    char     filter3[65];               /* drittes Abo */
    struct { char topic[65]; uint8_t data[385]; uint32_t len; uint8_t retain, qos; } msg[NS_MSGS];      /* Ringpuffer, pubs zaehlt */
    char     will_topic[65], will_msg[17];
    int      raw;                       /* Broker hat beliebige Byte gesendet: Das Geraet darf darauf antworten */
    int      online;                    /* eine angenommene MQTT-Verbindung steht */

    /* --- Zustand --- */
    uint32_t now, rnd;
    uint32_t lease_ip;
    ns_client_t mc[NS_MC];
    uint16_t mc_port, pub_id;
    struct {
        int      st;                    /* 0 keine, 1 SYN da, 2 steht */
        uint32_t peer_ip, rcv, snd_una, snd_nxt, t_tx;
        uint32_t my_ip;
        uint16_t peer_port;
        uint8_t  out[NS_BUF];           /* ab snd_una */
        uint32_t out_n;
        int      fin;                   /* 1 = nach den Daten schliessen, 2 = FIN gesendet */
        uint32_t tries;
        uint8_t  in[NS_BUF];
        uint32_t in_n;
        int      mqtt;                  /* 1 = CONNECT angenommen */
    } c;
} net_sim_t;

void net_sim_init(net_sim_t *s, ns_send_t send, void *ctx, const uint8_t *mac);
void net_sim_time(net_sim_t *s, uint32_t now_ms);
void net_sim_eth(void *ctx, const uint8_t *eth, uint32_t len);          /* passt auf chip_sim on_eth */
void net_sim_close(net_sim_t *s);                                       /* Broker schliesst sauber */
void net_sim_raw(net_sim_t *s, const uint8_t *mqtt, uint32_t len);      /* Broker sendet beliebige Byte */

/* Broker stellt eine Nachricht zu, wenn das Abo der Verbindung passt. 1 = zugestellt */
int  net_sim_publish(net_sim_t *s, const char *topic, const void *data, uint32_t len, int qos, int retain);

/* Unverlangte Router-Meldung. unicast = 1: an die MAC-Adresse des Geraets, geht also durch jeden Filter */
void net_sim_ra(net_sim_t *s, int unicast);
/* Ping von from an to; die Antwort zaehlt echoes */
void net_sim_ping6(net_sim_t *s, const uint8_t *from, const uint8_t *to);
/* Adresse des Geraets zu einem Praefix (EUI-64), NULL = fe80:: */
void net_sim_eui(const net_sim_t *s, const uint8_t *prefix, uint8_t out[16]);
void net_sim_mc_open6(net_sim_t *s, uint32_t i, const uint8_t *from, const uint8_t *to);

/* Gegenstellen auf Port 502 */
void net_sim_mc_open(net_sim_t *s, uint32_t i, uint32_t ip);
void net_sim_mc_send(net_sim_t *s, uint32_t i, const uint8_t *d, uint32_t n);
void net_sim_mc_fin(net_sim_t *s, uint32_t i);
void net_sim_mc_rst(net_sim_t *s, uint32_t i);

/* Letzte Nachricht zu einem Topic, NULL = keine */
const uint8_t *net_sim_last(const net_sim_t *s, const char *topic, uint32_t *len, uint8_t *retain, uint8_t *qos);

#endif
