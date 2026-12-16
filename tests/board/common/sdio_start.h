/* sdio_start.h - Vektoren und Einsprung der RAM-Testprogramme. Am Dateiende einbinden, ruft run() auf. */
static void vec_fault(void)
{
#ifdef FAULT_CHIP_OFF
    chip_reset(1);                              /* laufende Chip-Firmware zuerst anhalten */
#endif
    ps("\r\n!!! Fault, CFSR="); px(R(0xE000ED28u), 8); kx(" HFSR=", R(0xE000ED2Cu), 8); nl();
    for (;;) kick();
}

static __attribute__((used, noreturn)) void start_c(void)
{
    uint32_t *p;

    for (p = __bss_start; p < __bss_end; p++) *p = 0u;
    VTOR = (uint32_t)__image_start;
    DEMCR |= 1u << 24;
    CYCCNT = 0u;
    DWT_CTRL |= 1u;
    kick();
    RCC_AHB1ENR |= 0xFu;
    RCC_DCKCFG2 |= 1u << 28;                    /* SDIO-Takt = Systemtakt, keine PLL */
    RCC_APB2ENR |= 1u << 5 | 1u << 11;
    (void)RCC_APB2ENR;
    R(GPIO(PA) + 0x18u) = 1u << 25 | 1u << 24;  /* PA9 und PA8 low, erst danach Ausgang */
    pin(PA, 9u, 1u, 0u, 0u);
    pin(PA, 8u, 1u, 0u, 0u);
    pin(PA, 11u, 2u, 0u, 8u);
    R(USART6 + 8u) = 0x8Bu;
    R(USART6 + 12u) = 1u << 13 | 1u << 3;
    g_seed = 0x43362u;
    run();
    S_POWER = 0u;
    S_CLKCR = 0u;
    sdio_pins(0);
    chip_reset(1);
    kv("=== ENDE: bestanden ", g_pass); kv(" nicht bestanden ", g_fail); nl();
    for (;;) kick();
}
__attribute__((naked, used)) void entry(void)
{
    __asm volatile("cpsid i\n ldr r0, =__stack_top\n msr msp, r0\n b start_c\n .ltorg\n");
}

__attribute__((section(".vectors"), used)) static void *const k_vec[16] = {
    __stack_top, (void *)entry, (void *)vec_fault, (void *)vec_fault, (void *)vec_fault, (void *)vec_fault, (void *)vec_fault
#ifdef TICK_HANDLER
    , [15] = (void *)TICK_HANDLER                /* SysTick */
#endif
};
