/*
 * net_sim.h - Simuliertes Netz hinter dem simulierten WLAN-Chip: ARP, DHCP, DNS, TCP und ein MQTT-Broker.
 *
 * Eigener Code, ohne lwIP, damit sich Fehler nicht gegenseitig aufheben. Nur Adressen und Namen fuer Dokumentation
 * (RFC 5737, RFC 2606). Regelverstoesse des Geraets stehen in "violations". Alles haengt nur an Zeit und Startwert.
 * Ein Broker mit einer Verbindung. TCP ohne Optionen, mit Wiederholung, ohne Staukontrolle.
 */
#ifndef NET_SIM_H
#define NET_SIM_H

#include <stdint.h>

#define NS_MSGS   64u
#define NS_BUF    4096u

/* 192.0.2.1 Router, DHCP und DNS; 192.0.2.7 Broker "broker.example"; 192.0.2.8 Ausweichadresse; 192.0.2.50 Geraet (DHCP) */
#define NS_DEV    0xC0000232u
#define NS_ROUTER 0xC0000201u
#define NS_BROKER 0xC0000207u
#define NS_OTHER  0xC0000208u

typedef int (*ns_send_t)(void *ctx, const uint8_t *eth, uint32_t len, uint32_t delay_ms);       /* Rahmen an das Geraet */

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
    uint32_t split;                     /* ungleich 0: Broker sendet so viele Byte je Segment */
    uint32_t loss;                      /* Prozent verlorener Rahmen, je Richtung */
    uint32_t dup;                       /* Prozent doppelt zugestellter Rahmen an das Geraet */
    uint32_t seed;

    /* --- Beobachtung --- */
    uint32_t violations;
    char     what[96];
    uint32_t dhcp_acks, dns_asks, arp_asks, syns, connects, rejects, pings, wills, discs, pubs, dups;
    uint32_t frames_in, frames_out;
    struct { char topic[65]; uint8_t data[385]; uint32_t len; uint8_t retain, qos; } msg[NS_MSGS];      /* Ringpuffer, pubs zaehlt */
    char     will_topic[65], will_msg[17];
    int      raw;                       /* Broker hat beliebige Byte gesendet: Das Geraet darf darauf antworten */
    int      online;                    /* eine angenommene MQTT-Verbindung steht */

    /* --- Zustand --- */
    uint32_t now, rnd;
    uint32_t lease_ip;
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

/* Letzte Nachricht zu einem Topic, NULL = keine */
const uint8_t *net_sim_last(const net_sim_t *s, const char *topic, uint32_t *len, uint8_t *retain, uint8_t *qos);

#endif
