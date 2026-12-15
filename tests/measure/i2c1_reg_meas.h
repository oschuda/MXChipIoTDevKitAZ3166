/*
 * MESS-PORT, KEIN PRODUKTIONSCODE. Nicht im Release-Build.
 *
 * I²C1 als Master im Registerzugriff (reines C, kein HAL), nur für Code- und Stack-Messung.
 * Pin-Belegung PB8 (SCL) und PB9 (SDA) ist eine SDK-Quellenaussage (PinNames.h, BoardInit.ino)
 * und NICHT schaltplanbestätigt. Taktrate 100 kHz bei PCLK1 = 16 MHz (HSI, Release-Takt).
 * Jede Wartebedingung ist durch I2C1M_WAIT_MAX begrenzt, es gibt kein unbegrenztes Warten.
 */
#ifndef I2C1_REG_MEAS_H
#define I2C1_REG_MEAS_H

#include <stdint.h>

#define I2C1M_OK        (0)
#define I2C1M_ERR_ARG   (-1)
#define I2C1M_ERR_TOUT  (-2)
#define I2C1M_ERR_NACK  (-3)
#define I2C1M_ERR_BUS   (-4)

void    i2c1m_init(void);
int32_t i2c1m_write_reg(uint8_t addr7, uint8_t reg, const uint8_t *buf, uint16_t len);
int32_t i2c1m_read_reg(uint8_t addr7, uint8_t reg, uint8_t *buf, uint16_t len);

#endif
