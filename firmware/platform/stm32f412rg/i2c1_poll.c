/*
 * I2C1, Polling-Master. Reines C auf Registerebene, ohne HAL. Keine Interrupts.
 * NICHT IM RELEASE-PFAD. Nicht hardwaregeprüft. Siehe i2c1_poll.h.
 *
 * Register-Adressen: STM32F412 RM0402 bzw. MXCHIP-SDK stm32f412zx.h (I2C1_BASE 0x40005400),
 * GPIOB_BASE 0x40020400, RCC_BASE 0x40023800.
 * Lese-Sequenzen für 1, 2 und n >= 3 Bytes folgen RM0402, Abschnitt I2C-Master-Empfang.
 */
#include "i2c1_poll.h"

#define RCC_AHB1ENR       (*(volatile uint32_t *)0x40023830UL)
#define RCC_APB1ENR       (*(volatile uint32_t *)0x40023840UL)
#define RCC_AHB1_GPIOB_EN (1UL << 1)
#define RCC_APB1_I2C1_EN  (1UL << 21)

#define GPIOB_MODER       (*(volatile uint32_t *)0x40020400UL)
#define GPIOB_OTYPER      (*(volatile uint32_t *)0x40020404UL)
#define GPIOB_OSPEEDR     (*(volatile uint32_t *)0x40020408UL)
#define GPIOB_PUPDR       (*(volatile uint32_t *)0x4002040CUL)
#define GPIOB_AFRH        (*(volatile uint32_t *)0x40020424UL)

#define I2C1_CR1          (*(volatile uint32_t *)0x40005400UL)
#define I2C1_CR2          (*(volatile uint32_t *)0x40005404UL)
#define I2C1_DR           (*(volatile uint32_t *)0x40005410UL)
#define I2C1_SR1          (*(volatile uint32_t *)0x40005414UL)
#define I2C1_SR2          (*(volatile uint32_t *)0x40005418UL)
#define I2C1_CCR          (*(volatile uint32_t *)0x4000541CUL)
#define I2C1_TRISE        (*(volatile uint32_t *)0x40005420UL)

#define I2C_CR1_PE        (1UL << 0)
#define I2C_CR1_START     (1UL << 8)
#define I2C_CR1_STOP      (1UL << 9)
#define I2C_CR1_ACK       (1UL << 10)
#define I2C_CR1_POS       (1UL << 11)
#define I2C_SR1_SB        (1UL << 0)
#define I2C_SR1_ADDR      (1UL << 1)
#define I2C_SR1_BTF       (1UL << 2)
#define I2C_SR1_RXNE      (1UL << 6)
#define I2C_SR1_TXE       (1UL << 7)
#define I2C_SR1_BERR      (1UL << 8)
#define I2C_SR1_ARLO      (1UL << 9)
#define I2C_SR1_AF        (1UL << 10)
#define I2C_SR2_BUSY      (1UL << 1)
#define I2C_CCR_FS        (1UL << 15)

#define I2C1_POLL_WAIT_MAX 20000u

static int g_i2c1_poll_ready = 0;

/* Abschalten (Abbruchverhalten, 2.33 B): PE = 0 gibt SCL und SDA frei. Danach liefern alle
 * Zugriffe ARG, bis i2c1_poll_init() erneut aufgerufen wird. */
void i2c1_poll_disable(void)
{
    I2C1_CR1 &= ~I2C_CR1_PE;
    g_i2c1_poll_ready = 0;
}

