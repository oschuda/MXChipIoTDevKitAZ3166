/* test_led_ctl.c - gemeinsamer LED-Zustand (firmware/app/phase2/led_ctl.c): Befehle, Text, Unterschiede. Kein Board. */
#include <stdio.h>
#include <string.h>
#include "led_ctl.h"

static int g_fail, g_pass;
#define CHECK(n, c) do { if (c) g_pass++; else { g_fail++; printf("FAIL %s: %s (Zeile %d)\n", n, #c, __LINE__); } } while (0)

static int cmd(led_ctl_t *l, const char *name, const char *p)
{
    return led_ctl_command(l, name, (uint32_t)strlen(name), (const uint8_t *)p, (uint32_t)strlen(p));
}

int main(void)
{
    static const char *const no_switch[] = { "", "on", "On", "ONN", "ON ", " ON", "O", "OF", "OFFF", "1", "0", "TRUE", "255,0,0" };
    static const char *const no_color[] = { "", "256,0,0", "0,256,0", "0,0,256", "1,2", "1,2,", "1,2,3,", "1,2,3,4", "1, 2,3", " 1,2,3", "1,2,3 ", ",1,2",
                                            "1,,2", "01,2,3", "00,0,0", "1000,0,0", "-1,0,0", "+1,0,0", "a,b,c", "1;2;3", "ON", "1.5,0,0", "4294967297,0,0" };
    static const char *const no_name[] = { "", "use", "users", "USER", "farb", "farbe/", "wifi" };
    led_ctl_t l, o;
    char      t[LED_TEXT_MAX];
    uint32_t  i, k;

    led_ctl_init(&l);
    CHECK("Start", l.user == 0u && l.rgb == 0u && l.color[0] == 255u && l.color[1] == 255u && l.color[2] == 255u && l.taken == 0u);
    CHECK("gelb frei", cmd(&l, "rgb", "ON") == 0 && cmd(&l, "farbe", "1,2,3") == 0 && cmd(&l, "user", "on") == -1 && l.taken == 0u);
    led_ctl_init(&l);
    CHECK("gelb vergeben", cmd(&l, "user", "OFF") == 0 && l.taken == 1u && l.user == 0u);
    CHECK("gelb", cmd(&l, "user", "ON") == 0 && l.user == 1u && l.rgb == 0u && cmd(&l, "user", "OFF") == 0 && l.user == 0u);
    CHECK("Farbe schaltet nicht ein", cmd(&l, "farbe", "255,128,0") == 0 && l.rgb == 0u && l.color[0] == 255u && l.color[1] == 128u && l.color[2] == 0u);
    CHECK("RGB", cmd(&l, "rgb", "ON") == 0 && l.rgb == 1u && l.user == 0u);
    CHECK("aus vergisst die Farbe nicht", cmd(&l, "rgb", "OFF") == 0 && l.rgb == 0u && l.color[1] == 128u);
    l.user = l.rgb = 1u;
    o = l;
    for (i = 0; i < sizeof no_switch / sizeof no_switch[0]; i++) {
        CHECK(no_switch[i], cmd(&l, "user", no_switch[i]) == -1 && cmd(&l, "rgb", no_switch[i]) == -1 && memcmp(&l, &o, sizeof l) == 0);
    }
    for (i = 0; i < sizeof no_color / sizeof no_color[0]; i++) CHECK(no_color[i], cmd(&l, "farbe", no_color[i]) == -1 && memcmp(&l, &o, sizeof l) == 0);
    for (i = 0; i < sizeof no_name / sizeof no_name[0]; i++) CHECK("Name", cmd(&l, no_name[i], "OFF") == -1 && memcmp(&l, &o, sizeof l) == 0);
    CHECK("Nullbyte", led_ctl_command(&l, "user", 4u, (const uint8_t *)"OFF\0", 4u) == -1 && l.user == 1u);

    for (i = 0; i < 256u; i++) {                               /* Text und Befehl passen fuer jeden Wert zusammen */
        l.color[0] = (uint8_t)i; l.color[1] = (uint8_t)(255u - i); l.color[2] = (uint8_t)(i * 7u);
        k = led_ctl_text(&l, LED_IT_COLOR, t);
        led_ctl_init(&o);
        CHECK("Rundlauf", k == strlen(t) && k < LED_TEXT_MAX && cmd(&o, "farbe", t) == 0 && memcmp(o.color, l.color, 3u) == 0);
    }
    memset(l.color, 255, 3u);
    CHECK("Text", led_ctl_text(&l, LED_IT_COLOR, t) == 11u && strcmp(t, "255,255,255") == 0);
    CHECK("Text", led_ctl_text(&l, LED_IT_USER, t) == 2u && strcmp(t, "ON") == 0);
    l.rgb = 0u;
    CHECK("Text", led_ctl_text(&l, LED_IT_RGB, t) == 3u && strcmp(t, "OFF") == 0);
    CHECK("Namen", strcmp(led_ctl_name(LED_IT_USER), "user") == 0 && strcmp(led_ctl_name(LED_IT_RGB), "rgb") == 0 && strcmp(led_ctl_name(LED_IT_COLOR), "farbe") == 0);

    led_ctl_init(&l); o = l;
    CHECK("gleich", led_ctl_diff(&l, &o) == 0u);
    o.user = 1u; CHECK("Unterschied", led_ctl_diff(&l, &o) == 1u);
    o.rgb = 1u;  CHECK("Unterschied", led_ctl_diff(&l, &o) == 3u);
    o.color[2] = 0u; CHECK("Unterschied", led_ctl_diff(&l, &o) == 7u);
    led_ctl_off(&o); CHECK("beide aus", o.user == 0u && o.rgb == 0u && o.color[2] == 0u);
    printf("led_ctl: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail != 0;
}
