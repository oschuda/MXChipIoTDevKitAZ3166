/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz. Kein NuttX-Quelltext. */
#pragma once
#include <nuttx/compiler.h>
#include <nuttx/mutex.h>
typedef struct { int count; } sem_t;
int nxsem_post(sem_t *s);
int nxsem_trywait(sem_t *s);
int nxsem_get_value(sem_t *s, int *v);
int nxsem_wait_uninterruptible(sem_t *s);
int nxsem_tickwait_uninterruptible(sem_t *s, uint32_t ticks);
#define MSEC2TICK(ms) (ms)
