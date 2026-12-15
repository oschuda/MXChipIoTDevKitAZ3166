/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz. Kein NuttX-Quelltext. */
#pragma once
typedef struct { int held; } mutex_t;
static inline int nxmutex_lock(mutex_t *m) { m->held++; return 0; }
static inline int nxmutex_unlock(mutex_t *m) { m->held--; return 0; }
