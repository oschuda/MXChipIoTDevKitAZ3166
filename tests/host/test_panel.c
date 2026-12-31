/* test_panel.c - Tasten entprellen und Displayseiten waehlen (panel.c) */
#include <stdio.h>
#include "panel.h"

static int      g_pass, g_fail;
static panel_t  g_p;
static uint32_t g_now, g_a, g_b, g_draw;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("FAIL Zeile %d: %s\n", __LINE__, #c); } } while (0)

static void run(uint32_t keys, uint32_t ms)
{
    uint32_t i, e;

    for (i = 0; i < ms; i++) {
        g_now++;
        e = panel_step(&g_p, keys, g_now);
        g_a += (e & PANEL_A) != 0u; g_b += (e & PANEL_B) != 0u; g_draw += (e & PANEL_REDRAW) != 0u;
    }
}
static void press(uint32_t key, uint32_t ms) { run(key, ms); run(0u, 100u); }
static void fresh(uint32_t keys)
{
    g_now = 0xFFFFFC00u;                        /* die Zeit laeuft im Test ueber */
    g_a = g_b = g_draw = 0u;
    panel_init(&g_p, keys, g_now);
}

int main(void)
{
    uint32_t i;

    fresh(0u);
    CHECK(panel_page(&g_p) == 1u);
    press(PANEL_A, 100u); CHECK(panel_page(&g_p) == 2u && g_a == 1u && g_b == 0u && g_draw == 1u);
    press(PANEL_A, 100u); CHECK(panel_page(&g_p) == 1u && g_a == 2u);
    press(PANEL_B, 100u); CHECK(panel_page(&g_p) == 3u && g_b == 1u);
    press(PANEL_A, 100u); CHECK(panel_page(&g_p) == 2u);
    press(PANEL_B, 100u); CHECK(panel_page(&g_p) == 3u);
    press(PANEL_B, 100u); CHECK(panel_page(&g_p) == 1u && g_draw == 6u && g_a == 3u && g_b == 3u);

    fresh(0u);                                  /* mit IPv6 hat Taste A zwei Seiten */
    g_p.v6 = 1u;
    press(PANEL_A, 100u); CHECK(panel_page(&g_p) == 2u);
    press(PANEL_A, 100u); CHECK(panel_page(&g_p) == 4u);
    press(PANEL_A, 100u); CHECK(panel_page(&g_p) == 1u && g_draw == 3u);
    press(PANEL_A, 100u); press(PANEL_A, 100u); press(PANEL_B, 100u); CHECK(panel_page(&g_p) == 3u);
    press(PANEL_A, 100u); CHECK(panel_page(&g_p) == 2u);
    press(PANEL_A, 100u); g_p.v6 = 0u; CHECK(panel_page(&g_p) == 4u);                    /* inzwischen abgeschaltet */
    press(PANEL_A, 100u); CHECK(panel_page(&g_p) == 1u);
    g_p.v6 = 1u; press(PANEL_A, 100u); press(PANEL_A, 100u); run(0u, 30000u); CHECK(panel_page(&g_p) == 1u);
    press(PANEL_A, 100u); press(PANEL_A, 100u); press(PANEL_B, 1200u); CHECK(panel_page(&g_p) == 0u);
    press(PANEL_A, 100u); CHECK(panel_page(&g_p) == 1u);

    fresh(0u);                                  /* A wirkt beim Druecken, B beim Loslassen */
    run(PANEL_A, 29u); CHECK(g_a == 0u);
    run(PANEL_A, 5u);  CHECK(g_a == 1u && panel_page(&g_p) == 2u);
    run(0u, 100u);
    run(PANEL_B, 900u); CHECK(g_b == 1u && panel_page(&g_p) == 2u);
    run(0u, 100u); CHECK(panel_page(&g_p) == 3u);

    fresh(0u);                                  /* Prellen und Stoerspitzen */
    for (i = 0; i < 20u; i++) { run(PANEL_A, 5u); run(0u, 5u); }
    CHECK(g_a == 0u && g_draw == 0u);
    for (i = 0; i < 5u; i++) { run(PANEL_A, 3u); run(0u, 2u); }
    run(PANEL_A, 200u);
    for (i = 0; i < 5u; i++) { run(0u, 2u); run(PANEL_A, 3u); }
    run(0u, 100u);
    CHECK(g_a == 1u && panel_page(&g_p) == 2u);

    fresh(0u);                                  /* nach 30 s von selbst zurueck, jeder Druck beginnt neu */
    press(PANEL_A, 100u);
    run(0u, 25000u); press(PANEL_B, 100u); run(0u, 29000u); CHECK(panel_page(&g_p) == 3u);
    run(0u, 1000u); CHECK(panel_page(&g_p) == 1u && g_draw == 3u);
    run(0u, 60000u); CHECK(g_draw == 3u);

    fresh(0u);                                  /* B lang: aus und ein, ein Druck zaehlt einmal */
    press(PANEL_A, 100u);
    run(PANEL_B, 980u); CHECK(panel_page(&g_p) == 2u);
    run(PANEL_B, 100u); CHECK(panel_page(&g_p) == 0u && g_b == 1u);
    run(PANEL_B, 5000u); run(0u, 100u); CHECK(panel_page(&g_p) == 0u && g_b == 1u && g_draw == 2u);
    run(0u, 60000u); CHECK(panel_page(&g_p) == 0u);
    press(PANEL_B, 1200u); CHECK(panel_page(&g_p) == 1u);
    press(PANEL_B, 1200u); press(PANEL_A, 100u); CHECK(panel_page(&g_p) == 1u);        /* kurzer Druck weckt */
    press(PANEL_B, 1200u); press(PANEL_B, 100u); CHECK(panel_page(&g_p) == 1u);

    fresh(PANEL_A | PANEL_B);                   /* beim Start gedrueckt: nichts, bis sie losgelassen war */
    run(PANEL_A | PANEL_B, 5000u); run(0u, 100u); CHECK(g_a == 0u && g_b == 0u && g_draw == 0u && panel_page(&g_p) == 1u);
    press(PANEL_A, 100u); CHECK(g_a == 1u);
    fresh(0u); run(0xFCu, 1000u); CHECK(g_a == 0u && g_b == 0u && g_draw == 0u);        /* fremde Bits */
    press(PANEL_A | PANEL_B, 100u); CHECK(g_a == 1u && g_b == 1u && panel_page(&g_p) == 3u);
    printf("test_panel: %d Pruefungen, %d Fehler\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
