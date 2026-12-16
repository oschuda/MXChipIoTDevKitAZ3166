/*
 * sys_lock_view.h - Anzeige des Zustands BCM_ST_LOCKED, C99, ohne Hardwarezugriff.
 *
 * Drei Wege, alle aus demselben Zustand:
 *   - LED (Benutzer-LED PC13): Blinkmuster, 2 Blitze je 2 s = Sperre nach Startfehlern, 3 Blitze = Sperre nach Ausfaellen
 *   - Konsole: eine Zeile je Wechsel (nicht je Durchlauf), nennt den Weg zur Freigabe
 *   - OLED: drei Zeilen zu hoechstens 21 Zeichen
 * Freigabe: Konsolenbefehl "entsperren" (edge_net_unlock). Keine automatische Freigabe.
 * Nur auf dem Host geprueft; wie die LED und das OLED auf dem Board aussehen, ist ungemessen.
 */
#ifndef SYS_LOCK_VIEW_H
#define SYS_LOCK_VIEW_H

#include "bcm_drv.h"

#define SYS_LV_LINE 22u                       /* 21 Zeichen + Ende */

typedef struct {
    uint8_t  seen;                            /* 0 = noch keine Meldung */
    uint8_t  locked;
    uint8_t  reason;                          /* bcm_lock_t */
} sys_lock_view_t;

void sys_lock_view_init(sys_lock_view_t *v);

/* Blinkmuster: 1 = LED an. Periode 2000 ms, Blitz 100 ms an, 200 ms Pause. Nicht gesperrt: immer 0. */
int  sys_lock_led(int locked, bcm_lock_t reason, uint32_t now_ms);

/* Bei jedem Durchlauf aufrufen. Gibt bei einem Wechsel eine Zeile mit puts aus. Liefert 1, wenn sich die Anzeige aenderte. */
int  sys_lock_view_update(sys_lock_view_t *v, bcm_state_t st, bcm_lock_t reason,
                          void (*puts)(void *, const char *), void *ctx);

/* OLED-Text, 3 Zeilen. Nicht gesperrt: alle leer. */
void sys_lock_text(int locked, bcm_lock_t reason, char lines[3][SYS_LV_LINE]);

#endif
