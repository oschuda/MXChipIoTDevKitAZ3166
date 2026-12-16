/* cc.h - Anpassung von lwIP an diese Umgebung (ARM und Host, GCC) */
#ifndef EDGE_LWIP_CC_H
#define EDGE_LWIP_CC_H

#include <stdint.h>

#define LWIP_NO_CTYPE_H   0
#define LWIP_NO_UNISTD_H  1
#define LWIP_TIMEVAL_PRIVATE 0

/* Beide liefert die Anwendung. edge_rand(): echter Zufall, auf dem Board der Zufallsgenerator des STM32F412. Er bestimmt
 * Portnummern, DNS-Kennungen und TCP-Anfangsnummern. edge_net_assert(): darf nicht zurueckkehren. */
uint32_t edge_rand(void);
void     edge_net_assert(const char *msg);

#define LWIP_RAND()             edge_rand()
#define LWIP_PLATFORM_ASSERT(x) edge_net_assert(x)
#define LWIP_PLATFORM_DIAG(x)   do { } while (0)

#endif
