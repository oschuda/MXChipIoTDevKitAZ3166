/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz. Kein NuttX-Quelltext. */
#pragma once
#define ALIGN_UP(s, a) (((s) + ((a) - 1)) & ~((a) - 1))
