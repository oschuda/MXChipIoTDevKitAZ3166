/*
 * Startup-Code für STM32F412RG (Phase 1, AP 2).
 *
 * Eigene Umsetzung nach ARMv7-M-Konvention. Die Belegung der Vektortabelle (16 Cortex-M4-
 * Einträge, danach IRQ 0 bis 95 an Position 16 + IRQ) folgt der Gerätebeschreibung, wie sie
 * im Referenzcode vorliegt (eclipse-threadx/iot-devkit, startup_stm32f412rx.s, REF-012).
 * Kein Code übernommen, die Reihenfolge der Bezeichner ist Fakt.
 *
 * Nicht belegte Positionen zeigen auf Default_Handler (Endlosschleife), nie auf 0.
 */

#include <stdint.h>

/* Symbole aus dem Linker-Skript */
extern uint32_t _estack;
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;

extern int main(void);
extern void __libc_init_array(void);

void Reset_Handler(void);

/* Coprocessor Access Control Register: CP10/CP11 (FPU) */
#define SCB_CPACR (*(volatile uint32_t *)0xE000ED88u)

/* Sicherer Standard für alle nicht belegten Ausnahmen und Interrupts */
void Default_Handler(void) __attribute__((naked));

/* Cortex-M4-Ausnahmen: schwach gebunden, eigene Implementierung überschreibt sie. */
void NMI_Handler(void)        __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void)  __attribute__((weak, alias("Default_Handler")));
void MemManage_Handler(void)  __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void)   __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void)        __attribute__((weak, alias("Default_Handler")));
void DebugMon_Handler(void)   __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void)     __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void)    __attribute__((weak, alias("Default_Handler")));

/* STM32F412-Interrupts (schwach gebunden) */
void WWDG_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void PVD_IRQHandler(void)                  __attribute__((weak, alias("Default_Handler")));
void TAMP_STAMP_IRQHandler(void)           __attribute__((weak, alias("Default_Handler")));
void RTC_WKUP_IRQHandler(void)             __attribute__((weak, alias("Default_Handler")));
void FLASH_IRQHandler(void)                __attribute__((weak, alias("Default_Handler")));
void RCC_IRQHandler(void)                  __attribute__((weak, alias("Default_Handler")));
void EXTI0_IRQHandler(void)                __attribute__((weak, alias("Default_Handler")));
void EXTI1_IRQHandler(void)                __attribute__((weak, alias("Default_Handler")));
void EXTI2_IRQHandler(void)                __attribute__((weak, alias("Default_Handler")));
void EXTI3_IRQHandler(void)                __attribute__((weak, alias("Default_Handler")));
void EXTI4_IRQHandler(void)                __attribute__((weak, alias("Default_Handler")));
void DMA1_Stream0_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA1_Stream1_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA1_Stream2_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA1_Stream3_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA1_Stream4_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA1_Stream5_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA1_Stream6_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void ADC_IRQHandler(void)                  __attribute__((weak, alias("Default_Handler")));
void CAN1_TX_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void CAN1_RX0_IRQHandler(void)             __attribute__((weak, alias("Default_Handler")));
void CAN1_RX1_IRQHandler(void)             __attribute__((weak, alias("Default_Handler")));
void CAN1_SCE_IRQHandler(void)             __attribute__((weak, alias("Default_Handler")));
void EXTI9_5_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void TIM1_BRK_TIM9_IRQHandler(void)        __attribute__((weak, alias("Default_Handler")));
void TIM1_UP_TIM10_IRQHandler(void)        __attribute__((weak, alias("Default_Handler")));
void TIM1_TRG_COM_TIM11_IRQHandler(void)   __attribute__((weak, alias("Default_Handler")));
void TIM1_CC_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void TIM2_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void TIM3_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void TIM4_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void I2C1_EV_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void I2C1_ER_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void I2C2_EV_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void I2C2_ER_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void SPI1_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void SPI2_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void USART1_IRQHandler(void)               __attribute__((weak, alias("Default_Handler")));
void USART2_IRQHandler(void)               __attribute__((weak, alias("Default_Handler")));
void USART3_IRQHandler(void)               __attribute__((weak, alias("Default_Handler")));
void EXTI15_10_IRQHandler(void)            __attribute__((weak, alias("Default_Handler")));
void RTC_Alarm_IRQHandler(void)            __attribute__((weak, alias("Default_Handler")));
void OTG_FS_WKUP_IRQHandler(void)          __attribute__((weak, alias("Default_Handler")));
void TIM8_BRK_TIM12_IRQHandler(void)       __attribute__((weak, alias("Default_Handler")));
void TIM8_UP_TIM13_IRQHandler(void)        __attribute__((weak, alias("Default_Handler")));
void TIM8_TRG_COM_TIM14_IRQHandler(void)   __attribute__((weak, alias("Default_Handler")));
void TIM8_CC_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void DMA1_Stream7_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void SDIO_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void TIM5_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void SPI3_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void TIM6_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void TIM7_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void DMA2_Stream0_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA2_Stream1_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA2_Stream2_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA2_Stream3_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA2_Stream4_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DFSDM1_FLT0_IRQHandler(void)          __attribute__((weak, alias("Default_Handler")));
void DFSDM1_FLT1_IRQHandler(void)          __attribute__((weak, alias("Default_Handler")));
void CAN2_TX_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void CAN2_RX0_IRQHandler(void)             __attribute__((weak, alias("Default_Handler")));
void CAN2_RX1_IRQHandler(void)             __attribute__((weak, alias("Default_Handler")));
void CAN2_SCE_IRQHandler(void)             __attribute__((weak, alias("Default_Handler")));
void OTG_FS_IRQHandler(void)               __attribute__((weak, alias("Default_Handler")));
void DMA2_Stream5_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA2_Stream6_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void DMA2_Stream7_IRQHandler(void)         __attribute__((weak, alias("Default_Handler")));
void USART6_IRQHandler(void)               __attribute__((weak, alias("Default_Handler")));
void I2C3_EV_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void I2C3_ER_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void RNG_IRQHandler(void)                  __attribute__((weak, alias("Default_Handler")));
void FPU_IRQHandler(void)                  __attribute__((weak, alias("Default_Handler")));
void SPI4_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void SPI5_IRQHandler(void)                 __attribute__((weak, alias("Default_Handler")));
void QUADSPI_IRQHandler(void)              __attribute__((weak, alias("Default_Handler")));
void FMPI2C1_EV_IRQHandler(void)           __attribute__((weak, alias("Default_Handler")));
void FMPI2C1_ER_IRQHandler(void)           __attribute__((weak, alias("Default_Handler")));

