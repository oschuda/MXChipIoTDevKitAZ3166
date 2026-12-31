/*
 * phase2_slots.c - Slot-Adapter der Phase-2-Logik (Ziel). Siehe phase2_slots.h.
 *
 * Rahmen (3 000 ms, Offsets ab Rahmenbeginn):
 *    0 ms  HTS221 lesen
 *  250 ms  LSM6DSL lesen
 *  500 ms  LIS2MDL lesen
 *  750 ms  LPS22HB lesen (nur EDGE_NET_PORT, sonst kein Buszugriff)
 * 1000 ms  Pruefung (Abbruchkriterien 6 und 7) und OLED-Anzeige
 */
#include <stdint.h>
#include <stddef.h>

#include "phase2_slots.h"
#include "oled.h"
#include "HTS221_driver.h"
#include "LSM6DSL_acc_gyro_driver.h"
#if EDGE_NET_PORT
#include "ip_port.h"
#endif

#define P2_OFF_HTS      0u
#define P2_OFF_LSM    250u
#define P2_OFF_LIS    500u
#define P2_OFF_LPS    750u
#define P2_OFF_RENDER 1000u

#define P2_LINE_N     22u    /* 21 Zeichen je Zeile (OLED_COLS) + NUL */

/* ---- Textpuffer ------------------------------------------------------------ */

/* Haengt s an b[pos..] an, bis n-1 Zeichen. Gibt die neue Position zurueck, b bleibt terminiert. */
static size_t put_str(char *b, size_t n, size_t pos, const char *s)
{
    while (*s != '\0' && pos + 1u < n) {
        b[pos++] = *s++;
    }
    b[pos] = '\0';
    return pos;
}

/* Haengt eine Ganzzahl an. Braucht mindestens 2 freie Bytes, sonst keine Aenderung. */
static size_t put_int(char *b, size_t n, size_t pos, int32_t v)
{
    size_t len;
    if (pos + 2u > n) {
        return pos;
    }
    len = app_fmt_int(v, b + pos, n - pos);
    return pos + len;
}

/* "<tag> v0 v1 v2" */
static void fmt_vec3(char *b, size_t n, const char *tag, const int32_t *v)
{
    size_t pos = put_str(b, n, 0u, tag);
    pos = put_str(b, n, pos, " ");
    pos = put_int(b, n, pos, v[0]);
    pos = put_str(b, n, pos, " ");
    pos = put_int(b, n, pos, v[1]);
    pos = put_str(b, n, pos, " ");
    (void)put_int(b, n, pos, v[2]);
}

/* ---- Sensorslots ----------------------------------------------------------- */

static int run_hts(void *ctx)
{
    phase2_t *p = (phase2_t *)ctx;
    int16_t t = 0;
    uint16_t h = 0u;
    int rc = (HTS221_Get_Measurement(NULL, &h, &t) == HTS221_OK) ? 0 : -1;

    p->hts_ok = (rc == 0);
    if (rc == 0) {
        p->temp_tenth_c = t;
        p->hum_tenth_pct = h;
    }
    return rc;
}

static int run_lsm(void *ctx)
{
    phase2_t *p = (phase2_t *)ctx;
    uint8_t buf[6] = {0u, 0u, 0u, 0u, 0u, 0u};
    int rc = (LSM6DSL_ACC_GYRO_GetRawAccData(NULL, buf) == MEMS_SUCCESS) ? 0 : -1;
    int i;

    p->lsm_ok = (rc == 0);
    if (rc == 0) {
        for (i = 0; i < 3; ++i) {
            /* little-endian: Low-Byte zuerst */
            const uint16_t u = (uint16_t)(((uint16_t)buf[2 * i + 1] << 8) | (uint16_t)buf[2 * i]);
            p->acc_mg[i] = app_accel_mg((int16_t)u);
        }
    }
    p->gyr_ok = (LSM6DSL_ACC_GYRO_GetRawGyroData(NULL, buf) == MEMS_SUCCESS);
    if (p->gyr_ok) {
        for (i = 0; i < 3; ++i) {
            const int16_t g = (int16_t)(uint16_t)(((uint16_t)buf[2 * i + 1] << 8) | (uint16_t)buf[2 * i]);
            p->gyr_tenth_dps[i] = (int32_t)g * 175 / 1000;      /* 17,5 mdps je Stufe bei +-500 Grad/s */
        }
    }
    return rc;
}

