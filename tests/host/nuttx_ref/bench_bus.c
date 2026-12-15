/* bench_bus.c - "Bus" des Laufzeitvergleichs: nur eine Kopie, kein SDIO, keine Wartezeit. */
#include <string.h>
#include "bench.h"

uint8_t bench_sink[BENCH_BUF];
uint32_t bench_bytes, bench_regs;

void bench_bus_write(const uint8_t *p, uint32_t n) { memcpy(bench_sink, p, n); bench_bytes += n; }
void bench_bus_read(uint8_t *p, const uint8_t *from, uint32_t n) { memcpy(p, from, n); bench_bytes += n; }
void bench_bus_reg(void) { bench_regs++; }
