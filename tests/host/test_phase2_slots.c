/*
 * test_phase2_slots.c - die vier Displayzeilen aus dem unveraenderten phase2_slots.c auf dem Host.
 * Sensoren, Adresse und Display sind nachgestellt. Kein Board.
 */
#include <stdio.h>
#include <string.h>

#include "phase2_slots.h"
#include "oled.h"
#include "HTS221_driver.h"
#include "LSM6DSL_acc_gyro_driver.h"
#include "ip_port.h"

static int g_pass, g_fail;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("FAIL Zeile %d: %s  [%s]\n", __LINE__, #c, g_line[0]); } } while (0)

static char     g_line[4][32];
static int16_t  g_a[3], g_g[3];
static int      g_gyr_rc, g_lps_rc, g_on = 1;
static uint32_t g_lps_reads;
static uint32_t g_now, g_frames;
static int      g_hts_rc, g_acc_rc, g_mag_rc, g_addr, g_too_long;
static int16_t  g_t;
static uint16_t g_h;
static phase2_t g_p;

void oled_clear(void) { memset(g_line, 0, sizeof g_line); }
void oled_text(uint8_t row, const char *s)
{
    if (row % 2u != 0u || row > 6u || strlen(s) > OLED_COLS) { g_too_long++; return; }     /* der echte Treiber schneidet dort ab */
    strcpy(g_line[row / 2u], s);
}
void oled_show(void) { g_frames++; }

HTS221_Error_et HTS221_Get_Measurement(void *h, uint16_t *hum, int16_t *t) { (void)h; *hum = g_h; *t = g_t; return g_hts_rc ? HTS221_ERROR : HTS221_OK; }
HTS221_Error_et HTS221_Set_BduMode(void *h, HTS221_State_et s) { (void)h; (void)s; return HTS221_OK; }
HTS221_Error_et HTS221_Set_Odr(void *h, HTS221_Odr_et o) { (void)h; (void)o; return HTS221_OK; }
HTS221_Error_et HTS221_Activate(void *h) { (void)h; return HTS221_OK; }
mems_status_t LSM6DSL_ACC_GYRO_GetRawAccData(void *h, u8_t *b) { (void)h; memcpy(b, g_a, 6); return g_acc_rc ? MEMS_ERROR : MEMS_SUCCESS; }
mems_status_t LSM6DSL_ACC_GYRO_GetRawGyroData(void *h, u8_t *b) { (void)h; memcpy(b, g_g, 6); return g_gyr_rc ? MEMS_ERROR : MEMS_SUCCESS; }
mems_status_t LSM6DSL_ACC_GYRO_W_FS_G(void *h, LSM6DSL_ACC_GYRO_FS_G_t v) { (void)h; (void)v; return MEMS_SUCCESS; }
mems_status_t LSM6DSL_ACC_GYRO_W_ODR_G(void *h, LSM6DSL_ACC_GYRO_ODR_G_t v) { (void)h; (void)v; return MEMS_SUCCESS; }
void oled_power(int on) { g_on = on; }
static int lps_wr(void *c, uint8_t reg, uint8_t v) { (void)c; (void)reg; (void)v; return g_lps_rc; }
static int lps_rd(void *c, uint8_t reg, uint8_t *b, uint32_t n)
{
    static const uint8_t v[4] = { 1u, 0x00u, 0x54u, 0x3Fu };                 /* 1013,25 hPa */
    (void)c; g_lps_reads++;
    if (n == 1u) b[0] = reg == 0x0Fu ? 0xB1u : 0u; else memcpy(b, v, 4u);
    return g_lps_rc;
}
static void pages(void *c, uint32_t page, char l[4][22])
{
    unsigned i;
    CHECK(c == &g_p);
    for (i = 0; i < 4u; i++) (void)snprintf(l[i], 22u, "Seite %u Zeile %u xxxxx", (unsigned)page, i);
}
mems_status_t LSM6DSL_ACC_GYRO_W_BDU(void *h, LSM6DSL_ACC_GYRO_BDU_t v) { (void)h; (void)v; return MEMS_SUCCESS; }
mems_status_t LSM6DSL_ACC_GYRO_W_FS_XL(void *h, LSM6DSL_ACC_GYRO_FS_XL_t v) { (void)h; (void)v; return MEMS_SUCCESS; }
mems_status_t LSM6DSL_ACC_GYRO_W_ODR_XL(void *h, LSM6DSL_ACC_GYRO_ODR_XL_t v) { (void)h; (void)v; return MEMS_SUCCESS; }
int32_t lis2mdl_magnetic_raw_get(const stmdev_ctx_t *c, int16_t *v) { (void)c; v[0] = v[1] = v[2] = -32768; return g_mag_rc; }
int32_t lis2mdl_block_data_update_set(const stmdev_ctx_t *c, uint8_t v) { (void)c; (void)v; return 0; }
int32_t lis2mdl_data_rate_set(const stmdev_ctx_t *c, lis2mdl_odr_t v) { (void)c; (void)v; return 0; }
int32_t lis2mdl_operating_mode_set(const stmdev_ctx_t *c, lis2mdl_md_t v) { (void)c; (void)v; return 0; }

int  ip_port_has_addr(void) { return g_addr; }
void ip_port_addr(uint8_t ip[4]) { ip[0] = 192u; ip[1] = 168u; ip[2] = 178u; ip[3] = 123u; }

static uint32_t now(void *c) { (void)c; return g_now; }

static void start(void)
{
    static const app_clock_t k = { now, 0 };

    static const lps22_io_t io = { lps_wr, lps_rd, NULL };

    memset(&g_p, 0, sizeof g_p);
    lps22_init(&g_p.lps, &io); g_p.page_text = pages; g_p.page_ctx = &g_p; g_lps_rc = g_gyr_rc = 0;
    g_hts_rc = g_acc_rc = g_mag_rc = 0; g_t = 215; g_h = 450u; g_addr = 1;
    phase2_start(&g_p, &k);
    g_p.tag = "BI"; g_p.link = "MQ";
    g_a[0] = -200; g_a[1] = 500; g_a[2] = 16400;
}
static void frame(void)                                                      /* bis das Display einmal neu gezeichnet ist */
{
    uint32_t n = g_frames, i;

    for (i = 0; i < 4000u && g_frames == n; i++) { g_now++; (void)app_step(&g_p.app); }
    CHECK(g_frames == n + 1u);
}

int main(void)
{
    static const char *const tags[] = { "MQ", "MB", "BI", "--" };
    static char ov[3][22];
    char want[32];
    unsigned i;

    for (i = 0; i < 4u; i++) {                                               /* alle Kuerzel, Stellen 20 und 21 */
        start(); g_p.tag = tags[i]; frame();
        (void)snprintf(want, sizeof want, "T 21.5C H 45.0%%    %s", tags[i]);
        CHECK(strcmp(g_line[0], want) == 0 && strlen(g_line[0]) == 21u);
        CHECK(strcmp(g_line[3], "--- hPa #0") == 0);                         /* der erste Rahmen richtet den Sensor nur ein */
        frame(); CHECK(strcmp(g_line[3], "1013.3 hPa #1") == 0);
    }
    for (i = 0; i < 4u; i++) {                                               /* Zeile 2: verbundene Protokolle, unabhaengig von Zeile 1 */
        start(); g_p.link = tags[i]; frame();
        (void)snprintf(want, sizeof want, "ACC %d %d %d", (int)app_accel_mg(-200), (int)app_accel_mg(500), (int)app_accel_mg(16400));
        CHECK(strncmp(g_line[1], want, strlen(want)) == 0 && g_line[1][strlen(want)] == ' ');
        CHECK(strlen(g_line[1]) == 21u && strcmp(g_line[1] + 19, tags[i]) == 0);
        CHECK(strcmp(g_line[0], "T 21.5C H 45.0%    BI") == 0 && strncmp(g_line[2], "MAG ", 4u) == 0);
    }
    start(); g_a[0] = -16400; g_a[1] = g_a[2] = -2000; frame();              /* "ACC -1000 -122 -122" sind 19 Zeichen: Kurzform */
    (void)snprintf(want, sizeof want, "A%d %d %d", (int)app_accel_mg(-16400), (int)app_accel_mg(-2000), (int)app_accel_mg(-2000));
    CHECK(strlen(want) == 16u && strncmp(g_line[1], want, 16u) == 0 && strcmp(g_line[1] + 16, "   MQ") == 0);
    start(); g_a[0] = -16400; g_a[1] = -2000; g_a[2] = -1600; frame();       /* 18 Zeichen: noch die lange Form */
    CHECK(strncmp(g_line[1], "ACC -", 5u) == 0 && strlen(g_line[1]) == 21u && strcmp(g_line[1] + 18, " MQ") == 0);
    start(); g_a[0] = g_a[1] = g_a[2] = -32768; frame();                     /* laengster Fall: alle Werte vollstaendig */
    (void)snprintf(want, sizeof want, "A%d %d %d MQ", (int)app_accel_mg(-32768), (int)app_accel_mg(-32768), (int)app_accel_mg(-32768));
    CHECK(strlen(want) == 21u && strcmp(g_line[1], want) == 0);
    start(); g_p.link = 0; g_a[0] = g_a[1] = g_a[2] = -32768; frame();       /* ohne Kuerzel bleibt die lange Form */
    CHECK(strncmp(g_line[1], "ACC -", 5u) == 0 && strlen(g_line[1]) == 21u);
    start(); g_p.tag = 0; frame();
    CHECK(strcmp(g_line[0], "T 21.5C H 45.0%") == 0);

    start(); g_t = -400; g_h = 1000u; frame();                               /* Grenzen des Sensors */
    CHECK(strcmp(g_line[0], "T -40.0C H 100.0%  BI") == 0);
    start(); g_t = -1000; g_h = 1000u; frame();                              /* 18 Zeichen: gerade noch */
    CHECK(strcmp(g_line[0], "T -100.0C H 100.0% BI") == 0);
    start(); g_t = -10000; g_h = 1000u; frame();                             /* 19 Zeichen: Kuerzel klebte am Text, also keines */
    CHECK(strcmp(g_line[0], "T -1000.0C H 100.0%") == 0);
    start(); g_t = -32768; g_h = 65535u; frame();                            /* Unsinn vom Sensor: Text vollstaendig, kein Kuerzel */
    CHECK(strcmp(g_line[0], "T -3276.8C H 6553.5%") == 0);

    start(); g_hts_rc = 1; g_acc_rc = 1; g_mag_rc = 1; g_addr = 0; frame();  /* einzelne Ausfaelle, noch ohne Adresse */
    CHECK(strcmp(g_line[0], "T --- H --- HTS221 BI") == 0 && strcmp(g_line[1], "ACC --- LSM6DSL    MQ") == 0);
    CHECK(strncmp(g_line[3], "IP --- W:", 9u) == 0);

    start();                                                                 /* WLAN-Sperre ersetzt die Zeilen 1 bis 3 */
    for (i = 0; i < 3u; i++) g_p.overlay[i] = ov[i];
    strcpy(ov[0], "WLAN GESPERRT"); strcpy(ov[1], "Start fehlgeschlagen"); strcpy(ov[2], "Konsole: entsperren");
    frame();
    CHECK(strcmp(g_line[0], "WLAN GESPERRT      BI") == 0 && strcmp(g_line[1], ov[1]) == 0 && strcmp(g_line[2], ov[2]) == 0);
    CHECK(strcmp(ov[0], "WLAN GESPERRT") == 0);                              /* die Vorlage bleibt unberuehrt */
    ov[0][0] = '\0'; frame();
    CHECK(strcmp(g_line[0], "T 21.5C H 45.0%    BI") == 0);

    start(); app_raise_abort(&g_p.app, APP_ABORT_PLAUS, APP_FAULT_HTS);      /* Sensorabbruch: ohne Kuerzel */
    frame();
    CHECK(strcmp(g_line[0], "ABBRUCH E6") == 0 && strcmp(g_line[1], "HTS") == 0 && strcmp(g_line[2], "Sensoren gestoppt") == 0);

    start(); frame(); frame();                                               /* weitere Seiten, Display aus */
    g_p.page = 2u; phase2_draw(&g_p); CHECK(strcmp(g_line[0], "Seite 2 Zeile 0 xxxxx") == 0 && strcmp(g_line[3], "Seite 2 Zeile 3 xxxxx") == 0 && g_on == 1);
    g_p.page = 3u; frame(); CHECK(strcmp(g_line[1], "Seite 3 Zeile 1 xxxxx") == 0);
    g_p.page = 0u; i = g_frames; phase2_draw(&g_p); CHECK(g_on == 0 && g_frames == i);
    for (i = 0; i < 3u; i++) g_p.overlay[i] = ov[i];                         /* Warnungen gehen vor, auch bei Display aus und auf Seite 3 */
    strcpy(ov[0], "WLAN GESPERRT"); frame(); CHECK(g_on == 1 && strcmp(g_line[0], "WLAN GESPERRT      BI") == 0);
    ov[0][0] = '\0'; g_p.page = 3u; frame(); CHECK(strcmp(g_line[0], "Seite 3 Zeile 0 xxxxx") == 0);
    g_p.page = 0u; phase2_draw(&g_p); CHECK(g_on == 0);
    app_raise_abort(&g_p.app, APP_ABORT_PLAUS, APP_FAULT_HTS); frame(); CHECK(g_on == 1 && strcmp(g_line[0], "ABBRUCH E6") == 0);
    i = g_lps_reads; { unsigned k; for (k = 0; k < 9000u; k++) { g_now++; (void)app_step(&g_p.app); } } CHECK(g_lps_reads == i);        /* nach dem Abbruch kein Zugriff */

    start(); g_g[0] = 32767; g_g[1] = -32768; g_g[2] = 57; frame();          /* Drehrate: +-500 Grad/s sind 28571 Stufen */
    CHECK(g_p.gyr_ok && g_p.gyr_tenth_dps[0] == 5734 && g_p.gyr_tenth_dps[1] == -5734 && g_p.gyr_tenth_dps[2] == 9);
    g_gyr_rc = 1; g_lps_rc = -1; for (i = 0; i < 6u; i++) frame();           /* beide duerfen dauerhaft fehlen */
    CHECK(g_p.app.abort_code == APP_ABORT_NONE && !g_p.gyr_ok && g_p.lsm_ok && !g_p.lps.ok && strncmp(g_line[3], "--- hPa #", 9u) == 0);

    CHECK(g_too_long == 0);                                                  /* nichts abgeschnitten */
    printf("test_phase2_slots: %d Pruefungen, %d Fehler\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
