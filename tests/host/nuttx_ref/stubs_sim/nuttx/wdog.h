/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz (Lauf gegen den simulierten Chip). Kein NuttX-Quelltext. */
#pragma once
#include <stdint.h>
struct wdog_s { int unused; };
typedef uintptr_t wdparm_t;
static inline int wd_start(struct wdog_s *w, int t, void (*f)(wdparm_t), wdparm_t a) { (void)w; (void)t; (void)f; (void)a; return 0; }
static inline int wd_cancel(struct wdog_s *w) { (void)w; return 0; }
