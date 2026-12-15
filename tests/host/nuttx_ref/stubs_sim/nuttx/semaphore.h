/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz (Lauf gegen den simulierten Chip). Kein NuttX-Quelltext. */
#pragma once
#include_next <nuttx/semaphore.h>
int nxsem_init(sem_t *s, int shared, unsigned int v);
int nxsem_destroy(sem_t *s);
int nxmutex_init(mutex_t *m);
