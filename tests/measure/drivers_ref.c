/*
 * MESS-STUB, nur Größenmessung. Hält alle Treiberfunktionen im Gesamtlink (Referenzaufruf).
 * Wird im Betrieb nie ausgeführt. Die Callbacks kommen aus sensor_bus_stub.c.
 */
#include <stdint.h>
#include <stddef.h>
#include "HTS221_driver.h"
#include "LSM6DSL_acc_gyro_driver.h"
#include "lis2mdl_reg.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"

int32_t mstub_lis_write(void *handle, uint8_t reg, const uint8_t *buf, uint16_t len);
int32_t mstub_lis_read(void *handle, uint8_t reg, uint8_t *buf, uint16_t len);

void drivers_reference(void)
{
    void *hts = (void *)0x1000;
    void *lsm = (void *)0x2000;
    uint16_t hum = 0; int16_t temp = 0; int32_t acc[3] = {0}; int32_t gyr[3] = {0};
    uint8_t id = 0; int16_t mag[3] = {0};
    stmdev_ctx_t mctx = { .write_reg = mstub_lis_write, .read_reg = mstub_lis_read };
    HTS221_Activate(hts);
    HTS221_Get_Measurement(hts, &hum, &temp);
    LSM6DSL_ACC_GYRO_R_WHO_AM_I(lsm, &id);
    LSM6DSL_ACC_Get_Acceleration(lsm, (int *)acc, 0);
    LSM6DSL_ACC_Get_AngularRate(lsm, (int *)gyr, 0);
    lis2mdl_magnetic_raw_get(&mctx, mag);
    ssd1306_Init();
    ssd1306_Fill(Black);
    ssd1306_SetCursor(0, 0);
    ssd1306_WriteString("T 21.5C", Font_6x8, White);
    ssd1306_UpdateScreen();
}