/*
 * Vektortabelle: Position 0 = Stack-Startwert, 1 bis 15 = Cortex-M4-Ausnahmen,
 * 16 + n = IRQ n (n = 0 bis 96). Nicht belegte IRQ-Nummern zeigen auf Default_Handler.
 */
__attribute__((section(".isr_vector"), used))
const void *const g_vector_table[] = {
    /* 0  */ (const void *)&_estack,
    /* 1  */ (const void *)Reset_Handler,
    /* 2  */ (const void *)NMI_Handler,
    /* 3  */ (const void *)HardFault_Handler,
    /* 4  */ (const void *)MemManage_Handler,
    /* 5  */ (const void *)BusFault_Handler,
    /* 6  */ (const void *)UsageFault_Handler,
    /* 7  */ (const void *)Default_Handler,
    /* 8  */ (const void *)Default_Handler,
    /* 9  */ (const void *)Default_Handler,
    /* 10 */ (const void *)Default_Handler,
    /* 11 */ (const void *)SVC_Handler,
    /* 12 */ (const void *)DebugMon_Handler,
    /* 13 */ (const void *)Default_Handler,
    /* 14 */ (const void *)PendSV_Handler,
    /* 15 */ (const void *)SysTick_Handler,
    /* IRQ 0  */ (const void *)WWDG_IRQHandler,
    /* IRQ 1  */ (const void *)PVD_IRQHandler,
    /* IRQ 2  */ (const void *)TAMP_STAMP_IRQHandler,
    /* IRQ 3  */ (const void *)RTC_WKUP_IRQHandler,
    /* IRQ 4  */ (const void *)FLASH_IRQHandler,
    /* IRQ 5  */ (const void *)RCC_IRQHandler,
    /* IRQ 6  */ (const void *)EXTI0_IRQHandler,
    /* IRQ 7  */ (const void *)EXTI1_IRQHandler,
    /* IRQ 8  */ (const void *)EXTI2_IRQHandler,
    /* IRQ 9  */ (const void *)EXTI3_IRQHandler,
    /* IRQ 10 */ (const void *)EXTI4_IRQHandler,
    /* IRQ 11 */ (const void *)DMA1_Stream0_IRQHandler,
    /* IRQ 12 */ (const void *)DMA1_Stream1_IRQHandler,
    /* IRQ 13 */ (const void *)DMA1_Stream2_IRQHandler,
    /* IRQ 14 */ (const void *)DMA1_Stream3_IRQHandler,
    /* IRQ 15 */ (const void *)DMA1_Stream4_IRQHandler,
    /* IRQ 16 */ (const void *)DMA1_Stream5_IRQHandler,
    /* IRQ 17 */ (const void *)DMA1_Stream6_IRQHandler,
    /* IRQ 18 */ (const void *)ADC_IRQHandler,
    /* IRQ 19 */ (const void *)CAN1_TX_IRQHandler,
    /* IRQ 20 */ (const void *)CAN1_RX0_IRQHandler,
    /* IRQ 21 */ (const void *)CAN1_RX1_IRQHandler,
    /* IRQ 22 */ (const void *)CAN1_SCE_IRQHandler,
    /* IRQ 23 */ (const void *)EXTI9_5_IRQHandler,
    /* IRQ 24 */ (const void *)TIM1_BRK_TIM9_IRQHandler,
    /* IRQ 25 */ (const void *)TIM1_UP_TIM10_IRQHandler,
    /* IRQ 26 */ (const void *)TIM1_TRG_COM_TIM11_IRQHandler,
    /* IRQ 27 */ (const void *)TIM1_CC_IRQHandler,
    /* IRQ 28 */ (const void *)TIM2_IRQHandler,
    /* IRQ 29 */ (const void *)TIM3_IRQHandler,
    /* IRQ 30 */ (const void *)TIM4_IRQHandler,
    /* IRQ 31 */ (const void *)I2C1_EV_IRQHandler,
    /* IRQ 32 */ (const void *)I2C1_ER_IRQHandler,
    /* IRQ 33 */ (const void *)I2C2_EV_IRQHandler,
    /* IRQ 34 */ (const void *)I2C2_ER_IRQHandler,
    /* IRQ 35 */ (const void *)SPI1_IRQHandler,
    /* IRQ 36 */ (const void *)SPI2_IRQHandler,
    /* IRQ 37 */ (const void *)USART1_IRQHandler,
    /* IRQ 38 */ (const void *)USART2_IRQHandler,
    /* IRQ 39 */ (const void *)USART3_IRQHandler,
    /* IRQ 40 */ (const void *)EXTI15_10_IRQHandler,
    /* IRQ 41 */ (const void *)RTC_Alarm_IRQHandler,
    /* IRQ 42 */ (const void *)OTG_FS_WKUP_IRQHandler,
    /* IRQ 43 */ (const void *)TIM8_BRK_TIM12_IRQHandler,
    /* IRQ 44 */ (const void *)TIM8_UP_TIM13_IRQHandler,
    /* IRQ 45 */ (const void *)TIM8_TRG_COM_TIM14_IRQHandler,
    /* IRQ 46 */ (const void *)TIM8_CC_IRQHandler,
    /* IRQ 47 */ (const void *)DMA1_Stream7_IRQHandler,
    /* IRQ 48 */ (const void *)Default_Handler,
    /* IRQ 49 */ (const void *)SDIO_IRQHandler,
    /* IRQ 50 */ (const void *)TIM5_IRQHandler,
    /* IRQ 51 */ (const void *)SPI3_IRQHandler,
    /* IRQ 52 */ (const void *)Default_Handler,
    /* IRQ 53 */ (const void *)Default_Handler,
    /* IRQ 54 */ (const void *)TIM6_IRQHandler,
    /* IRQ 55 */ (const void *)TIM7_IRQHandler,
    /* IRQ 56 */ (const void *)DMA2_Stream0_IRQHandler,
    /* IRQ 57 */ (const void *)DMA2_Stream1_IRQHandler,
    /* IRQ 58 */ (const void *)DMA2_Stream2_IRQHandler,
    /* IRQ 59 */ (const void *)DMA2_Stream3_IRQHandler,
    /* IRQ 60 */ (const void *)DMA2_Stream4_IRQHandler,
    /* IRQ 61 */ (const void *)DFSDM1_FLT0_IRQHandler,
    /* IRQ 62 */ (const void *)DFSDM1_FLT1_IRQHandler,
    /* IRQ 63 */ (const void *)CAN2_TX_IRQHandler,
    /* IRQ 64 */ (const void *)CAN2_RX0_IRQHandler,
    /* IRQ 65 */ (const void *)CAN2_RX1_IRQHandler,
    /* IRQ 66 */ (const void *)CAN2_SCE_IRQHandler,
    /* IRQ 67 */ (const void *)OTG_FS_IRQHandler,
    /* IRQ 68 */ (const void *)DMA2_Stream5_IRQHandler,
    /* IRQ 69 */ (const void *)DMA2_Stream6_IRQHandler,
    /* IRQ 70 */ (const void *)DMA2_Stream7_IRQHandler,
    /* IRQ 71 */ (const void *)USART6_IRQHandler,
    /* IRQ 72 */ (const void *)I2C3_EV_IRQHandler,
    /* IRQ 73 */ (const void *)I2C3_ER_IRQHandler,
    /* IRQ 74 */ (const void *)Default_Handler,
    /* IRQ 75 */ (const void *)Default_Handler,
    /* IRQ 76 */ (const void *)Default_Handler,
    /* IRQ 77 */ (const void *)Default_Handler,
    /* IRQ 78 */ (const void *)Default_Handler,
    /* IRQ 79 */ (const void *)Default_Handler,
    /* IRQ 80 */ (const void *)RNG_IRQHandler,
    /* IRQ 81 */ (const void *)FPU_IRQHandler,
    /* IRQ 82 */ (const void *)Default_Handler,
    /* IRQ 83 */ (const void *)Default_Handler,
    /* IRQ 84 */ (const void *)SPI4_IRQHandler,
    /* IRQ 85 */ (const void *)SPI5_IRQHandler,
    /* IRQ 86 */ (const void *)Default_Handler,
    /* IRQ 87 */ (const void *)Default_Handler,
    /* IRQ 88 */ (const void *)Default_Handler,
    /* IRQ 89 */ (const void *)Default_Handler,
    /* IRQ 90 */ (const void *)Default_Handler,
    /* IRQ 91 */ (const void *)Default_Handler,
    /* IRQ 92 */ (const void *)QUADSPI_IRQHandler,
    /* IRQ 93 */ (const void *)Default_Handler,
    /* IRQ 94 */ (const void *)Default_Handler,
    /* IRQ 95 */ (const void *)FMPI2C1_EV_IRQHandler,
    /* IRQ 96 */ (const void *)FMPI2C1_ER_IRQHandler,
};

