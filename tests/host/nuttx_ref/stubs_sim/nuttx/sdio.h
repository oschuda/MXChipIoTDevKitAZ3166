/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz (Lauf gegen den simulierten Chip). Kein NuttX-Quelltext. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define SDIO_CCCR_INTEN   4
#define SDIO_CCCR_IOABORT 6
#define CLOCK_IDMODE 0
#define CLOCK_SD_TRANSFER_4BIT 1
#define SDIO_ATTACH(d)    ((void)(d))
#define SDIO_CLOCK(d, c)  ((void)(d))
struct sdio_dev_s { int unused; };
int sdio_probe(struct sdio_dev_s *d);
int sdio_set_blocksize(struct sdio_dev_s *d, uint8_t fn, uint16_t n);
int sdio_enable_function(struct sdio_dev_s *d, uint8_t fn);
int sdio_enable_interrupt(struct sdio_dev_s *d, uint8_t fn);
int sdio_io_rw_direct(struct sdio_dev_s *d, bool wr, uint8_t fn, uint32_t addr, uint8_t in, uint8_t *out);
int sdio_io_rw_extended(struct sdio_dev_s *d, bool wr, uint8_t fn, uint32_t addr, bool inc,
                        uint8_t *buf, unsigned int blocklen, unsigned int nblocks);
