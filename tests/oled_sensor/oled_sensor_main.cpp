/*
 * OLED-Sensorwert-Testabbild (lokal, ohne WLAN und ohne Cloud). NICHT PRODUKTION, NICHT IM RELEASE-PFAD.
 *
 * Zweck: Sensorwerte von HTS221 (0x5F), LSM6DSL (0x6A) und LIS2MDL (0x1E) auf dem SSD1306-OLED (0x3C)
 * in 4 Zeilen (Font_6x8) anzeigen. Ausgabe zusätzlich pro Rahmen per UART (USART6, 115200 Bd).
 *
 * Bus: I2C1 auf PB8/PB9, 100 kHz, Polling, ohne HAL, ohne Interrupts.
 * Zugriffe: Konfigurationsschreibzugriffe auf HTS221, LSM6DSL und LIS2MDL (Ausgabedatenrate, Blockaktualisierung,
 * Messbereich, Betriebsmodus) und Lesezugriffe auf die Messregister. Auf dem OLED nur Schreibzugriffe (Framebuffer).
 * LPS22HB (0x5C), NAU88C10 (0x1A) und STSAFE-A100 werden NICHT angesprochen.
 *
 * Rahmen (3 000 ms, Zeiten ab Rahmenbeginn):
 *   0 ms     HTS221 lesen
 *   250 ms   LSM6DSL lesen
 *   500 ms   LIS2MDL lesen
 *   750 ms   reservierter LPS22HB-Slot, KEIN Buszugriff
 *   1 000 ms OLED neu zeichnen (4 Zeilen)
 *   bis 3 000 ms Leerlauf
 *
 * Nicht in CMake. Nicht geflasht. Nur statisch gebaut.
 */

#include <stdint.h>

#include "board.h"
#include "core/log.h"

extern "C" {
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include "HTS221_driver.h"
#include "LSM6DSL_acc_gyro_driver.h"
#include "sensor_port_i2c1.h"
}