_Static_assert(sizeof(g_vector_table) / sizeof(g_vector_table[0]) == 16 + 97,
               "Vektortabelle: 16 Kern-Eintraege und IRQ 0 bis 96 erwartet");

/* Unbehandelte Ausnahme oder Interrupt: Stapelzeiger und EXC_RETURN an fault_report (fault.cpp). */
void Default_Handler(void)
{
    __asm volatile(
        "tst lr, #4      \n"
        "ite eq          \n"
        "mrseq r0, msp   \n"
        "mrsne r0, psp   \n"
        "mov r1, lr      \n"
        "b fault_report  \n");
}

void Reset_Handler(void)
{
    /* Gebaut wird mit -mfloat-abi=hard: FPU freigeben, bevor irgendein FP-Befehl laufen kann */
    SCB_CPACR |= (0xFu << 20);
    __asm volatile("dsb");
    __asm volatile("isb");

    /* .data aus dem Flash nach RAM kopieren */
    uint32_t *src = &_sidata;
    uint32_t *dst = &_sdata;
    while (dst < &_edata) {
        *dst++ = *src++;
    }

    /* .bss mit Nullen füllen */
    dst = &_sbss;
    while (dst < &_ebss) {
        *dst++ = 0u;
    }

    /* C++-Konstruktoren und C-Bibliothek initialisieren, dann Anwendung starten */
    __libc_init_array();
    (void)main();

    /* main darf nicht zurückkehren */
    for (;;) {
    }
}
