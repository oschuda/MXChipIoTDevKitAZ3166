#include "sys_lock_view.h"

void sys_lock_view_init(sys_lock_view_t *v) { v->seen = 0u; v->locked = 0u; v->reason = 0u; }

int sys_lock_led(int locked, bcm_lock_t reason, uint32_t now_ms)
{
    uint32_t p = now_ms % 2000u, flashes = reason == BCM_LOCK_UNSTABLE ? 3u : 2u, i;

    if (!locked) return 0;
    for (i = 0; i < flashes; i++) if (p >= i * 300u && p < i * 300u + 100u) return 1;
    return 0;
}

int sys_lock_view_update(sys_lock_view_t *v, bcm_state_t st, bcm_lock_t reason,
                         void (*puts)(void *, const char *), void *ctx)
{
    uint8_t locked = st == BCM_ST_LOCKED, r = locked ? (uint8_t)reason : 0u;

    if (v->seen && v->locked == locked && v->reason == r) return 0;
    if (locked && puts != 0)
        puts(ctx, r == BCM_LOCK_UNSTABLE ? "WLAN gesperrt: zu viele Ausfaelle. Freigabe: entsperren\r\n"
                                         : "WLAN gesperrt: Start scheiterte mehrfach. Freigabe: entsperren\r\n");
    else if (!locked && v->seen && v->locked && puts != 0)
        puts(ctx, "WLAN-Sperre aufgehoben\r\n");
    v->seen = 1u; v->locked = locked; v->reason = r;
    return 1;
}

static void copy(char *d, const char *s)
{
    uint32_t i = 0;

    while (s[i] != '\0' && i + 1u < SYS_LV_LINE) { d[i] = s[i]; i++; }
    d[i] = '\0';
}

void sys_lock_text(int locked, bcm_lock_t reason, char lines[3][SYS_LV_LINE])
{
    copy(lines[0], ""); copy(lines[1], ""); copy(lines[2], "");
    if (!locked) return;
    copy(lines[0], "WLAN GESPERRT");
    copy(lines[1], reason == BCM_LOCK_UNSTABLE ? "Zu viele Ausfaelle" : "Start fehlgeschlagen");
    copy(lines[2], "Konsole: entsperren");
}
