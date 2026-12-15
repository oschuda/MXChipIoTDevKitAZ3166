/*
 * MESS-VARIANTE, KEIN PRODUKTIONSCODE. Sensor-Bus-Callbacks über i2c1_reg_meas (I²C1, PB8/PB9).
 * Ersetzt sensor_bus_stub.c in der Messvariante. Gleiche Symbolnamen wie im Stub, damit drivers_ref.c unverändert bleibt.
 * Adressen (7 Bit): HTS221 0x5F, LSM6DSL 0x6A, LIS2MDL 0x1E. Quelle: Datenblätter, am Board nicht belegt ([PLAUSIBEL]).
 * Das Handle der Treiber wird ignoriert. Die Adresse ist hier fest, bis der Schaltplan Adress-Strap bestätigt.
 */
#include <stdint.h>
#include "i2c1_reg_meas.h"

#define MEAS_ADDR_HTS221   0x5Fu
#define MEAS_ADDR_LSM6DSL  0x6Au
#define MEAS_ADDR_LIS2MDL  0x1Eu

unsigned char HTS221_io_write(void *handle, unsigned char WriteAddr, unsigned char *pBuffer, int nBytesToWrite)
{
    (void)handle;
    return (i2c1m_write_reg(MEAS_ADDR_HTS221, WriteAddr, pBuffer, (uint16_t)nBytesToWrite) == I2C1M_OK) ? 0u : 1u;
}

unsigned char HTS221_io_read(void *handle, unsigned char ReadAddr, unsigned char *pBuffer, int nBytesToRead)
{
    (void)handle;
    return (i2c1m_read_reg(MEAS_ADDR_HTS221, ReadAddr, pBuffer, (uint16_t)nBytesToRead) == I2C1M_OK) ? 0u : 1u;
}

uint8_t LSM6DSL_io_write(void *handle, uint8_t WriteAddr, uint8_t *pBuffer, uint16_t nBytesToWrite)
{
    (void)handle;
    return (i2c1m_write_reg(MEAS_ADDR_LSM6DSL, WriteAddr, pBuffer, nBytesToWrite) == I2C1M_OK) ? 0u : 1u;
}

uint8_t LSM6DSL_io_read(void *handle, uint8_t ReadAddr, uint8_t *pBuffer, uint16_t nBytesToRead)
{
    (void)handle;
    return (i2c1m_read_reg(MEAS_ADDR_LSM6DSL, ReadAddr, pBuffer, nBytesToRead) == I2C1M_OK) ? 0u : 1u;
}

int32_t mstub_lis_write(void *handle, uint8_t reg, const uint8_t *buf, uint16_t len)
{
    (void)handle;
    return i2c1m_write_reg(MEAS_ADDR_LIS2MDL, reg, buf, len);
}

int32_t mstub_lis_read(void *handle, uint8_t reg, uint8_t *buf, uint16_t len)
{
    (void)handle;
    return i2c1m_read_reg(MEAS_ADDR_LIS2MDL, reg, buf, len);
}
