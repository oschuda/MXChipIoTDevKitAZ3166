/*
 * Registeradressen für STM32F412RG (Phase 1, AP 2 und AP 4).
 *
 * Quellen: ARMv7-M Architekturhandbuch (SysTick), STM32F412 Referenzhandbuch RM0402 (RCC, GPIO, USART, IWDG).
 * Adressen und Bitpositionen sind [PLAUSIBEL], bis sie gegen RM0402 und das Board geprüft sind.
 * Zugriffe erfolgen nur über diese Konstanten.
 */

#pragma once

#include <stdint.h>

namespace hw {

/* Systemtakt: HSI nach Reset, 16 MHz [PLAUSIBEL, RM0402] */
constexpr uint32_t kHsiHz = 16000000u;

/* SysTick (Cortex-M4 Core) */
constexpr uintptr_t kSystCsr = 0xE000E010u;
constexpr uintptr_t kSystRvr = 0xE000E014u;
constexpr uintptr_t kSystCvr = 0xE000E018u;

/* RCC */
constexpr uintptr_t kRccBase    = 0x40023800u;
constexpr uintptr_t kRccAhb1Enr = kRccBase + 0x30u;
constexpr uintptr_t kRccApb2Enr = kRccBase + 0x44u;
constexpr uintptr_t kRccCsr     = kRccBase + 0x74u;

/* GPIOA */
constexpr uintptr_t kGpioaModer = 0x40020000u + 0x00u;
constexpr uintptr_t kGpioaAfrh  = 0x40020000u + 0x24u;

/* USART6 (Konsole: PA11 TX, PA12 RX, AF8). Quelle für AF8 und Pins: SDK-HAL (REF-013) */
constexpr uintptr_t kUsart6Sr  = 0x40011400u + 0x00u;
constexpr uintptr_t kUsart6Dr  = 0x40011400u + 0x04u;
constexpr uintptr_t kUsart6Brr = 0x40011400u + 0x08u;
constexpr uintptr_t kUsart6Cr1 = 0x40011400u + 0x0Cu;

/* IWDG (Independent Watchdog) */
constexpr uintptr_t kIwdgBase = 0x40003000u;
constexpr uintptr_t kIwdgKr   = kIwdgBase + 0x00u;
constexpr uintptr_t kIwdgPr   = kIwdgBase + 0x04u;
constexpr uintptr_t kIwdgRlr  = kIwdgBase + 0x08u;
constexpr uintptr_t kIwdgSr   = kIwdgBase + 0x0Cu;

/* Schlüssel für IWDG_KR */
constexpr uint32_t kIwdgKeyStart  = 0xCCCCu;
constexpr uint32_t kIwdgKeyReload = 0xAAAAu;
constexpr uint32_t kIwdgKeyEnable = 0x5555u;

/* Bitmasken RCC */
constexpr uint32_t kRccAhb1EnrGpioaEn  = 1u << 0;
constexpr uint32_t kRccApb2EnrUsart6En = 1u << 5;

/* RCC_CSR: Reset-Ursachen (RM0402 Rev 7, RCC_CSR) */
constexpr uint32_t kRccCsrRmvf       = 1u << 24;  /* Reset-Flags löschen */
constexpr uint32_t kRccCsrBorRstf    = 1u << 25;
constexpr uint32_t kRccCsrPinRstf    = 1u << 26;
constexpr uint32_t kRccCsrPorRstf    = 1u << 27;
constexpr uint32_t kRccCsrSftRstf    = 1u << 28;
constexpr uint32_t kRccCsrIwdgRstf   = 1u << 29;
constexpr uint32_t kRccCsrWwdgRstf   = 1u << 30;
constexpr uint32_t kRccCsrLpwrRstf   = 1u << 31;

/* IWDG_SR: Aktualisierungsanzeigen */
constexpr uint32_t kIwdgSrPvu = 1u << 0;
constexpr uint32_t kIwdgSrRvu = 1u << 1;

/* USART */
constexpr uint32_t kUsartCr1Te = 1u << 3;
constexpr uint32_t kUsartCr1Ue = 1u << 13;
constexpr uint32_t kUsartSrTxe = 1u << 7;

/* Zugriff auf 32-Bit-Register */
inline volatile uint32_t &reg(uintptr_t address)
{
    return *reinterpret_cast<volatile uint32_t *>(address);
}

}  // namespace hw
