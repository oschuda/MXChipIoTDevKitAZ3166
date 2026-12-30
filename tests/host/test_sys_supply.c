/* test_sys_supply.c - Rechenteil der Versorgungsmessung (firmware/sys/sys_supply.c). Kein Board. */
#include <stdio.h>
#include <string.h>
#include "sys_supply.h"

static int g_fail, g_pass;
#define CHECK(c) do { if (c) g_pass++; else { if (g_fail++ < 40) printf("FAIL %s (Zeile %d)\n", #c, __LINE__); } } while (0)

int main(void)
{
    sys_supply_t s;
    uint32_t     i;

    memset(&s, 0, sizeof s);
    s.cal = 1500u;
    CHECK(supply_mv(&s, 0u) == 0u && supply_mv(&s, 1500u) == 3300u && supply_mv(&s, 1650u) == 3000u && supply_mv(&s, 4095u) == 1208u);
    CHECK(supply_recent(&s) == 0u);
    supply_second(&s);                                         /* noch nichts gemessen */
    CHECK(s.t == 1u && s.n == 0u && supply_recent(&s) == 0u);
    CHECK(supply_sample(&s, 1500u) == 1500u && supply_sample(&s, 1480u) == 1500u && supply_sample(&s, 1510u) == 1510u);
    CHECK(supply_recent(&s) == supply_mv(&s, 1510u));
    supply_second(&s);
    CHECK(s.top == 0u && s.all == 1510u && s.t_low == 2u && s.n == 1u && supply_recent(&s) == supply_mv(&s, 1510u));
    (void)supply_sample(&s, 1650u); supply_second(&s);         /* Einbruch in Sekunde 3 */
    (void)supply_sample(&s, 1500u);
    CHECK(supply_recent(&s) == 3000u);                         /* die vorige Sekunde zaehlt noch */
    supply_second(&s);
    CHECK(supply_recent(&s) == 3300u && s.all == 1650u && s.t_low == 3u);
    supply_second(&s);                                         /* Messung steht: der Wert bleibt, das Mittel auch */
    CHECK(supply_recent(&s) == 3300u && s.n == 3u && s.t == 5u && s.t_low == 3u);
    (void)supply_sample(&s, 1650u); supply_second(&s);         /* gleich tief: der erste Zeitpunkt bleibt */
    CHECK(s.t_low == 3u);
    for (i = 0u; i < 0x140000u; i++) { (void)supply_sample(&s, 1500u); supply_second(&s); }      /* 15 Tage: kein Ueberlauf */
    CHECK(s.n <= 0x80000u && s.sum / s.n >= 3299u && s.sum / s.n <= 3300u);
    printf("test_sys_supply: %d Pruefungen, %d Fehler\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
