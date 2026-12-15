/*
 * MESS-PORT, KEIN PRODUKTIONSCODE. Siehe i2c1_reg_meas.h.
 * Register und Bitpositionen geprüft gegen stm32f412zx.h (MXCHIP-SDK, TARGET_MXCHIP/TARGET_AZ3166/device).
 */
#include <stddef.h>
#include "i2c1_reg_meas.h"

#define RCC_AHB1ENR  (*(volatile uint32_t *)0x40023830UL)
#define RCC_APB1ENR   (*(volatile uint32_t *)0x40023840UL)
#define RCC_AHB1_GPIOB_EN   (1UL << 1)    /* RCC_AHB1ENR_GPIOBEN */
#define RCC_APB1_I2C1_EN    (1UL << 21)   /* RCC_APB1ENR_I2C1EN */

#define GPIOB_MODER   (*(volatile uint32_t *)0x40020400UL)
#define GPIOB_OTYPER  (*(volatile uint32_t *)0x40020404UL)
#define GPIOB_OSPEEDR (*(volatile uint32_t *)0x40020408UL)
#define GPIOB_PUPDR   (*(volatile uint32_t *)0x4002040CUL)
#define GPIOB_AFRH    (*(volatile uint32_t *)0x40020424UL)

#define I2C1_CR1    (*(volatile uint32_t *)0x40005400UL)
#define I2C1_CR2    (*(volatile uint32_t *)0x40005404UL)
#define I2C1_DR     (*(volatile uint32_t *)0x40005410UL)
#define I2C1_SR1    (*(volatile uint32_t *)0x40005414UL)
#define I2C1_SR2    (*(volatile uint32_t *)0x40005418UL)
#define I2C1_CCR    (*(volatile uint32_t *)0x4000541CUL)
#define I2C1_TRISE  (*(volatile uint32_t *)0x40005420UL)

#define I2C_CR1_PE     (1UL << 0)
#define I2C_CR1_START  (1UL << 8)
#define I2C_CR1_STOP   (1UL << 9)
#define I2C_CR1_ACK    (1UL << 10)
#define I2C_CR1_POS    (1UL << 11)
#define I2C_SR1_SB     (1UL << 0)
#define I2C_SR1_ADDR   (1UL << 1)
#define I2C_SR1_BTF    (1UL << 2)
#define I2C_SR1_RXNE   (1UL << 6)
#define I2C_SR1_TXE    (1UL << 7)
#define I2C_SR1_BERR   (1UL << 8)
#define I2C_SR1_ARLO   (1UL << 9)
#define I2C_SR1_AF     (1UL << 10)
#define I2C_SR2_BUSY   (1UL << 1)

#define PCLK1_MHZ        16u
#define I2C1M_CCR_100K   (PCLK1_MHZ * 1000u / 200u)   /* Standardmodus: PCLK / (2 * 100 kHz) = 80 */
#define I2C1M_WAIT_MAX   20000u

/* Wartet, bis ein SR1-Bit gesetzt ist. Fehlerbits werden als Fehler gemeldet. */
static int32_t wait_sr1(uint32_t mask)
{
    for (uint32_t n = 0u; n < I2C1M_WAIT_MAX; n++) {
        uint32_t sr1 = I2C1_SR1;
        if ((sr1 & I2C_SR1_AF) != 0u) {
            I2C1_SR1 = sr1 & ~I2C_SR1_AF;
            return I2C1M_ERR_NACK;
        }
        if ((sr1 & (I2C_SR1_BERR | I2C_SR1_ARLO)) != 0u) {
            return I2C1M_ERR_BUS;
        }
        if ((sr1 & mask) != 0u) {
            return I2C1M_OK;
        }
    }
    return I2C1M_ERR_TOUT;
}

static int32_t start_cond(void)
{
    for (uint32_t n = 0u; n < I2C1M_WAIT_MAX; n++) {
        if ((I2C1_SR2 & I2C_SR2_BUSY) == 0u) {
            I2C1_CR1 |= I2C_CR1_START;
            return wait_sr1(I2C_SR1_SB);
        }
    }
    return I2C1M_ERR_TOUT;
}

static int32_t send_addr(uint8_t addr7, uint8_t read)
{
    I2C1_DR = (uint32_t)((addr7 << 1) | (read ? 1u : 0u));
    int32_t s = wait_sr1(I2C_SR1_ADDR);
    if (s != I2C1M_OK) {
        return s;
    }
    (void)I2C1_SR1;      /* ADDR löschen: SR1 und SR2 lesen */
    (void)I2C1_SR2;
    return I2C1M_OK;
}

static int32_t send_byte(uint8_t b)
{
    int32_t s = wait_sr1(I2C_SR1_TXE);
    if (s == I2C1M_OK) {
        I2C1_DR = b;
    }
    return s;
}