static int run_lis(void *ctx)
{
    phase2_t *p = (phase2_t *)ctx;
    int16_t mag[3] = {0, 0, 0};
    int rc = (lis2mdl_magnetic_raw_get(&p->lis_ctx, mag) == 0) ? 0 : -1;
    int i;

    p->lis_ok = (rc == 0);
    if (rc == 0) {
        for (i = 0; i < 3; ++i) {
            p->mag_mG[i] = app_mag_mG(mag[i]);
        }
    }
    return rc;
}

#if EDGE_NET_PORT
static int run_lps(void *ctx)
{
    lps22_step(&((phase2_t *)ctx)->lps);
    return 0;                                   /* ein fehlender Luftdruck haelt nichts an */
}
#endif

/* ---- Pruefung und Anzeige (RENDER-Slot) ------------------------------------ */

/* Abbruchkriterien 6 und 7. Nur aufgerufen, solange kein Abbruch aktiv ist. */
static void check_frame(phase2_t *p)
{
    if (p->hts_ok) {
        const int plaus = app_plaus_temp_ok((int32_t)p->temp_tenth_c) &&
                          app_plaus_hum_ok((int32_t)p->hum_tenth_pct);
        if (plaus) {
            p->plaus_run = 0u;
        } else {
            p->plaus_run++;
            if (p->plaus_run >= APP_ABORT_CONSEC) {
                app_raise_abort(&p->app, APP_ABORT_PLAUS, APP_FAULT_HTS);
            }
        }
    }

    if (p->hts_ok && p->lsm_ok && p->lis_ok) {
        const int32_t v[6] = {
            p->acc_mg[0], p->acc_mg[1], p->acc_mg[2],
            p->mag_mG[0], p->mag_mG[1], p->mag_mG[2]
        };
        if (app_stuck_update(&p->stuck, v) != 0) {
            app_raise_abort(&p->app, APP_ABORT_STUCK, APP_FAULT_LSM | APP_FAULT_LIS);
        }
    }
}

static void draw_lines(const char *l0, const char *l1, const char *l2, const char *l3)
{
    oled_clear();
    oled_text(0u, l0);
    oled_text(2u, l1);
    oled_text(4u, l2);
    oled_text(6u, l3);
    oled_show();
}

