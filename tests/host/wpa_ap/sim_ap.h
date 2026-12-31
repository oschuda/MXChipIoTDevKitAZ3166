/* sim_ap.h - Verbindet den Testrouter (wpa_ap.c) mit dem simulierten Chip (chip_sim.c): Ablauf, Wiederholungen, Stoerungen. */
#ifndef SIM_AP_H
#define SIM_AP_H

#include "chip_sim.h"
#include "wpa_ap.h"

typedef struct {
    chip_sim_t *s;
    wpa_ap_t    ap;
    /* Stoerungen */
    int      early_m1;                        /* Nachricht 1 vor den Meldungen des Chips */
    uint32_t lose_m1, lose_m2, lose_m3, lose_m4;      /* so viele gehen verloren */
    int      stop_after_m2;                   /* Router antwortet danach nicht mehr */
    int      tkip;                            /* Netzbeschreibung verlangt TKIP fuer die Gruppe */
    uint32_t group_ms;                        /* ungleich 0: so oft kommt ein neuer Gruppenschluessel */
    uint32_t again_ms;                        /* ungleich 0: so oft beginnt ein neuer Handschlag */
    /* Beobachtung */
    uint32_t seen_m4;                         /* Nachricht 4 war in der Luft, auch wenn sie verloren ging */
    uint32_t assocs, ptk_sets, gtk_sets, reinstalls, key_before_m4, sent_m1, sent_m3, groups, deauths;
    uint32_t old_sets;                        /* gesetzt wurde ein Schluessel, den der Router inzwischen schon abgeloest hat */
    /* Zustand */
    int      st;                              /* 0 aus, 2 wartet auf Nachricht 2, 4 auf Nachricht 4, 5 auf die Gruppenantwort, 9 fertig */
    uint32_t t, tries, t_group, t_again;
    uint8_t  tk[16], gtk[16];
    int      have_tk, have_gtk;
    struct { uint8_t k[16], index, rsc[6]; } was[8];         /* zuletzt vergebene Gruppenschluessel */
    uint8_t  was_tk[8][16];
    uint32_t was_n, was_tk_n;
    char     psk[64];
    uint8_t  pmk[32];
    uint32_t nonce;
} sim_ap_t;

void sim_ap_attach(sim_ap_t *a, chip_sim_t *s);      /* nach chip_sim_init(): loescht a und setzt die Rueckrufe */

#endif
