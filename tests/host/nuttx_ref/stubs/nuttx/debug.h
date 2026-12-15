/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz. Kein NuttX-Quelltext. */
#pragma once
#include <stdlib.h>
#define wlerr(...)  do { } while (0)
#define wlwarn(...) do { } while (0)
#define wlinfo(...) do { } while (0)
#define ninfo(...)  do { } while (0)
#define DEBUGPANIC() abort()
#define DEBUGASSERT(x) do { if (!(x)) abort(); } while (0)
