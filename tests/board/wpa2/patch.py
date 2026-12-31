"""Baut in eine Kopie des Quellbaums eine Zeitmessung der eigenen WPA2-Anmeldung ein (nur fuer den Versuch am Board, Stufe B4).

    cp -r firmware /tmp/x/firmware; python3 tests/board/wpa2/patch.py /tmp/x [falsch]

"falsch": Die ersten beiden Anmeldungen benutzen ein absichtlich falsches Kennwort (nur im RAM), danach gilt das richtige.
180 s nach dem Start trennt der Treiber einmal selbst, um das erneute Verbinden ohne neues Rechnen zu messen.

"status" zeigt dann zusaetzlich "WPA2-Zeit:" in Mikrosekunden (DWT-Zaehler, 16 MHz).
"""
import sys

R = sys.argv[1]


def sub(p, prs):
    s = open(R + p, encoding="utf-8", newline="").read().replace("\r\n", "\n")
    for a, b in prs:
        assert s.count(a) == 1, (p, a[:60], s.count(a))
        s = s.replace(a, b)
    open(R + p, "w", encoding="utf-8", newline="").write(s)


sub("/firmware/drivers/bcm43362/bcm_drv.c", [
    ("/* --- Anfragen: Reihenfolge = Ablauf --- */\n", """/* 0 PMK-Schritt max, 1 PMK Summe, 2 N1, 3 N3, 4 Gruppe, 5 N1 bis N2 draussen, 6 N3 bis N4 draussen, 7 Beginn, 8 N3 bis Schluessel gesetzt */
uint32_t g_wz[9];
#define CYC (*(volatile uint32_t *)0xE0001004u)
/* --- Anfragen: Reihenfolge = Ablauf --- */
"""),
    ("    bits = wpa2_rx(&d->wpa, d->buf + at, n, d->eap, &len);\n", """    g_wz[7] = CYC;
    bits = wpa2_rx(&d->wpa, d->buf + at, n, d->eap, &len);
    if (bits != 0u) g_wz[d->wpa.last == 1u ? 2 : d->wpa.last == 3u ? 3 : 4] = CYC - g_wz[7];
"""),
    ("            if (n > 0 && send_buf(d, (uint32_t)n) == 0) {\n                d->eap_len = 0u;\n",
     "            if (n > 0 && send_buf(d, (uint32_t)n) == 0) {\n                d->eap_len = 0u;\n                if (d->wpa.last != 5u) g_wz[d->wpa.last == 1u ? 5 : 6] = CYC - g_wz[7];\n"),
    ("        d->keyed = 1u;\n        d->state = BCM_ST_UP;\n        d->join_rc = 0;\n",
     "        d->keyed = 1u;\n        g_wz[8] = CYC - g_wz[7];\n        d->state = BCM_ST_UP;\n        d->join_rc = 0;\n"),
    ("        d->pmk = (uint8_t)(1 + wpa2_pmk_step(&d->wpa, BCM_PMK_ROUNDS));\n", """        *(volatile uint32_t *)0xE000EDFCu |= 1u << 24;
        *(volatile uint32_t *)0xE0001000u |= 1u;
        uint32_t t = CYC;
        d->pmk = (uint8_t)(1 + wpa2_pmk_step(&d->wpa, BCM_PMK_ROUNDS));
        t = CYC - t;
        if (d->pmk_steps == 1u) g_wz[0] = g_wz[1] = 0u;
        if (t > g_wz[0]) g_wz[0] = t;
        g_wz[1] += t / 16u;
"""),
])
sub("/firmware/sys/sys_netapp.c", [
    ("static void put_wpa(sys_netapp_t *a)\n", "extern uint32_t g_wz[9];\nstatic void put_wpa(sys_netapp_t *a)\n"),
    ("d->pmk_steps } };\n\n    PAIRS(a, t);\n", """d->pmk_steps } };
    const pair_t     z[] = { { "WPA2-Zeit: PMK-Schritt ", g_wz[0] / 16u }, { " PMK ", g_wz[1] }, { " N1 ", g_wz[2] / 16u }, { " N3 ", g_wz[3] / 16u },
                             { " Gruppe ", g_wz[4] / 16u }, { " N1-N2 ", g_wz[5] / 16u }, { " N3-N4 ", g_wz[6] / 16u }, { " N3-verbunden ", g_wz[8] / 16u } };

    PAIRS(a, t);
    PAIRS(a, z);
"""),
])
sub("/firmware/app/config/edge_version.h", [('"0.9.0"', '"0.9.0-messung"')])

if len(sys.argv) > 2 and sys.argv[2] == "falsch":
    sub("/firmware/drivers/bcm43362/bcm_drv.c", [
        ("int bcm_drv_join(bcm_drv_t *d, const char *ssid, const char *psk)\n{\n", """static int join_echt(bcm_drv_t *d, const char *ssid, const char *psk);
int bcm_drv_join(bcm_drv_t *d, const char *ssid, const char *psk)
{
    static uint8_t mal;
    char f[65];
    int r;
    if (psk == NULL || strlen(psk) > 63u || mal >= 2u) return join_echt(d, ssid, psk);
    memcpy(f, psk, strlen(psk) + 1u);
    f[0] = f[0] == 'x' ? 'y' : 'x';
    r = join_echt(d, ssid, f);
    if (r == 0) mal++;
    sys_wipe(f, sizeof f);
    return r;
}
static int join_echt(bcm_drv_t *d, const char *ssid, const char *psk)
{
"""),
        ("    if (d->pmk == 1u) {                         /* laeuft neben dem Chipstart her */\n", """    {
        static uint8_t weg;
        if (!weg && now_ms > 180000u && d->state == BCM_ST_UP) { weg = 1u; bcm_drv_leave(d); }
    }
    if (d->pmk == 1u) {                         /* laeuft neben dem Chipstart her */
"""),
    ])
