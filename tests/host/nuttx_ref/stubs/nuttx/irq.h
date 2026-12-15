/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz. Kein NuttX-Quelltext. */
#pragma once
typedef int irqstate_t;
#define enter_critical_section() 0
#define leave_critical_section(f) ((void)(f))
