/*
 * lwipopts.h - Einstellungen fuer lwIP 2.2.1 (firmware/third_party/lwip): ohne Betriebssystem, IPv4 und zuschaltbar IPv6, ein Broker, dazu Modbus TCP
 * mit hoechstens zwei Gegenstellen (modbus_tcp.h).
 * Kein TLS (ADR-03). Alle Puffer sind statisch.
 */
#ifndef EDGE_LWIPOPTS_H
#define EDGE_LWIPOPTS_H

#define NO_SYS                     1
#define SYS_LIGHTWEIGHT_PROT       0       /* lwIP laeuft nur in der Hauptschleife, nie in einem Interrupt */
#define LWIP_SOCKET                0
#define LWIP_NETCONN               0

#define LWIP_IPV4                  1
#define LWIP_IPV6                  1       /* immer enthalten, in Betrieb nur mit CFG_OPT_IPV6 (ip_port.c) */
#define LWIP_IPV6_MLD              1       /* Anmeldung der Multicast-Gruppen: Access Points und Switches filtern sonst die Nachbarsuche */
#define LWIP_IPV6_AUTOCONFIG       1
#define LWIP_IPV6_DHCP6            0
#define LWIP_IPV6_REASS            0
#define LWIP_IPV6_FRAG             0
#define LWIP_IPV6_SCOPES           0       /* nur eine Schnittstelle */
#define LWIP_IPV6_NUM_ADDRESSES    4       /* fe80::, dazu hoechstens drei Praefixe */
#define LWIP_ND6_QUEUEING          0       /* je Nachbar wartet hoechstens ein Paket */
#define LWIP_ND6_NUM_NEIGHBORS     6
#define LWIP_ND6_NUM_DESTINATIONS  6
#define LWIP_ND6_NUM_PREFIXES      4
#define LWIP_ND6_NUM_ROUTERS       2
#define LWIP_ND6_RDNSS_MAX_DNS_SERVERS 0   /* DNS laeuft immer ueber IPv4 */
#define LWIP_ARP                   1
#define LWIP_ICMP                  1
#define LWIP_RAW                   0
#define LWIP_IGMP                  0       /* das Board nutzt keine IPv4-Gruppen */
#define LWIP_AUTOIP                0
#define LWIP_ACD                   0       /* keine Suche nach doppelten Adressen, weder bei DHCP noch bei fester Adresse */
#define LWIP_DHCP_DOES_ACD_CHECK   0
#define LWIP_DHCP                  1
#define LWIP_DNS                   1
#define DNS_TABLE_SIZE             2
#define DNS_MAX_SERVERS            2
#define DNS_MAX_NAME_LENGTH        64      /* wie CFG_HOST_MAX + 1 */
#define LWIP_UDP                   1
#define LWIP_TCP                   1
#define LWIP_ALTCP                 0
#define IP_REASSEMBLY              0
#define IP_FRAG                    0
#define IP_FORWARD                 0

#define TCP_MSS                    536
#define TCP_WND                    (2 * TCP_MSS)
#define TCP_SND_BUF                (4 * TCP_MSS)
#define TCP_SND_QUEUELEN           16
#define TCP_QUEUE_OOSEQ            0
#define SO_REUSE                   1       /* Port 502 wieder oeffnen, obwohl eine alte Verbindung nachlaeuft */
#define MEMP_NUM_TCP_PCB           6       /* MQTT, zwei Gegenstellen, eine dritte vor der Entscheidung, zwei nachlaufende */
#define MEMP_NUM_TCP_PCB_LISTEN    1
#define MEMP_NUM_TCP_SEG           24      /* MQTT bis 16, Modbus begrenzt sich selbst (MB_TCP_QUEUE) */
#define MEMP_NUM_UDP_PCB           3
#define MEMP_NUM_SYS_TIMEOUT       (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 1)      /* dazu der Zeitgeber des MQTT-Clients */
#define MEMP_NUM_PBUF              16
#define PBUF_POOL_SIZE             8
#define PBUF_POOL_BUFSIZE          512     /* grosse Rahmen liegen in mehreren Puffern */
#define MEM_ALIGNMENT              8
#define MEM_SIZE                   8192

#define MQTT_OUTPUT_RINGBUF_SIZE   1024
#define MQTT_VAR_HEADER_BUFFER_LEN 128
#define MQTT_REQ_MAX_IN_FLIGHT     26      /* unbestaetigt nach dem Verbinden: 3 Abos, "online", 14 Discovery, 3 LED-Zustaende, Sendeleistung, Messwerte, Bewegung, 2 Tasten */
#define MQTT_CYCLIC_TIMER_INTERVAL 1
#define MQTT_REQ_TIMEOUT           20      /* s bis zur Bestaetigung einer QoS-1-Nachricht */

/* Jedes TCP-Segment fuer eine bekannte Verbindung oder einen offenen Port, vor der Verarbeitung: Modbus ueber IPv6 nur aus der Nachbarschaft */
struct tcp_pcb;
signed char modbus_tcp_guard(const struct tcp_pcb *pcb);
#define LWIP_HOOK_TCP_INPACKET_PCB(pcb, hdr, optlen, opt1len, opt2, p) modbus_tcp_guard(pcb)

#define LWIP_NETIF_HOSTNAME        0
#define LWIP_NETIF_LINK_CALLBACK   0
#define LWIP_NETIF_STATUS_CALLBACK 0
#define LWIP_NETIF_TX_SINGLE_PBUF  1

#define LWIP_STATS                 1       /* Zaehler fuer Heap und Pools: Zeile "Netzpuffer" im Status */
#define LWIP_STATS_DISPLAY         0
#ifndef EDGE_LWIP_STATS                    /* alle uebrigen Zaehler nur fuer Host-Tests */
#define LINK_STATS                 0
#define ETHARP_STATS               0
#define IP_STATS                   0
#define ICMP_STATS                 0
#define UDP_STATS                  0
#define IP6_STATS                  0
#define ICMP6_STATS                0
#define ND6_STATS                  0
#define MLD6_STATS                 0
#define TCP_STATS                  0
#endif

#endif
