/*
 * Sensor-Port über I2C1 für HTS221, LSM6DSL und LIS2MDL. Reines C, ohne HAL, ohne Interrupts.
 * NICHT IM RELEASE-PFAD. Nicht hardwaregeprüft. Siehe sensor_port_i2c1.h.
 *
 * Adressierungsregeln (Datenblätter):
 * - HTS221: Der Treiber setzt das Auto-Increment-Bit (0x80) bei Mehrbyte-Zugriffen selbst.
 * - LSM6DSL: CTRL3_C.IF_INC ist ab Werk 1 (Datenblatt LSM6DSL, CTRL3_C). Kein Zusatzbit nötig.
 * - LIS2MDL: Mehrbyte-Zugriffe brauchen das oberste Bit der Registeradresse (Datenblatt DS12144,
 *   I2C-Abschnitt "address auto increment"). Der Port setzt es bei len > 1. Der ST-Treiber tut das nicht.
 */
#include "sensor_port_i2c1.h"

#define SENSOR_PORT_AUTO_INC    0x80u

#define SYST_CSR                (*(volatile uint32_t *)0xE000E010UL)
#define SYST_CSR_COUNTFLAG      (1UL << 16)
#define SENSOR_MS_POLL_MAX      200000u

static void sensor_delay_ms(uint32_t ms)
{
    while (ms > 0u) {
        uint32_t n = 0u;
        while ((SYST_CSR & SYST_CSR_COUNTFLAG) == 0u) {
            if (++n > SENSOR_MS_POLL_MAX) {
                return;
            }
        }
        --ms;
    }
}

int sensor_port_i2c1_init(void)
{
    return i2c1_poll_init(SENSOR_PORT_I2C1_SPEED);
}

/* ---- HTS221 -------------------------------------------------------------- */

unsigned char HTS221_io_write(void *handle, unsigned char WriteAddr, unsigned char *pBuffer, int nBytesToWrite)
{
    int rc;
    (void)handle;
    if (nBytesToWrite <= 0) {
        return 0u;
    }
    rc = i2c1_poll_write(SENSOR_PORT_ADDR_HTS221, &WriteAddr, 1u, pBuffer, (size_t)nBytesToWrite);
    return (rc == I2C1_POLL_OK) ? 0u : 1u;
}

unsigned char HTS221_io_read(void *handle, unsigned char ReadAddr, unsigned char *pBuffer, int nBytesToRead)
{
    int rc;
    (void)handle;
    if (nBytesToRead <= 0) {
        return 0u;
    }
    rc = i2c1_poll_read_reg(SENSOR_PORT_ADDR_HTS221, ReadAddr, pBuffer, (size_t)nBytesToRead);
    return (rc == I2C1_POLL_OK) ? 0u : 1u;
}

/* ---- LSM6DSL ------------------------------------------------------------- */

uint8_t LSM6DSL_io_write(void *handle, uint8_t WriteAddr, uint8_t *pBuffer, uint16_t nBytesToWrite)
{
    int rc;
    (void)handle;
    if (nBytesToWrite == 0u) {
        return 0u;
    }
    rc = i2c1_poll_write(SENSOR_PORT_ADDR_LSM6DSL, &WriteAddr, 1u, pBuffer, nBytesToWrite);
    return (rc == I2C1_POLL_OK) ? 0u : 1u;
}

uint8_t LSM6DSL_io_read(void *handle, uint8_t ReadAddr, uint8_t *pBuffer, uint16_t nBytesToRead)
{
    int rc;
    (void)handle;
    if (nBytesToRead == 0u) {
        return 0u;
    }
    rc = i2c1_poll_read_reg(SENSOR_PORT_ADDR_LSM6DSL, ReadAddr, pBuffer, nBytesToRead);
    return (rc == I2C1_POLL_OK) ? 0u : 1u;
}

/* ---- LIS2MDL (stmdev-Callbacks) ----------------------------------------- */

static int32_t lis2mdl_cb_write(void *handle, uint8_t reg, const uint8_t *buf, uint16_t len)
{
    int rc;
    (void)handle;
    if (len == 0u) {
        return 0;
    }
    if (len > 1u) {
        reg |= SENSOR_PORT_AUTO_INC;
    }
    rc = i2c1_poll_write(SENSOR_PORT_ADDR_LIS2MDL, &reg, 1u, buf, len);
    return (rc == I2C1_POLL_OK) ? 0 : -1;
}

static int32_t lis2mdl_cb_read(void *handle, uint8_t reg, uint8_t *buf, uint16_t len)
{
    int rc;
    (void)handle;
    if (len == 0u) {
        return 0;
    }
    if (len > 1u) {
        reg |= SENSOR_PORT_AUTO_INC;
    }
    rc = i2c1_poll_read_reg(SENSOR_PORT_ADDR_LIS2MDL, reg, buf, len);
    return (rc == I2C1_POLL_OK) ? 0 : -1;
}

void sensor_port_i2c1_lis2mdl_ctx(stmdev_ctx_t *ctx)
{
    if (ctx == 0) {
        return;
    }
    ctx->write_reg = lis2mdl_cb_write;
    ctx->read_reg  = lis2mdl_cb_read;
    ctx->mdelay    = sensor_delay_ms;
    ctx->handle    = 0;
    ctx->priv_data = 0;
}

/* ---- WHO_AM_I ------------------------------------------------------------ */

int sensor_port_i2c1_whoami(sensor_port_whoami_t *out)
{
    int ok = 0;
    uint8_t id;

    if (out == 0) {
        return -1;
    }

    out->rc_hts221 = i2c1_poll_read_reg(SENSOR_PORT_ADDR_HTS221, 0x0Fu, &id, 1u);
    out->id_hts221 = id;
    if (out->rc_hts221 != I2C1_POLL_OK || id != 0xBCu) {
        ok = -1;
    }

    out->rc_lsm6dsl = i2c1_poll_read_reg(SENSOR_PORT_ADDR_LSM6DSL, 0x0Fu, &id, 1u);
    out->id_lsm6dsl = id;
    if (out->rc_lsm6dsl != I2C1_POLL_OK || id != 0x6Au) {
        ok = -1;
    }

    out->rc_lis2mdl = i2c1_poll_read_reg(SENSOR_PORT_ADDR_LIS2MDL, 0x4Fu, &id, 1u);
    out->id_lis2mdl = id;
    if (out->rc_lis2mdl != I2C1_POLL_OK || id != 0x40u) {
        ok = -1;
    }

    return ok;
}
