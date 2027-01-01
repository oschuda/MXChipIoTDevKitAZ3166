/* led_ctl.c - siehe led_ctl.h */
#include <string.h>
#include "led_ctl.h"

void led_ctl_init(led_ctl_t *l)
{
    l->user = l->rgb = l->taken = 0u;
    memset(l->color, 255, sizeof l->color);
}

void led_ctl_off(led_ctl_t *l) { l->user = l->rgb = 0u; }

uint32_t led_ctl_diff(const led_ctl_t *a, const led_ctl_t *b)
{
    return (a->user != b->user ? 1u << LED_IT_USER : 0u) | (a->rgb != b->rgb ? 1u << LED_IT_RGB : 0u) |
           (memcmp(a->color, b->color, sizeof a->color) != 0 ? 1u << LED_IT_COLOR : 0u);
}

const char *led_ctl_name(led_item_t it)
{
    return it == LED_IT_USER ? "user" : it == LED_IT_RGB ? "rgb" : "farbe";
}

static int parse_color(const uint8_t *p, uint32_t len, uint8_t out[3])
{
    uint32_t i, at = 0u, v, n;

    for (i = 0u; i < 3u; i++) {
        for (v = n = 0u; at < len && p[at] >= '0' && p[at] <= '9'; at++, n++) {
            if (n == 3u || (n == 1u && v == 0u)) {
                return 0;
            }
            v = v * 10u + (uint32_t)(p[at] - '0');
        }
        if (n == 0u || v > 255u) {
            return 0;
        }
        out[i] = (uint8_t)v;
        if (i < 2u && (at >= len || p[at++] != ',')) {
            return 0;
        }
    }
    return at == len;
}

int led_ctl_command(led_ctl_t *l, const char *name, uint32_t name_len, const uint8_t *p, uint32_t len)
{
    uint32_t   it;
    uint8_t    c[3], on;

    for (it = 0u; it < LED_ITEMS; it++) {
        const char *k = led_ctl_name((led_item_t)it);

        if (strlen(k) == name_len && memcmp(k, name, name_len) == 0) {
            break;
        }
    }
    if (it == LED_ITEMS) {
        return -1;
    }
    if (it == LED_IT_COLOR) {
        if (!parse_color(p, len, c)) {
            return -1;
        }
        memcpy(l->color, c, sizeof c);
        return 0;
    }
    if (len == 2u && memcmp(p, "ON", 2u) == 0) {
        on = 1u;
    } else if (len == 3u && memcmp(p, "OFF", 3u) == 0) {
        on = 0u;
    } else {
        return -1;
    }
    *(it == LED_IT_USER ? &l->user : &l->rgb) = on;
    if (it == LED_IT_USER) {
        l->taken = 1u;
    }
    return 0;
}

uint32_t led_ctl_text(const led_ctl_t *l, led_item_t it, char out[LED_TEXT_MAX])
{
    uint32_t i, n = 0u, v;

    if (it != LED_IT_COLOR) {
        strcpy(out, (it == LED_IT_USER ? l->user : l->rgb) != 0u ? "ON" : "OFF");
        return (uint32_t)strlen(out);
    }
    for (i = 0u; i < 3u; i++) {
        v = l->color[i];
        if (v >= 100u) {
            out[n++] = (char)('0' + v / 100u);
        }
        if (v >= 10u) {
            out[n++] = (char)('0' + v / 10u % 10u);
        }
        out[n++] = (char)('0' + v % 10u);
        if (i < 2u) {
            out[n++] = ',';
        }
    }
    out[n] = '\0';
    return n;
}
