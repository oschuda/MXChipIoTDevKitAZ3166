/*
 * MESS-STUB, KEIN PRODUKTIONSCODE.
 *
 * Zweck: Code- und Stack-Anteil der Bus-Callbacks der Sensortreiber messen
 * (HTS221, LSM6DSL, LIS2MDL). Die Callbacks haben die echten Signaturen der
 * Treiber. Die eigentliche Übertragung ist hier eine leere Schleife.
 *
 * Nicht enthalten: Bus-Typ, Pins, Bus-Adressen, Board-Zuordnung, HAL-Aufrufe.
 * Diese gehören in die Produktions-Port-Schicht und bleiben offen, bis der
 * Schaltplan vorliegt (siehe docs/phase2-vorbereitung.md).
 */

#include <stdint.h>
#include <stddef.h>

/* Gemeinsamer Transfer-Stub. Keine Hardware. */
int32_t sensor_mstub_xfer(uint8_t dir, uint8_t reg, uint8_t *buf, uint16_t len)
{
    if (buf == NULL && len > 0u) {
        return -1;
    }
    volatile uint8_t sink = 0u;
    for (uint16_t i = 0u; i < len; i++) {
        if (dir == 0u) {
            buf[i] = (uint8_t)(reg + i);
        } else {
            sink = (uint8_t)(sink ^ buf[i]);
        }
    }
    return 0;
}

/* HTS221: unsigned char HTS221_io_write/read(void*, unsigned char, unsigned char*, int) */
unsigned char HTS221_io_write(void *handle, unsigned char WriteAddr, unsigned char *pBuffer, int nBytesToWrite)
{
    (void)handle;
    return (unsigned char)sensor_mstub_xfer(1u, WriteAddr, pBuffer, (uint16_t)nBytesToWrite);
}

unsigned char HTS221_io_read(void *handle, unsigned char ReadAddr, unsigned char *pBuffer, int nBytesToRead)
{
    (void)handle;
    return (unsigned char)sensor_mstub_xfer(0u, ReadAddr, pBuffer, (uint16_t)nBytesToRead);
}

/* LSM6DSL: uint8_t LSM6DSL_io_write/read(void*, uint8_t, uint8_t*, uint16_t) */
uint8_t LSM6DSL_io_write(void *handle, uint8_t WriteAddr, uint8_t *pBuffer, uint16_t nBytesToWrite)
{
    (void)handle;
    return (uint8_t)sensor_mstub_xfer(1u, WriteAddr, pBuffer, nBytesToWrite);
}

uint8_t LSM6DSL_io_read(void *handle, uint8_t ReadAddr, uint8_t *pBuffer, uint16_t nBytesToRead)
{
    (void)handle;
    return (uint8_t)sensor_mstub_xfer(0u, ReadAddr, pBuffer, nBytesToRead);
}

/* LIS2MDL: Funktionszeiger im Kontext (stmdev_write_ptr / stmdev_read_ptr) */
int32_t mstub_lis_write(void *handle, uint8_t reg, const uint8_t *buf, uint16_t len)
{
    (void)handle;
    return sensor_mstub_xfer(1u, reg, (uint8_t *)buf, len);
}

int32_t mstub_lis_read(void *handle, uint8_t reg, uint8_t *buf, uint16_t len)
{
    (void)handle;
    return sensor_mstub_xfer(0u, reg, buf, len);
}
