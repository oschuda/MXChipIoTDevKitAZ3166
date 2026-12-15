/* Eigener Platzhalter fuer den Host-Bau der NuttX-Referenz (Lauf gegen den simulierten Chip). Kein NuttX-Quelltext. */
#pragma once
void bcmf_board_initialize(int minor);
void bcmf_board_power(int minor, bool power);
void bcmf_board_reset(int minor, bool reset);
void bcmf_board_setup_oob_irq(int minor, int (*func)(void *), void *arg);
