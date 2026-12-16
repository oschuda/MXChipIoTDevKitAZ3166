/*
 * test_sim_nuttx.c - Prueft den simulierten Chip mit einem fremden Treiber: Der unveraenderte
 * NuttX-Treiber muss dort ohne Regelverstoss starten und verbinden. Danach wird der eigene
 * Treiber bcm_drv.c am gleichen Simulator verglichen. Kein echter Chip, kein Funk.
 */
#include <stdio.h>
#include <string.h>
#include "bcm_drv.h"
#include "chip_sim.h"
#include "sim_nuttx.h"

#define FW_LEN 213732u
#define NV_LEN 741u
#define SSID   "TESTNETZ"
#define PSK    "testpass123"

static int g_fail, g_pass;

#define CHECK(cond) do { \
    if (cond) { g_pass++; } else { g_fail++; printf("FAIL %s (Zeile %d)\n", #cond, __LINE__); } \
} while (0)

static uint8_t    g_fw[FW_LEN];
static uint8_t    g_nv[NV_LEN];
static chip_sim_t g_ref;
static chip_sim_t g_own;
static bcm_drv_t  g_d;
static uint32_t   g_now = 1000u;

static void setup(chip_sim_t *s)
{
    chip_sim_init(s);
    s->fw = g_fw;
    s->fw_len = FW_LEN;
    s->nvram = g_nv;
    s->nvram_len = NV_LEN;
    s->ap_ssid = SSID;
    s->ap_psk = PSK;
}

static void own_until(bcm_state_t st)
{
    uint32_t t;

    for (t = 0; t < 8000u && g_d.state != st; t++) {
        g_now++;
        chip_sim_time(&g_own, g_now);
        bcm_drv_step(&g_d, g_now);
        bcm_drv_step(&g_d, g_now);
    }
}

static void show(const char *n, const chip_sim_t *s)
{
    printf("  %-14s: %lu Buszugriffe, %lu Anfragen, %lu Verstoesse%s%s\n", n, (unsigned long)s->ops,
           (unsigned long)s->requests, (unsigned long)s->violations, s->violations != 0u ? ", erster: " : "", s->what);
}

static void compare_trace(void)
{
    uint32_t i, k;

    /* Gewollter Unterschied: Der eigene Treiber setzt und liest Land und Sendeleistung, bevor er den Funk
     * einschaltet, und liest die Leistung danach noch einmal. NuttX schaltet den Funk ohne beides ein, setzt das
     * Land erst danach, falls eines eingestellt ist, und die Leistung nie. */
    CHECK(g_ref.trace_n == 16u && g_own.trace_n == 21u);
    CHECK(g_ref.trace[8].cmd == 2u && g_own.trace[12].cmd == 2u);
    CHECK(strcmp(g_own.trace[8].name, "country") == 0 && g_own.trace[8].set == 1u && g_own.trace[8].len == 4u);
    CHECK(strcmp(g_own.trace[9].name, "country") == 0 && g_own.trace[9].set == 0u && g_own.trace[9].len == 4u);
    for (i = 10u; i <= 13u; i++) {
        CHECK(i == 12u || (strcmp(g_own.trace[i].name, "qtxpower") == 0 && g_own.trace[i].set == (i == 10u) && g_own.trace[i].len == 4u));
    }
    CHECK(g_ref.radio_no_country == 1u && g_own.radio_no_country == 0u);
    CHECK(g_ref.radio_no_limit == 1u && g_own.radio_no_limit == 0u);
    for (i = 0; i < g_ref.trace_n && i + 5u < g_own.trace_n; i++) {
        k = i < 8u ? i : i == 8u ? 12u : i + 5u;                /* passende Anfrage des eigenen Treibers */
        uint32_t n = g_ref.trace[i].len < 80u ? g_ref.trace[i].len : 80u;
        int      same = g_ref.trace[i].cmd == g_own.trace[k].cmd && g_ref.trace[i].set == g_own.trace[k].set &&
                        g_ref.trace[i].len == g_own.trace[k].len && strcmp(g_ref.trace[i].name, g_own.trace[k].name) == 0;

        if (strcmp(g_ref.trace[i].name, "event_msgs") == 0) {
            n = 0u;                             /* NuttX abonniert mehr Ereignisse (Scan, Auth, Assoc, ...) */
        } else if (g_ref.trace[i].cmd == 26u) {
            n = 4u + (uint32_t)strlen(SSID);    /* dahinter steht bei NuttX nicht gesetzter Speicher */
        }
        same = same && memcmp(g_ref.trace[i].data, g_own.trace[k].data, n) == 0;
        if (!same) {
            printf("  Anfrage %lu ungleich: NuttX %lu %s (%lu), eigen %lu %s (%lu)\n", (unsigned long)i,
                   (unsigned long)g_ref.trace[i].cmd, g_ref.trace[i].name, (unsigned long)g_ref.trace[i].len,
                   (unsigned long)g_own.trace[k].cmd, g_own.trace[k].name, (unsigned long)g_own.trace[k].len);
        }
        CHECK(same);
    }
    for (i = 0; i < 17u; i++) {                 /* was der eigene Treiber abonniert, abonniert NuttX auch */
        CHECK((g_own.evmask[i] & ~g_ref.evmask[i]) == 0);
    }
}

int main(void)
{
    static uint8_t ram_ref[SIM_RAM];
    bcm_bus_t    b = { &g_own, chip_sim_power, chip_sim_enumerate, chip_sim_write, chip_sim_read, chip_sim_irq };
    bcm_config_t c;
    uint32_t     i, s = 0x43362u, t;

    for (i = 0; i < FW_LEN + NV_LEN; i++) {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        if (i < FW_LEN) g_fw[i] = (uint8_t)(s >> 9); else g_nv[i - FW_LEN] = (uint8_t)(s >> 9);
    }

    /* NuttX: Start und Join */
    setup(&g_ref);
    CHECK(nx_create(&g_ref, g_fw, FW_LEN, g_nv, NV_LEN) == 0);
    t = nx_now();
    CHECK(nx_start() == 0);
    CHECK(g_ref.boots == 1u && g_ref.mail_acks >= 1u);
    printf("  NuttX bereit nach %lu ms simuliert\n", (unsigned long)(nx_now() - t));
    CHECK(nx_join(SSID, PSK) == 0 && nx_carrier() == 1);
    show("NuttX", &g_ref);
    CHECK(g_ref.violations == 0u);

    /* eigener Treiber: gleicher Ablauf */
    setup(&g_own);
    memset(&c, 0, sizeof c);
    c.fw = g_fw;
    c.fw_len = FW_LEN;
    c.nvram = g_nv;
    c.nvram_len = NV_LEN;
    c.oob_irq = 1u;
    memcpy(c.country, "DE", 3u);
    c.tx_dbm = 10;
    CHECK(bcm_drv_init(&g_d, &b, &c) == 0 && bcm_drv_join(&g_d, SSID, PSK) == 0);
    own_until(BCM_ST_UP);
    CHECK(bcm_drv_is_up(&g_d));
    show("eigener Treiber", &g_own);
    CHECK(g_own.violations == 0u);

    /* Vergleich */
    compare_trace();
    memcpy(ram_ref, g_ref.ram, SIM_RAM);
    CHECK(memcmp(ram_ref, g_own.ram, SIM_RAM) == 0);            /* gesamtes Chip-RAM samt NVRAM und Laengenwort */
    CHECK(memcmp(g_ref.ioctl, g_own.ioctl, sizeof g_ref.ioctl) == 0 &&
          memcmp(g_ref.reset, g_own.reset, sizeof g_ref.reset) == 0);
    CHECK(g_ref.hostmask == g_own.hostmask && g_ref.funcmask == g_own.funcmask);
    CHECK(g_ref.f0[2] == g_own.f0[2] && g_ref.f0[4] == g_own.f0[4] && g_ref.f0[0xF2] == g_own.f0[0xF2]);
    CHECK(memcmp(g_ref.blk, g_own.blk, sizeof g_ref.blk) == 0);

    /* gleiche Fehlerpfade in beiden Treibern */
    g_ref.ap_psk = g_own.ap_psk = "anderespass";
    CHECK(nx_join(SSID, PSK) != 0);
    CHECK(bcm_drv_join(&g_d, SSID, PSK) == 0);
    own_until(BCM_ST_READY);
    own_until(BCM_ST_FAILED);                                   /* 8 s laufen lassen */
    CHECK(bcm_drv_join_status(&g_d) == -1 && g_d.state == BCM_ST_READY);
    g_ref.ap_psk = g_own.ap_psk = PSK;
    g_ref.ap_ssid = g_own.ap_ssid = "ANDERESNETZ";
    CHECK(nx_join(SSID, PSK) != 0);
    CHECK(bcm_drv_join(&g_d, SSID, PSK) == 0);
    own_until(BCM_ST_FAILED);
    CHECK(bcm_drv_join_status(&g_d) == -1 && g_d.state == BCM_ST_READY);
    g_ref.ap_ssid = g_own.ap_ssid = SSID;
    CHECK(nx_join(SSID, PSK) == 0);
    CHECK(bcm_drv_join(&g_d, SSID, PSK) == 0);
    own_until(BCM_ST_UP);
    CHECK(bcm_drv_is_up(&g_d));

    g_ref.drop_at = g_ref.requests + 1u;                        /* verlorene Antwort: beide wiederholen */
    g_own.drop_at = g_own.requests + 1u;
    g_ref.drop_n = g_own.drop_n = 1u;
    i = g_ref.requests;
    CHECK(nx_join(SSID, PSK) == 0 && g_ref.requests == i + 8u);
    i = g_own.requests;
    CHECK(bcm_drv_join(&g_d, SSID, PSK) == 0);
    own_until(BCM_ST_UP);
    CHECK(bcm_drv_is_up(&g_d) && g_own.requests == i + 8u);

    nx_stop();                                                  /* Neustart: kaputter Upload */
    g_ref.corrupt_ram_write = 3;
    CHECK(nx_start() != 0);
    g_ref.corrupt_ram_write = 0;
    CHECK(nx_start() == 0 && nx_join(SSID, PSK) == 0);
    nx_stop();                                                  /* Gegenfall: Kerne laufen nach dem Einschalten */
    g_ref.cores_running = 1;
    CHECK(nx_start() == 0 && nx_join(SSID, PSK) == 0);
    CHECK(g_ref.violations == 0u && g_own.violations == 0u);
    show("NuttX", &g_ref);
    show("eigener Treiber", &g_own);

    printf("sim_nuttx: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
    return g_fail != 0;
}