void i2c1m_init(void)
{
    RCC_AHB1ENR |= RCC_AHB1_GPIOB_EN;
    RCC_APB1ENR |= RCC_APB1_I2C1_EN;

    /* PB8 = SCL, PB9 = SDA: Alternativfunktion (MODER 10), Open-Drain, Pull-up, AF4 */
    GPIOB_MODER   = (GPIOB_MODER & ~((3UL << 16) | (3UL << 18))) | ((2UL << 16) | (2UL << 18));
    GPIOB_OTYPER  |= (1UL << 8) | (1UL << 9);
    GPIOB_OSPEEDR |= (3UL << 16) | (3UL << 18);
    GPIOB_PUPDR   = (GPIOB_PUPDR & ~((3UL << 16) | (3UL << 18))) | ((1UL << 16) | (1UL << 18));
    GPIOB_AFRH    = (GPIOB_AFRH & ~((0xFUL << 0) | (0xFUL << 4))) | ((4UL << 0) | (4UL << 4));

    I2C1_CR1 &= ~I2C_CR1_PE;
    I2C1_CR2   = PCLK1_MHZ;            /* FREQ = PCLK1 in MHz */
    I2C1_CCR   = I2C1M_CCR_100K;
    I2C1_TRISE = PCLK1_MHZ + 1u;
    I2C1_CR1  |= I2C_CR1_PE;
}

int32_t i2c1m_write_reg(uint8_t addr7, uint8_t reg, const uint8_t *buf, uint16_t len)
{
    if (len > 0u && buf == NULL) {
        return I2C1M_ERR_ARG;
    }
    int32_t s = start_cond();
    if (s != I2C1M_OK) { goto stop; }
    s = send_addr(addr7, 0u);
    if (s != I2C1M_OK) { goto stop; }
    s = send_byte(reg);
    for (uint16_t i = 0u; s == I2C1M_OK && i < len; i++) {
        s = send_byte(buf[i]);
    }
    if (s == I2C1M_OK) {
        s = wait_sr1(I2C_SR1_BTF);
    }
stop:
    I2C1_CR1 |= I2C_CR1_STOP;
    return s;
}

int32_t i2c1m_read_reg(uint8_t addr7, uint8_t reg, uint8_t *buf, uint16_t len)
{
    if (len == 0u || buf == NULL) {
        return I2C1M_ERR_ARG;
    }
    /* Registeradresse schreiben, dann wiederholter Start zum Lesen */
    int32_t s = start_cond();
    if (s != I2C1M_OK) { goto stop; }
    s = send_addr(addr7, 0u);
    if (s != I2C1M_OK) { goto stop; }
    s = send_byte(reg);
    if (s == I2C1M_OK) { s = wait_sr1(I2C_SR1_BTF); }
    if (s != I2C1M_OK) { goto stop; }

    s = start_cond();
    if (s != I2C1M_OK) { goto stop; }

    if (len == 1u) {
        I2C1_CR1 &= ~I2C_CR1_ACK;
        s = send_addr(addr7, 1u);
        if (s != I2C1M_OK) { goto stop; }
        I2C1_CR1 |= I2C_CR1_STOP;
        s = wait_sr1(I2C_SR1_RXNE);
        if (s == I2C1M_OK) { buf[0] = (uint8_t)I2C1_DR; }
        I2C1_CR1 |= I2C_CR1_ACK;
        return s;
    }
    if (len == 2u) {
        /* Zwei-Byte-Lesen nach RM0402 (POS-Modus): NACK auf das zweite Byte, STOP nach BTF */
        I2C1_CR1 |= I2C_CR1_POS;
        I2C1_CR1 &= ~I2C_CR1_ACK;
        s = send_addr(addr7, 1u);
        if (s != I2C1M_OK) { I2C1_CR1 &= ~I2C_CR1_POS; goto stop; }
        s = wait_sr1(I2C_SR1_BTF);
        I2C1_CR1 |= I2C_CR1_STOP;
        if (s == I2C1M_OK) {
            buf[0] = (uint8_t)I2C1_DR;
            buf[1] = (uint8_t)I2C1_DR;
        }
        I2C1_CR1 &= ~I2C_CR1_POS;
        I2C1_CR1 |= I2C_CR1_ACK;
        return s;
    }
    /* len >= 3: ACK an, letzte beiden Bytes nach RM0402 */
    I2C1_CR1 |= I2C_CR1_ACK;
    s = send_addr(addr7, 1u);
    if (s != I2C1M_OK) { goto stop; }
    for (uint16_t i = 0u; s == I2C1M_OK && i + 3u < len; i++) {
        s = wait_sr1(I2C_SR1_RXNE);
        if (s == I2C1M_OK) { buf[i] = (uint8_t)I2C1_DR; }
    }
    if (s == I2C1M_OK) { s = wait_sr1(I2C_SR1_BTF); }
    if (s == I2C1M_OK) {
        I2C1_CR1 &= ~I2C_CR1_ACK;
        buf[len - 3u] = (uint8_t)I2C1_DR;
        I2C1_CR1 |= I2C_CR1_STOP;
        buf[len - 2u] = (uint8_t)I2C1_DR;
        s = wait_sr1(I2C_SR1_RXNE);
        if (s == I2C1M_OK) { buf[len - 1u] = (uint8_t)I2C1_DR; }
    }
    I2C1_CR1 |= I2C_CR1_ACK;
    return s;
stop:
    I2C1_CR1 |= I2C_CR1_STOP;
    return s;
}
