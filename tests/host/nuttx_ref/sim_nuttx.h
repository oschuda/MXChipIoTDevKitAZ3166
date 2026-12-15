/* sim_nuttx.h - unveraenderter NuttX-Treiber gegen den simulierten Chip, ohne NuttX-Typen. */
#ifndef SIM_NUTTX_H
#define SIM_NUTTX_H

#include "chip_sim.h"

/* Legt den Treiber an. fw und nvram: lesbar bis zur naechsten 64-Byte-Grenze (NuttX liest so weit). */
int nx_create(chip_sim_t *s, const uint8_t *fw, uint32_t fw_len, const uint8_t *nv, uint32_t nv_len);
int nx_start(void);                                     /* Chipstart, Grundeinstellungen, Funk ein */
void nx_stop(void);
int nx_join(const char *ssid, const char *psk);         /* WPA2-PSK, AES; 0 = verbunden */
int nx_carrier(void);
uint32_t nx_now(void);

#endif
