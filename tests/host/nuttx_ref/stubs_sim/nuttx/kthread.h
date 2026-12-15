/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz (Lauf gegen den simulierten Chip). Kein NuttX-Quelltext. */
#pragma once
int kthread_create(const char *name, int prio, int stack, int (*entry)(int, char **), char *const argv[]);
#define SEC2TICK(s) ((s) * 1000)