int i2c1_poll_init(i2c1_poll_speed_t speed)
{
    if (speed != I2C1_POLL_SPEED_100K && speed != I2C1_POLL_SPEED_400K) {
        return I2C1_POLL_ERR_ARG;
    }

    if (!g_i2c1_poll_ready) {
        RCC_AHB1ENR |= RCC_AHB1_GPIOB_EN;
        RCC_APB1ENR |= RCC_APB1_I2C1_EN;

        /* PB8 (SCL) und PB9 (SDA): Alternativfunktion (MODER = 10), Open-Drain, Pull-up, AF4 */
        GPIOB_MODER    = (GPIOB_MODER & ~((3UL << 16) | (3UL << 18))) | ((2UL << 16) | (2UL << 18));
        GPIOB_OTYPER  |= (1UL << 8) | (1UL << 9);
        GPIOB_OSPEEDR |= (3UL << 16) | (3UL << 18);
        GPIOB_PUPDR    = (GPIOB_PUPDR & ~((3UL << 16) | (3UL << 18))) | ((1UL << 16) | (1UL << 18));
        GPIOB_AFRH     = (GPIOB_AFRH & ~((0xFUL) | (0xFUL << 4))) | (4UL) | (4UL << 4);
    }

    /* Takt nur bei PE = 0 änderbar. FREQ = 16 MHz (PCLK1). */
    I2C1_CR1 &= ~I2C_CR1_PE;
    I2C1_CR2   = 16u;
    if (speed == I2C1_POLL_SPEED_100K) {
        I2C1_CCR   = 80u;          /* 16 MHz / (2 * 80) = 100 kHz */
        I2C1_TRISE = 17u;          /* 1000 ns / 62,5 ns + 1 */
    } else {
        I2C1_CCR   = I2C_CCR_FS | 14u;  /* DUTY = 0: 16 MHz / (3 * 14) = ca. 381 kHz */
        I2C1_TRISE = 6u;           /* 300 ns / 62,5 ns + 1, aufgerundet */
    }
    /* ACK ist für Lesezugriffe Pflicht. Die Lesepfade setzen es für Sonderfälle um und stellen es zurück. */
    I2C1_CR1 |= I2C_CR1_ACK | I2C_CR1_PE;

    g_i2c1_poll_ready = 1;
    return I2C1_POLL_OK;
}

/* Wartet auf ein Bit in SR1. Liefert OK, TIMEOUT, NACK (AF) oder BUS (BERR/ARLO). */
static int wait_sr1(uint32_t mask)
{
    for (uint32_t i = 0u; i < I2C1_POLL_WAIT_MAX; ++i) {
        uint32_t sr1 = I2C1_SR1;
        if (sr1 & I2C_SR1_AF) {
            return I2C1_POLL_ERR_NACK;
        }
        if (sr1 & (I2C_SR1_BERR | I2C_SR1_ARLO)) {
            return I2C1_POLL_ERR_BUS;
        }
        if (sr1 & mask) {
            return I2C1_POLL_OK;
        }
    }
    return I2C1_POLL_ERR_TIMEOUT;
}

/* ADDR löschen: SR1 und SR2 lesen. */
static void clear_addr(void)
{
    (void)I2C1_SR1;
    (void)I2C1_SR2;
}

/* Wartet, bis STOP von der Hardware gelöscht ist. Setzt nichts. */
static int wait_stop_done(void)
{
    for (uint32_t i = 0u; i < I2C1_POLL_WAIT_MAX; ++i) {
        if ((I2C1_CR1 & I2C_CR1_STOP) == 0u) {
            return I2C1_POLL_OK;
        }
    }
    return I2C1_POLL_ERR_TIMEOUT;
}

/* Fehlerpfad: Fehlerflags löschen (rc_w0), STOP senden, auf dessen Ende warten. */
static int send_stop(void)
{
    I2C1_SR1 = I2C1_SR1 & ~(I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO);
    I2C1_CR1 |= I2C_CR1_STOP;
    return wait_stop_done();
}

static int bus_idle(void)
{
    for (uint32_t i = 0u; i < I2C1_POLL_WAIT_MAX; ++i) {
        if ((I2C1_SR2 & I2C_SR2_BUSY) == 0u) {
            return I2C1_POLL_OK;
        }
    }
    return I2C1_POLL_ERR_BUS;
}

