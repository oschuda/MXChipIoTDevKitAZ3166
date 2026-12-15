/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz (Lauf gegen den simulierten Chip). Kein NuttX-Quelltext. */
#pragma once
#include <net/if.h>
#include <net/ethernet.h>
#include <linux/wireless.h>
#define IFHWADDRLEN 6
#undef  IW_EV_LEN
#define IW_EV_LEN(f) (offsetof(struct iw_event, u) + sizeof(((union iwreq_data *)0)->f))
struct net_driver_s { union { struct ether_addr ether; } d_mac; int carrier; };
static inline void netdev_carrier_on(struct net_driver_s *d)  { d->carrier = 1; }
static inline void netdev_carrier_off(struct net_driver_s *d) { d->carrier = 0; }
