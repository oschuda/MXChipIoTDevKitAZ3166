/*
 * panel.h - Tasten A und B: entprellen, zaehlen, Displayseite waehlen. C99, ohne Hardwarezugriff.
 *
 * Seite 1 Sensorwerte, Seite 2 Netzwerk (Taste A), Seite 3 Geraet (Taste B). Dieselbe Taste noch einmal oder 30 s ohne Druck: Seite 1.
 * Mit IPv6 zeigt Taste A nach Seite 2 erst Seite 4 (IPv6-Adressen).
 * B lang: Display aus oder ein. Ist es aus, schaltet auch jeder kurze Druck es wieder ein. Tasten loesen sonst nichts am Board aus.
 */
#ifndef PANEL_H
#define PANEL_H

#include <stdint.h>

#define PANEL_A         0x01u           /* Tastenmaske: 1 = gedrueckt. Zugleich Ereignis "neu gedrueckt" */
#define PANEL_B         0x02u
#define PANEL_REDRAW    0x04u           /* Ereignis: Seite hat gewechselt */
#define PANEL_BOUNCE_MS 30u
#define PANEL_LONG_MS   1000u
#define PANEL_BACK_MS   30000u

typedef struct {
    uint8_t  raw, down;                 /* roher und entprellter Zustand */
    uint8_t  page;                      /* 1 bis 4 */
    uint8_t  v6;                        /* setzt der Aufrufer: 1 = Seite 4 anbieten */
    uint8_t  off;                       /* 1 = Display aus */
    uint8_t  used;                      /* B: Dieser Druck ist schon verbraucht */
    uint32_t t_raw[2], t_b, t_page;
} panel_t;

/* keys: Zustand beim Start. Eine dann schon gedrueckte Taste zaehlt erst nach dem Loslassen. */
void     panel_init(panel_t *p, uint32_t keys, uint32_t now_ms);
/* In jedem Durchlauf. Liefert PANEL_*-Ereignisse. */
uint32_t panel_step(panel_t *p, uint32_t keys, uint32_t now_ms);
/* 0 = Display aus, sonst Seite 1 bis 4 */
uint32_t panel_page(const panel_t *p);

#endif
