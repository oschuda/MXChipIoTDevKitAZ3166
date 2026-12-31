/* panel.c - siehe panel.h */
#include <string.h>
#include "panel.h"

void panel_init(panel_t *p, uint32_t keys, uint32_t now_ms)
{
    memset(p, 0, sizeof *p);
    p->raw = p->down = (uint8_t)(keys & (PANEL_A | PANEL_B));
    p->page = 1u;
    p->used = 1u;
    p->t_raw[0] = p->t_raw[1] = p->t_page = now_ms;
}

uint32_t panel_page(const panel_t *p) { return p->off ? 0u : p->page; }

/* Kurzer Druck: page ist die Seite dieser Taste */
static uint32_t choose(panel_t *p, uint8_t page, uint32_t now_ms)
{
    p->page = p->off || p->page == page ? 1u : page;
    p->off = 0u;
    p->t_page = now_ms;
    return PANEL_REDRAW;
}

uint32_t panel_step(panel_t *p, uint32_t keys, uint32_t now_ms)
{
    uint32_t ev = 0u, i;

    for (i = 0u; i < 2u; i++) {
        uint8_t bit = (uint8_t)(1u << i);

        if (((p->raw ^ keys) & bit) != 0u) {
            p->raw ^= bit;
            p->t_raw[i] = now_ms;
        } else if (((p->raw ^ p->down) & bit) != 0u && now_ms - p->t_raw[i] >= PANEL_BOUNCE_MS) {
            p->down ^= bit;
            if ((p->down & bit) != 0u) {
                ev |= bit;
                if (bit == PANEL_A) {
                    ev |= choose(p, p->page == 4u || (p->page == 2u && p->v6 != 0u) ? 4u : 2u, now_ms);
                } else {
                    p->used = 0u;
                    p->t_b = now_ms;
                }
            } else if (bit == PANEL_B && !p->used) {        /* erst beim Loslassen: Es koennte ein langer Druck werden */
                p->used = 1u;
                ev |= choose(p, 3u, now_ms);
            }
        }
    }
    if ((p->down & PANEL_B) != 0u && !p->used && now_ms - p->t_b >= PANEL_LONG_MS) {
        p->used = 1u;
        p->off ^= 1u;
        p->page = 1u;
        ev |= PANEL_REDRAW;
    }
    if (p->page != 1u && now_ms - p->t_page >= PANEL_BACK_MS) {
        p->page = 1u;
        ev |= PANEL_REDRAW;
    }
    return ev;
}