int i2c1_poll_write(uint8_t addr7, const uint8_t *head, size_t head_len,
                    const uint8_t *body, size_t body_len)
{
    int rc;
    size_t k;

    if (!g_i2c1_poll_ready) {
        return I2C1_POLL_ERR_ARG;
    }
    if (addr7 > 0x7Fu) {
        return I2C1_POLL_ERR_ARG;
    }
    if ((head_len > 0u && head == 0) || (body_len > 0u && body == 0)) {
        return I2C1_POLL_ERR_ARG;
    }
    if (head_len + body_len == 0u) {
        return I2C1_POLL_ERR_ARG;
    }

    rc = bus_idle();
    if (rc != I2C1_POLL_OK) {
        return rc;
    }

    I2C1_CR1 |= I2C_CR1_START;
    rc = wait_sr1(I2C_SR1_SB);
    if (rc != I2C1_POLL_OK) {
        (void)send_stop();
        return rc;
    }
    I2C1_DR = (uint32_t)((addr7 << 1) & 0xFEu);
    rc = wait_sr1(I2C_SR1_ADDR);
    if (rc != I2C1_POLL_OK) {
        (void)send_stop();
        return rc;
    }
    clear_addr();

    for (k = 0u; k < head_len; ++k) {
        rc = wait_sr1(I2C_SR1_TXE);
        if (rc != I2C1_POLL_OK) {
            (void)send_stop();
            return rc;
        }
        I2C1_DR = head[k];
    }
    for (k = 0u; k < body_len; ++k) {
        rc = wait_sr1(I2C_SR1_TXE);
        if (rc != I2C1_POLL_OK) {
            (void)send_stop();
            return rc;
        }
        I2C1_DR = body[k];
    }

    rc = wait_sr1(I2C_SR1_BTF);
    if (rc != I2C1_POLL_OK) {
        (void)send_stop();
        return rc;
    }
    I2C1_CR1 |= I2C_CR1_STOP;
    return wait_stop_done();
}

/* Empfangsteil eines Lesezugriffs. Vorausgesetzt: Adresse + R wurde gesendet. */
static int receive(uint8_t *buf, size_t len)
{
    int rc;
    size_t i;

    if (len == 1u) {
        /* ACK aus, bevor ADDR gelöscht wird. STOP vor dem Lesen des Bytes. */
        I2C1_CR1 &= ~I2C_CR1_ACK;
        rc = wait_sr1(I2C_SR1_ADDR);
        if (rc != I2C1_POLL_OK) return rc;
        clear_addr();
        I2C1_CR1 |= I2C_CR1_STOP;
        rc = wait_sr1(I2C_SR1_RXNE);
        if (rc != I2C1_POLL_OK) return rc;
        buf[0] = (uint8_t)I2C1_DR;
        return I2C1_POLL_OK;
    }

    if (len == 2u) {
        /* POS: ACK bezieht sich auf das nächste Byte. Ablauf nach RM0402. */
        I2C1_CR1 |= I2C_CR1_POS | I2C_CR1_ACK;
        rc = wait_sr1(I2C_SR1_ADDR);
        if (rc != I2C1_POLL_OK) return rc;
        clear_addr();
        I2C1_CR1 &= ~I2C_CR1_ACK;
        rc = wait_sr1(I2C_SR1_BTF);
        if (rc != I2C1_POLL_OK) return rc;
        I2C1_CR1 |= I2C_CR1_STOP;
        buf[0] = (uint8_t)I2C1_DR;
        buf[1] = (uint8_t)I2C1_DR;
        I2C1_CR1 &= ~I2C_CR1_POS;
        return I2C1_POLL_OK;
    }

    /* len >= 3 */
    rc = wait_sr1(I2C_SR1_ADDR);
    if (rc != I2C1_POLL_OK) return rc;
    clear_addr();
    for (i = 0u; i + 3u < len; ++i) {
        rc = wait_sr1(I2C_SR1_RXNE);
        if (rc != I2C1_POLL_OK) return rc;
        buf[i] = (uint8_t)I2C1_DR;
    }
    rc = wait_sr1(I2C_SR1_BTF);
    if (rc != I2C1_POLL_OK) return rc;
    I2C1_CR1 &= ~I2C_CR1_ACK;
    buf[len - 3u] = (uint8_t)I2C1_DR;
    I2C1_CR1 |= I2C_CR1_STOP;
    buf[len - 2u] = (uint8_t)I2C1_DR;
    rc = wait_sr1(I2C_SR1_RXNE);
    if (rc != I2C1_POLL_OK) return rc;
    buf[len - 1u] = (uint8_t)I2C1_DR;
    return I2C1_POLL_OK;
}

