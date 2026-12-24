/*
 * sys_flash_stm32.c - Flash loeschen und programmieren (STM32F412RG, RM0402 Kapitel 3), nur Sektor 10 und 11.
 *
 * Waehrend eines Loeschens oder Programmierens stehen Befehls- und Datenabrufe aus dem Flash. Deshalb laufen die
 * Schleifen aus dem RAM (Abschnitt .ramfunc, im Linkerskript Teil von .data), mit gesperrten Interrupts, und treten den
 * Watchdog (IWDG_KR = 0xAAAA) in jedem Durchlauf. Gemessen wird mit DWT_CYCCNT (16 MHz): groesster Abstand zwischen Tritten.
 * Die Vektortabelle liegt im Flash: ohne Interrupts wird sie nicht gebraucht. Verhalten auf dem Board: UNGEMESSEN.
 */
#include "sys_hw.h"

#ifndef SYS_HW_MOCK                           /* Host-Test (tests/host/test_hw.c) lenkt die Zugriffe um */
#define R(a) (*(volatile uint32_t *)(a))
#define MEM8(a) ((const volatile uint8_t *)(a))
#define IRQ_SAVE(v)    __asm volatile("mrs %0, primask\n cpsid i" : "=r"(v) :: "memory")
#define IRQ_RESTORE(v) __asm volatile("msr primask, %0" :: "r"(v) : "memory")
#define RAMFUNC __attribute__((section(".ramfunc"), noinline, long_call))
#endif
#define FLASH_BASE 0x40023C00u
#define FL_ACR  R(FLASH_BASE + 0x00u)
#define FL_KEYR R(FLASH_BASE + 0x04u)
#define FL_SR   R(FLASH_BASE + 0x0Cu)
#define FL_CR   R(FLASH_BASE + 0x10u)
#define FL_BSY  (1u << 16)
#define FL_ERR  ((1u << 1) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7))     /* OPERR WRPERR PGAERR PGPERR PGSERR */
#define IWDG_KR R(0x40003000u)
#define CYCCNT  R(0xE0001004u)
#define DWT_CTRL R(0xE0001000u)
#define DEMCR   R(0xE000EDFCu)

static const uint32_t k_base[2] = { 0x080C0000u, 0x080E0000u };                  /* Sektor 10, 11 */

void sys_hw_cycles_init(void)
{
    DEMCR |= 1u << 24;
    CYCCNT = 0u;
    DWT_CTRL |= 1u;
}

/* Alles in diesem Block laeuft aus dem RAM und ruft nichts im Flash auf. */
RAMFUNC static uint32_t wait_idle(uint32_t t0, uint32_t *last, uint32_t *max_gap, uint32_t limit_cycles)
{
    for (;;) {
        uint32_t now = CYCCNT;

        if ((FL_SR & FL_BSY) == 0u) {
            if (now - *last > *max_gap) *max_gap = now - *last;
            return 0u;
        }
        if (now - t0 > limit_cycles) return 1u;                                  /* aufgegeben: nicht mehr treten, der Watchdog setzt zurueck */
        IWDG_KR = 0xAAAAu;
        if (now - *last > *max_gap) *max_gap = now - *last;
        *last = now;
    }
}

/* Caches zuruecksetzen geht nur, solange sie aus sind (RM0402, FLASH_ACR). Danach der alte Stand. */
RAMFUNC static void cache_reset(uint32_t acr)
{
    uint32_t off = acr & ~((1u << 9) | (1u << 10));

    FL_ACR = off | (1u << 11) | (1u << 12);
    FL_ACR = off;
    FL_ACR = acr;
}

RAMFUNC static uint32_t ram_erase(uint32_t sector, uint32_t *total, uint32_t *max_gap, uint32_t limit_cycles)
{
    uint32_t primask, acr, t0, last, abort;

    IRQ_SAVE(primask);
    acr = FL_ACR;
    FL_ACR = acr & ~((1u << 9) | (1u << 10));                                    /* Befehls- und Datencache aus */
    IWDG_KR = 0xAAAAu;
    t0 = CYCCNT; last = t0; *max_gap = 0u;
    FL_SR = FL_ERR | 1u;                                                         /* alte Fehler loeschen */
    FL_CR = (FL_CR & ~((0xFu << 3) | (3u << 8))) | (2u << 8) | (1u << 1) | (sector << 3);     /* SER, SNB, PSIZE x32 */
    FL_CR |= 1u << 16;                                                           /* STRT */
    abort = wait_idle(t0, &last, max_gap, limit_cycles);
    *total = CYCCNT - t0;
    if (!abort) { FL_CR &= ~((1u << 1) | (0xFu << 3)); }
    cache_reset(acr);
    abort = abort | ((FL_SR & FL_ERR) != 0u ? 2u : 0u);
    IRQ_RESTORE(primask);
    return abort;
}