static void draw(phase2_t *p)
{
    char l0[P2_LINE_N];
    char l1[P2_LINE_N];
    char l2[P2_LINE_N];
    char l3[P2_LINE_N];
    size_t pos;

#if EDGE_NET_PORT
    /* Abbruch und WLAN-Sperre gehen vor: Sie schalten das Display ein und verdraengen die anderen Seiten */
    if (p->app.abort_code == APP_ABORT_NONE && !(p->overlay[0] != 0 && p->overlay[0][0] != '\0')) {
        oled_power(p->page != 0u);
        if (p->page == 0u) {
            return;
        }
        if (p->page > 1u && p->page_text != 0) {
            char l[4][P2_LINE_N];

            p->page_text(p->page_ctx, p->page, l);
            draw_lines(l[0], l[1], l[2], l[3]);
            return;
        }
    } else {
        oled_power(1);
    }
#endif
    if (p->app.abort_code != APP_ABORT_NONE) {
        /* Abbruchanzeige: Code, betroffene Sensoren, Hinweis. Kein Neustart. */
        (void)app_fmt_abort_lines(&p->app, l0, sizeof l0, l1, sizeof l1);
        (void)put_str(l2, sizeof l2, 0u, "Sensoren gestoppt");
        (void)put_str(l3, sizeof l3, 0u, "UART alle 10 s");
    } else {
        if (p->hts_ok) {
            if (app_fmt_hts_line((int32_t)p->temp_tenth_c, (int32_t)p->hum_tenth_pct,
                                 l0, sizeof l0) == 0u) {
                l0[0] = '\0';
            }
        } else {
            (void)put_str(l0, sizeof l0, 0u, "T --- H --- HTS221");
        }

        if (p->lsm_ok) {
            fmt_vec3(l1, sizeof l1, "ACC", p->acc_mg);
        } else {
            (void)put_str(l1, sizeof l1, 0u, "ACC --- LSM6DSL");
        }

        if (p->lis_ok) {
            fmt_vec3(l2, sizeof l2, "MAG", p->mag_mG);
        } else {
            (void)put_str(l2, sizeof l2, 0u, "MAG mG --- (LIS2MDL)");
        }

#if EDGE_NET_ENABLE
        /* Zeile 3, 21 Zeichen: mit Adresse "1013.2 hPa #1234" (Heartbeat 4 Stellen), ohne Adresse
         * "IP --- W:V M:V #12345" (WLAN- und MQTT-Zustand, solange das Board noch verbindet). */
#if EDGE_NET_PORT
        {
            if (ip_port_has_addr()) {
                pos = 0u;
                if (p->lps.ok) {
                    pos = app_fmt_tenths((int32_t)p->lps.tenth_hpa, l3, sizeof l3);
                } else {
                    pos = put_str(l3, sizeof l3, pos, "---");
                }
                pos = put_str(l3, sizeof l3, pos, " hPa #");
                (void)put_int(l3, sizeof l3, pos, (int32_t)(p->app.frames % 10000u));
            } else {
                char wc[2];
                char mc[2];
                net_t *seen = p->view != 0 ? p->view : &p->net;

                wc[0] = net_wifi_code(net_wifi_state(seen));
                wc[1] = '\0';
                mc[0] = net_mqtt_code(net_mqtt_state(seen));
                mc[1] = '\0';
                pos = put_str(l3, sizeof l3, 0u, "IP --- W:");
                pos = put_str(l3, sizeof l3, pos, wc);
                pos = put_str(l3, sizeof l3, pos, " M:");
                pos = put_str(l3, sizeof l3, pos, mc);
                pos = put_str(l3, sizeof l3, pos, " #");
                (void)put_int(l3, sizeof l3, pos, (int32_t)(p->app.frames % 100000u));
            }
        }
#else
        {
            char wc[2];
            char mc[2];
            net_t *seen = &p->net;

            wc[0] = net_wifi_code(net_wifi_state(seen));
            wc[1] = '\0';
            mc[0] = net_mqtt_code(net_mqtt_state(seen));
            mc[1] = '\0';
            pos = put_str(l3, sizeof l3, 0u, "W:");
            pos = put_str(l3, sizeof l3, pos, wc);
            pos = put_str(l3, sizeof l3, pos, " M:");
            pos = put_str(l3, sizeof l3, pos, mc);
            pos = put_str(l3, sizeof l3, pos, " #");
            (void)put_int(l3, sizeof l3, pos, (int32_t)(p->app.frames % 100000u));
        }
#endif
#else
        pos = put_str(l3, sizeof l3, 0u, p->hts_ok ? "H0" : "HE");
        pos = put_str(l3, sizeof l3, pos, p->lsm_ok ? " A0" : " AE");
        pos = put_str(l3, sizeof l3, pos, p->lis_ok ? " M0" : " ME");
        pos = put_str(l3, sizeof l3, pos, " #");
        (void)put_int(l3, sizeof l3, pos, (int32_t)(p->app.frames % 100000u));
#endif
    }

#if EDGE_NET_PORT
    if (p->app.abort_code == APP_ABORT_NONE && p->overlay[0] != 0 && p->overlay[0][0] != '\0') {
        (void)put_str(l0, sizeof l0, 0u, p->overlay[0]);
        (void)put_str(l1, sizeof l1, 0u, p->overlay[1]);
        (void)put_str(l2, sizeof l2, 0u, p->overlay[2]);
    } else if (p->app.abort_code == APP_ABORT_NONE && p->link != 0 && app_fmt_tag(l1, sizeof l1, p->link) == 0) {
        /* Mehr als 18 Zeichen (starke Bewegung): "ACC -1999 ..." wird "A-1999 ...", das sind hoechstens 18 */
        for (pos = 1u; (l1[pos] = l1[pos + 3u]) != '\0'; ++pos) {
        }
        (void)app_fmt_tag(l1, sizeof l1, p->link);
    }
    /* Nach der Ersetzung, damit das Kuerzel auch bei der WLAN-Sperre steht. Die Abbruchanzeige bleibt ohne. */
    if (p->app.abort_code == APP_ABORT_NONE && p->tag != 0) {
        (void)app_fmt_tag(l0, sizeof l0, p->tag);
    }
#endif
    draw_lines(l0, l1, l2, l3);
}

