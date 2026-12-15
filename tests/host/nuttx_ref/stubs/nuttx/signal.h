/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz. Kein NuttX-Quelltext. */
#pragma once
#include <stdlib.h>
/* Blockierendes Warten auf einen Puffer darf im Test nicht vorkommen. */
#define nxsched_usleep(us) abort()