RAMFUNC static uint32_t ram_program(uint32_t addr, const uint32_t *w, uint32_t n, uint32_t *total, uint32_t *max_gap, uint32_t limit_cycles)
{
    uint32_t primask, acr, t0, last, i, abort = 0u;

    IRQ_SAVE(primask);
    acr = FL_ACR;
    FL_ACR = acr & ~((1u << 9) | (1u << 10));
    IWDG_KR = 0xAAAAu;
    t0 = CYCCNT; last = t0; *max_gap = 0u;
    FL_SR = FL_ERR | 1u;
    FL_CR = (FL_CR & ~(3u << 8)) | (2u << 8) | 1u;                               /* PG, PSIZE x32 */
    for (i = 0; i < n && abort == 0u; i++) {
        R(addr + 4u * i) = w[i];
        abort = wait_idle(t0, &last, max_gap, limit_cycles);
        if ((FL_SR & FL_ERR) != 0u) abort |= 2u;
    }
    *total = CYCCNT - t0;
    if (!(abort & 1u)) FL_CR &= ~1u;
    cache_reset(acr);
    IRQ_RESTORE(primask);
    return abort;
}

static void unlock(void)
{
    if (FL_CR & (1u << 31)) { FL_KEYR = 0x45670123u; FL_KEYR = 0xCDEF89ABu; }
}
static void lock(void) { FL_CR |= 1u << 31; }

static int h_read(void *ctx, uint32_t sector, uint32_t off, uint8_t *buf, uint32_t len)
{
    const volatile uint8_t *p;
    uint32_t i;

    (void)ctx;
    if (sector < 10u || sector > 11u || off > 0x20000u || len > 0x20000u - off) return -1;
    p = MEM8(k_base[sector - 10u] + off);
    for (i = 0; i < len; i++) buf[i] = p[i];
    return 0;
}
static void fill(sys_flash_meas_t *m, uint32_t cycles, uint32_t gap, uint32_t abort)
{
    m->total_us = cycles / SYS_HW_CPU_MHZ;
    m->max_gap_us = gap / SYS_HW_CPU_MHZ;
    m->aborted = (uint8_t)((abort & 1u) != 0u);
}
static int h_erase(void *ctx, uint32_t sector, sys_flash_meas_t *m)
{
    uint32_t total = 0u, gap = 0u, ab;

    (void)ctx;
    if (sector < 10u || sector > 11u) return -1;                                 /* nie Abbild (Sektor 0-5) oder Blob-Bereich (6, 7) */
    unlock();
    ab = ram_erase(sector, &total, &gap, SYS_FLASH_ABORT_MS * 1000u * SYS_HW_CPU_MHZ);
    lock();
    fill(m, total, gap, ab);
    return (ab & 2u) ? -1 : 0;
}
static int h_program(void *ctx, uint32_t sector, uint32_t off, const uint8_t *buf, uint32_t len, sys_flash_meas_t *m)
{
    uint32_t w[81], n = len / 4u, i, total = 0u, gap = 0u, ab;                    /* Datensatz: 316 Byte = 79 Worte, mit MAC-Adresse 324 Byte = 81 Worte */

    (void)ctx;
    if (sector < 10u || sector > 11u || (off & 3u) || (len & 3u) || n > 81u || off > 0x20000u || len > 0x20000u - off) return -1;
    for (i = 0; i < n; i++) w[i] = (uint32_t)buf[4u*i] | (uint32_t)buf[4u*i+1u] << 8 | (uint32_t)buf[4u*i+2u] << 16 | (uint32_t)buf[4u*i+3u] << 24;
    unlock();
    ab = ram_program(k_base[sector - 10u] + off, w, n, &total, &gap, SYS_FLASH_ABORT_MS * 1000u * SYS_HW_CPU_MHZ);
    lock();
    for (i = 0; i < n; i++) w[i] = 0u;
    fill(m, total, gap, ab);
    return (ab & 2u) ? -1 : 0;
}

const sys_flash_hw_t *sys_flash_stm32(void)
{
    static const sys_flash_hw_t hw = { 0, h_read, h_erase, h_program };

    return &hw;
}
