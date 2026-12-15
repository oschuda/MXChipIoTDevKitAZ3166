/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz (Lauf gegen den simulierten Chip). Kein NuttX-Quelltext. */
#pragma once
#define up_udelay(us) ((void)(us))      /* unter 1 ms: im Simulator ohne Wirkung */