namespace {

constexpr uint32_t kFrameMs = 3000u;
constexpr uint32_t kSlotHts221Ms = 0u;
constexpr uint32_t kSlotLsm6dslMs = 250u;
constexpr uint32_t kSlotLis2mdlMs = 500u;
constexpr uint32_t kSlotLps22hbReservedMs = 750u;  /* kein Buszugriff */
constexpr uint32_t kSlotRenderMs = 1000u;

/* Ergebnisse eines Rahmens. rc = 0 bedeutet OK. */
struct FrameData {
    int     rc_hts221;
    int16_t temp_tenth_c;   /* HTS221: Temperatur in 0,1 °C */
    uint16_t hum_tenth_pct; /* HTS221: Feuchte in 0,1 %RH */
    int     rc_lsm6dsl;
    int32_t acc_mg[3];      /* LSM6DSL: mg, Messbereich ±2 g, 0,061 mg/LSB */
    int     rc_lis2mdl;
    int32_t mag_mgauss[3];  /* LIS2MDL: mG, 1,5 mG/LSB */
    uint32_t frame_no;
};

/* Zeile mit maximal 21 Zeichen (Font_6x8 bei 128 Pixeln). */
struct Line {
    char    s[22];
    uint8_t n;
};

void line_put(Line &l, const char *t)
{
    while (*t != '\0' && l.n < 21u) {
        l.s[l.n++] = *t++;
    }
    l.s[l.n] = '\0';
}

void line_put_int(Line &l, int32_t v)
{
    char tmp[12];
    uint8_t k = 0u;
    uint32_t u = (v < 0) ? static_cast<uint32_t>(-static_cast<int64_t>(v)) : static_cast<uint32_t>(v);
    do {
        tmp[k++] = static_cast<char>('0' + (u % 10u));
        u /= 10u;
    } while (u != 0u && k < sizeof(tmp));
    if (v < 0) {
        line_put(l, "-");
    }
    while (k > 0u) {
        char c[2] = {tmp[--k], '\0'};
        line_put(l, c);
    }
}

/* Wert in Zehntel als "x.y" ausgeben, vorzeichenbehaftet */
void line_put_tenth(Line &l, int32_t tenth)
{
    if (tenth < 0) {
        line_put(l, "-");
        tenth = -tenth;
    }
    line_put_int(l, tenth / 10);
    line_put(l, ".");
    line_put_int(l, tenth % 10);
}

void log_frame(const FrameData &f)
{
    core::log::write("F ");
    core::log::write_uint(f.frame_no);
    core::log::write(" HTS rc=");
    core::log::write_uint(static_cast<uint32_t>(f.rc_hts221 != 0));
    core::log::write(" LSM rc=");
    core::log::write_uint(static_cast<uint32_t>(f.rc_lsm6dsl != 0));
    core::log::write(" LIS rc=");
    core::log::write_uint(static_cast<uint32_t>(f.rc_lis2mdl != 0));
    core::log::line("");
}

/* Rahmen auf das OLED zeichnen: 4 Zeilen, Font_6x8, Zeilenabstand 16 Pixel. */
void render(const FrameData &f)
{
    Line l0 = {{0}, 0};
    Line l1 = {{0}, 0};
    Line l2 = {{0}, 0};
    Line l3 = {{0}, 0};

    if (f.rc_hts221 == 0) {
        line_put(l0, "T ");
        line_put_tenth(l0, f.temp_tenth_c);
        line_put(l0, "C H ");
        line_put_int(l0, static_cast<int32_t>(f.hum_tenth_pct / 10u));
        line_put(l0, ".");
        line_put_int(l0, static_cast<int32_t>(f.hum_tenth_pct % 10u));
        line_put(l0, "%");
    } else {
        line_put(l0, "T --- H --- (HTS221)");
    }

    if (f.rc_lsm6dsl == 0) {
        line_put(l1, "ACC ");
        line_put_int(l1, f.acc_mg[0]);
        line_put(l1, " ");
        line_put_int(l1, f.acc_mg[1]);
        line_put(l1, " ");
        line_put_int(l1, f.acc_mg[2]);
    } else {
        line_put(l1, "ACC mg --- (LSM6DSL)");
    }

    if (f.rc_lis2mdl == 0) {
        line_put(l2, "MAG ");
        line_put_int(l2, f.mag_mgauss[0]);
        line_put(l2, " ");
        line_put_int(l2, f.mag_mgauss[1]);
        line_put(l2, " ");
        line_put_int(l2, f.mag_mgauss[2]);
    } else {
        line_put(l2, "MAG mG --- (LIS2MDL)");
    }

    line_put(l3, "H");
    line_put(l3, f.rc_hts221 == 0 ? "0" : "E");
    line_put(l3, " A");
    line_put(l3, f.rc_lsm6dsl == 0 ? "0" : "E");
    line_put(l3, " M");
    line_put(l3, f.rc_lis2mdl == 0 ? "0" : "E");
    line_put(l3, " #");
    line_put_int(l3, static_cast<int32_t>(f.frame_no % 100000u));

    ssd1306_Fill(Black);
    ssd1306_SetCursor(0u, 0u);
    ssd1306_WriteString(l0.s, Font_6x8, White);
    ssd1306_SetCursor(0u, 16u);
    ssd1306_WriteString(l1.s, Font_6x8, White);
    ssd1306_SetCursor(0u, 32u);
    ssd1306_WriteString(l2.s, Font_6x8, White);
    ssd1306_SetCursor(0u, 48u);
    ssd1306_WriteString(l3.s, Font_6x8, White);
    ssd1306_UpdateScreen();
}

/* Wartet bis zum Zeitpunkt t (ms seit Start). Vorzeichenbehafteter Vergleich ist wrap-sicher. */
void wait_until(uint32_t t)
{
    while (static_cast<int32_t>(board::millis() - t) < 0) {
        /* Warten, kein Buszugriff */
    }
}

/* Konfiguration der drei Sensoren. Rückgabe 0, wenn alle Schritte gelingen. */
int setup_sensors(stmdev_ctx_t *lis)
{
    int bad = 0;

    /* HTS221: Blockaktualisierung, 1 Hz, Einschalten. Handle ist NULL (ein Sensor je Treiberzweig). */
    if (HTS221_Set_BduMode(NULL, HTS221_ENABLE) != HTS221_OK) { bad |= 1; }
    if (HTS221_Set_Odr(NULL, HTS221_ODR_1HZ) != HTS221_OK) { bad |= 2; }
    if (HTS221_Activate(NULL) != HTS221_OK) { bad |= 4; }

    /* LSM6DSL: Blockaktualisierung, ±2 g, 104 Hz Ausgabedatenrate */
    if (LSM6DSL_ACC_GYRO_W_BDU(NULL, LSM6DSL_ACC_GYRO_BDU_BLOCK_UPDATE) != MEMS_SUCCESS) { bad |= 8; }
    if (LSM6DSL_ACC_GYRO_W_FS_XL(NULL, LSM6DSL_ACC_GYRO_FS_XL_2g) != MEMS_SUCCESS) { bad |= 16; }
    if (LSM6DSL_ACC_GYRO_W_ODR_XL(NULL, LSM6DSL_ACC_GYRO_ODR_XL_104Hz) != MEMS_SUCCESS) { bad |= 32; }

    /* LIS2MDL: Blockaktualisierung, 10 Hz, Dauerbetrieb */
    if (lis2mdl_block_data_update_set(lis, 1u) != 0) { bad |= 64; }
    if (lis2mdl_data_rate_set(lis, LIS2MDL_ODR_10Hz) != 0) { bad |= 128; }
    if (lis2mdl_operating_mode_set(lis, LIS2MDL_CONTINUOUS_MODE) != 0) { bad |= 256; }

    return bad;
}

}  // namespace