int i2c1_poll_read_reg(uint8_t addr7, uint8_t reg, uint8_t *buf, size_t len)
{
    int rc;
    int rc_stop;

    if (!g_i2c1_poll_ready) {
        return I2C1_POLL_ERR_ARG;
    }
    if (addr7 > 0x7Fu || buf == 0 || len == 0u) {
        return I2C1_POLL_ERR_ARG;
    }

    rc = bus_idle();
    if (rc != I2C1_POLL_OK) {
        return rc;
    }

    /* Teil 1: Adresse + W, Registeradresse */
    I2C1_CR1 |= I2C_CR1_START;
    rc = wait_sr1(I2C_SR1_SB);
    if (rc != I2C1_POLL_OK) goto fail;
    I2C1_DR = (uint32_t)((addr7 << 1) & 0xFEu);
    rc = wait_sr1(I2C_SR1_ADDR);
    if (rc != I2C1_POLL_OK) goto fail;
    clear_addr();
    rc = wait_sr1(I2C_SR1_TXE);
    if (rc != I2C1_POLL_OK) goto fail;
    I2C1_DR = reg;
    rc = wait_sr1(I2C_SR1_BTF);
    if (rc != I2C1_POLL_OK) goto fail;

    /* Teil 2: RESTART, Adresse + R, Empfang */
    I2C1_CR1 |= I2C_CR1_START;
    rc = wait_sr1(I2C_SR1_SB);
    if (rc != I2C1_POLL_OK) goto fail;
    I2C1_DR = (uint32_t)(((addr7 << 1) & 0xFEu) | 0x01u);
    rc = receive(buf, len);
    if (rc != I2C1_POLL_OK) goto fail;

    /* Normalfall: STOP ist gesendet (in receive), auf Ende warten, ACK wiederherstellen */
    rc = wait_stop_done();
    I2C1_CR1 |= I2C_CR1_ACK;
    return rc;

fail:
    rc_stop = send_stop();
    I2C1_CR1 &= ~I2C_CR1_POS;
    I2C1_CR1 |= I2C_CR1_ACK;
    (void)rc_stop;
    return rc;
}

/* Lesen ohne Registeradresse: START, Adresse + R, len Bytes, STOP (fuer Geraete mit Kommandos statt Registern). */
int i2c1_poll_read(uint8_t addr7, uint8_t *buf, size_t len)
{
    int rc;

    if (!g_i2c1_poll_ready) {
        return I2C1_POLL_ERR_ARG;
    }
    if (addr7 > 0x7Fu || buf == 0 || len == 0u) {
        return I2C1_POLL_ERR_ARG;
    }

    rc = bus_idle();
    if (rc != I2C1_POLL_OK) {
        return rc;
    }

    I2C1_CR1 |= I2C_CR1_START;
    rc = wait_sr1(I2C_SR1_SB);
    if (rc != I2C1_POLL_OK) goto fail;
    I2C1_DR = (uint32_t)(((addr7 << 1) & 0xFEu) | 0x01u);
    rc = receive(buf, len);
    if (rc != I2C1_POLL_OK) goto fail;

    rc = wait_stop_done();
    I2C1_CR1 |= I2C_CR1_ACK;
    return rc;

fail:
    (void)send_stop();
    I2C1_CR1 &= ~I2C_CR1_POS;
    I2C1_CR1 |= I2C_CR1_ACK;
    return rc;
}

/* Adressprobe ohne Datenbyte: START, Adresse + W, auf ACK (ADDR) oder NACK (AF) warten, STOP.
 * Rückgabe: OK = Gerät hat mit ACK geantwortet, NACK = keine Antwort unter dieser Adresse. */
int i2c1_poll_probe(uint8_t addr7)
{
    int rc;

    if (!g_i2c1_poll_ready) {
        return I2C1_POLL_ERR_ARG;
    }
    if (addr7 > 0x7Fu) {
        return I2C1_POLL_ERR_ARG;
    }

    rc = bus_idle();
    if (rc != I2C1_POLL_OK) {
        return rc;
    }

    I2C1_CR1 |= I2C_CR1_START;
    rc = wait_sr1(I2C_SR1_SB);
    if (rc != I2C1_POLL_OK) {
        (void)send_stop();
        return rc;
    }
    I2C1_DR = (uint32_t)((addr7 << 1) & 0xFEu);
    rc = wait_sr1(I2C_SR1_ADDR);
    if (rc != I2C1_POLL_OK) {
        (void)send_stop();
        return rc;
    }
    clear_addr();
    I2C1_CR1 |= I2C_CR1_STOP;
    return wait_stop_done();
}
