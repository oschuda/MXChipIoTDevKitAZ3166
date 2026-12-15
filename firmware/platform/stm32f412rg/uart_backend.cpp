/*
 * Serielle Konsole USART6 für STM32F412RG (Phase 1, AP 2).
 *
 * Pins laut Zephyr-Board-Definition: TX PA11, RX PA12, Konsole 115200 Bd [PLAUSIBEL].
 * Alternativfunktion AF8 für USART6 [PLAUSIBEL, RM0402 prüfen].
 * Nur Senden, Polling, mit begrenzter Wartezeit. Kein blockierender Dauerwarte-Zustand.
 */

#include "board.h"
#include "regs.h"

namespace {

/* Obergrenze für Wartezeit pro Zeichen (Schleifendurchläufe, grob bis ca. 10 ms bei 16 MHz, Schätzung) */
constexpr uint32_t kTxWaitLoops = 20000u;

/* BRR für 115200 Bd bei APB2 = 16 MHz, Oversampling x16.
 * USARTDIV = 16e6 / (16 * 115200) = 8,6806. Mantisse 8, Bruch 11/16 → BRR = 0x8B.
 * Tatsächliche Baudrate ≈ 115 108 Bd (−0,1 %). */
constexpr uint32_t kBrr115200At16MHz = (8u << 4) | 11u;

}  // namespace

namespace board {

void uart_init()
{
    /* Takte für GPIOA und USART6 einschalten */
    hw::reg(hw::kRccAhb1Enr) |= hw::kRccAhb1EnrGpioaEn;
    hw::reg(hw::kRccApb2Enr) |= hw::kRccApb2EnrUsart6En;

    /* PA11 und PA12 auf Alternativfunktion (MODER = 0b10) */
    uint32_t moder = hw::reg(hw::kGpioaModer);
    moder &= ~((3u << (11u * 2u)) | (3u << (12u * 2u)));
    moder |= (2u << (11u * 2u)) | (2u << (12u * 2u));
    hw::reg(hw::kGpioaModer) = moder;

    /* AF8 für PA11 und PA12 in AFRH (je 4 Bit pro Pin, Pin 8 bis 15 in AFRH) */
    uint32_t afrh = hw::reg(hw::kGpioaAfrh);
    afrh &= ~((0xFu << ((11u - 8u) * 4u)) | (0xFu << ((12u - 8u) * 4u)));
    afrh |= (8u << ((11u - 8u) * 4u)) | (8u << ((12u - 8u) * 4u));
    hw::reg(hw::kGpioaAfrh) = afrh;

    hw::reg(hw::kUsart6Brr) = kBrr115200At16MHz;
    hw::reg(hw::kUsart6Cr1) = hw::kUsartCr1Ue | hw::kUsartCr1Te;
}

bool uart_putc(char c)
{
    for (uint32_t i = 0; i < kTxWaitLoops; ++i) {
        if ((hw::reg(hw::kUsart6Sr) & hw::kUsartSrTxe) != 0u) {
            hw::reg(hw::kUsart6Dr) = static_cast<uint32_t>(static_cast<uint8_t>(c));
            return true;
        }
    }
    return false;
}

}  // namespace board