static int run_render(void *ctx)
{
    phase2_t *p = (phase2_t *)ctx;

    if (p->app.abort_code == APP_ABORT_NONE) {
        check_frame(p);
    }
    draw(p);
    return 0;
}

#if EDGE_NET_PORT
void phase2_draw(phase2_t *p) { draw(p); }
#endif

/* ---- Konfiguration und Start ----------------------------------------------- */

uint32_t phase2_configure_sensors(stmdev_ctx_t *lis)
{
    uint32_t bad = 0u;

    /* HTS221: Blockaktualisierung, 1 Hz, Einschalten. Handle NULL (ein Sensor je Treiberzweig). */
    if (HTS221_Set_BduMode(NULL, HTS221_ENABLE) != HTS221_OK) { bad |= 1u; }
    if (HTS221_Set_Odr(NULL, HTS221_ODR_1HZ) != HTS221_OK) { bad |= 2u; }
    if (HTS221_Activate(NULL) != HTS221_OK) { bad |= 4u; }

    /* LSM6DSL: Blockaktualisierung, +-2 g, 104 Hz */
    if (LSM6DSL_ACC_GYRO_W_BDU(NULL, LSM6DSL_ACC_GYRO_BDU_BLOCK_UPDATE) != MEMS_SUCCESS) { bad |= 8u; }
    if (LSM6DSL_ACC_GYRO_W_FS_XL(NULL, LSM6DSL_ACC_GYRO_FS_XL_2g) != MEMS_SUCCESS) { bad |= 16u; }
    if (LSM6DSL_ACC_GYRO_W_ODR_XL(NULL, LSM6DSL_ACC_GYRO_ODR_XL_104Hz) != MEMS_SUCCESS) { bad |= 32u; }
    /* Drehrate +-500 Grad/s, 104 Hz. Ohne Setup-Bit: Ihr Ausfall soll die anderen Sensoren nicht anhalten */
    (void)LSM6DSL_ACC_GYRO_W_FS_G(NULL, LSM6DSL_ACC_GYRO_FS_G_500dps);
    (void)LSM6DSL_ACC_GYRO_W_ODR_G(NULL, LSM6DSL_ACC_GYRO_ODR_G_104Hz);

    /* LIS2MDL: Blockaktualisierung, 10 Hz, Dauerbetrieb */
    if (lis2mdl_block_data_update_set(lis, 1u) != 0) { bad |= 64u; }
    if (lis2mdl_data_rate_set(lis, LIS2MDL_ODR_10Hz) != 0) { bad |= 128u; }
    if (lis2mdl_operating_mode_set(lis, LIS2MDL_CONTINUOUS_MODE) != 0) { bad |= 256u; }

    return bad;
}

void phase2_start(phase2_t *p, const app_clock_t *clk)
{
    app_init(&p->app, clk);
    app_set_slot(&p->app, APP_IDX_HTS,    P2_OFF_HTS,    APP_SLOT_BUDGET_MS, 0, run_hts, p);
    app_set_slot(&p->app, APP_IDX_LSM,    P2_OFF_LSM,    APP_SLOT_BUDGET_MS, 0, run_lsm, p);
    app_set_slot(&p->app, APP_IDX_LIS,    P2_OFF_LIS,    APP_SLOT_BUDGET_MS, 0, run_lis, p);
#if EDGE_NET_PORT
    app_set_slot(&p->app, APP_IDX_LPS,    P2_OFF_LPS,    APP_SLOT_BUDGET_MS, 0, run_lps, p);
    p->page = 1u;
#else
    app_set_slot(&p->app, APP_IDX_LPS,    P2_OFF_LPS,    APP_SLOT_BUDGET_MS, 1, 0, 0);
#endif
    app_set_slot(&p->app, APP_IDX_RENDER, P2_OFF_RENDER, APP_SLOT_BUDGET_MS, 0, run_render, p);

    app_stuck_init(&p->stuck);
    p->plaus_run = 0u;
    p->hts_ok = 0;
    p->lsm_ok = 0;
    p->lis_ok = 0;
    p->gyr_ok = 0;
    p->temp_tenth_c = 0;
    p->hum_tenth_pct = 0u;
#if EDGE_NET_ENABLE
    net_init(&p->net);
    p->disc_seen = 0u;
#endif
}