int main()
{
    board::clock_init();
    board::uart_init();
    core::log::init(board::uart_putc);

    core::log::line("OLEDSENSOR-TEST start (lokal, I2C1 100 kHz, PB8/PB9, 3-s-Rahmen)");

    const int rc_bus = sensor_port_i2c1_init();
    core::log::write("INIT bus rc=");
    core::log::write_uint(static_cast<uint32_t>(rc_bus != 0));
    core::log::line("");

    ssd1306_Init();

    stmdev_ctx_t lis;
    sensor_port_i2c1_lis2mdl_ctx(&lis);
    const int rc_setup = setup_sensors(&lis);
    core::log::write("SETUP bits=0x");
    core::log::write_hex32(static_cast<uint32_t>(rc_setup));
    core::log::line("");

    FrameData f = {};
    uint32_t t0 = board::millis();
    while (true) {
        f.frame_no += 1u;

        /* 0 ms: HTS221 (Temperatur und Feuchte in 0,1-Einheiten) */
        wait_until(t0 + kSlotHts221Ms);
        {
            int16_t t_raw = 0;
            uint16_t h_raw = 0u;
            f.rc_hts221 = (HTS221_Get_Measurement(NULL, &h_raw, &t_raw) == HTS221_OK) ? 0 : 1;
            f.temp_tenth_c = t_raw;
            f.hum_tenth_pct = h_raw;
        }

        /* 250 ms: LSM6DSL (Beschleunigung, 6 Byte, little-endian, 0,061 mg/LSB bei ±2 g) */
        wait_until(t0 + kSlotLsm6dslMs);
        {
            uint8_t buf[6] = {0u, 0u, 0u, 0u, 0u, 0u};
            f.rc_lsm6dsl = (LSM6DSL_ACC_GYRO_GetRawAccData(NULL, buf) == MEMS_SUCCESS) ? 0 : 1;
            for (int i = 0; i < 3; ++i) {
                const int16_t raw = static_cast<int16_t>(static_cast<uint16_t>(buf[2 * i + 1] << 8) |
                                                         static_cast<uint16_t>(buf[2 * i]));
                f.acc_mg[i] = (static_cast<int32_t>(raw) * 61) / 1000;
            }
        }

        /* 500 ms: LIS2MDL (magnetische Rohwerte, 1,5 mG/LSB) */
        wait_until(t0 + kSlotLis2mdlMs);
        {
            int16_t mag_raw[3] = {0, 0, 0};
            f.rc_lis2mdl = (lis2mdl_magnetic_raw_get(&lis, mag_raw) == 0) ? 0 : 1;
            for (int i = 0; i < 3; ++i) {
                f.mag_mgauss[i] = (static_cast<int32_t>(mag_raw[i]) * 3) / 2;
            }
        }

        /* 750 ms: reservierter LPS22HB-Slot. Bewusst kein Buszugriff. */
        wait_until(t0 + kSlotLps22hbReservedMs);

        /* 1000 ms: Anzeige und UART-Protokoll */
        wait_until(t0 + kSlotRenderMs);
        render(f);
        log_frame(f);

        t0 += kFrameMs;
    }
}
