/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz. Kein NuttX-Quelltext. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <sys/types.h>
#define FAR
#define CODE
#define OK 0
#define ERROR (-1)
#define begin_packed_struct
#define end_packed_struct __attribute__((packed))
#define aligned_data(n) __attribute__((aligned(n)))
#ifndef container_of
#define container_of(p, t, m) ((t *)((char *)(p) - offsetof(t, m)))
#endif
