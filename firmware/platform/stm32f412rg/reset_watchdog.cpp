/*
 * Reset-Ursache und Independent Watchdog für STM32F412RG (Phase 1, AP 4).
 *
 * Eigene Umsetzung nach RM0402 Rev 7 (RCC_CSR Abschnitt 6.3, IWDG Kapitel 20). Die Reihenfolge
 * der IWDG-Zugriffe entspricht HAL_IWDG_Init aus dem ST-HAL (stm32f4xx_hal_iwdg.c).
 */

#include "board.h"
#include "regs.h"

namespace {

/* PR = 3 entspricht Vorteiler 32. Bei LSI ca. 32 kHz ist 1 Tick etwa 1 ms.
 * Die LSI-Toleranz ist ungeprüft (Datenblatt DS11139), der Timeout ist entsprechend ungenau. */
constexpr uint32_t kIwdgPrescalerReg = 3u;
constexpr uint32_t kIwdgMaxReload = 0x0FFFu;

/* Höchstwartezeit auf PVU/RVU. Muss unter dem Standard-Timeout nach 0xCCCC liegen
 * (Vorteiler 4, Reload 0xFFF: nominal 512 ms). */
constexpr uint32_t kIwdgUpdateTimeoutMs = 100u;

}  // namespace

namespace board {

uint32_t reset_flags_read_and_clear()
{
    const uint32_t flags = hw::reg(hw::kRccCsr) & (hw::kRccCsrBorRstf | hw::kRccCsrPinRstf | hw::kRccCsrPorRstf |
                                                   hw::kRccCsrSftRstf | hw::kRccCsrIwdgRstf |
                                                   hw::kRccCsrWwdgRstf | hw::kRccCsrLpwrRstf);
    /* RMVF löscht alle Reset-Flags. Bevor das geschieht, sind sie in 'flags' gesichert. */
    hw::reg(hw::kRccCsr) |= hw::kRccCsrRmvf;
    return flags;
}

WatchdogStatus watchdog_start(uint32_t timeout_ms)
{
    if (timeout_ms == 0u) {
        return WatchdogStatus::InvalidTimeout;
    }
    const uint32_t reload = (timeout_ms > kIwdgMaxReload) ? kIwdgMaxReload : timeout_ms;

    /* 1. Start. Die Hardware schaltet dabei den LSI ein. Ab hier läuft der Zähler und ist nicht
     *    mehr abschaltbar. Erst danach schließt die Hardware die Aktualisierungen von PR/RLR ab. */
    hw::reg(hw::kIwdgKr) = hw::kIwdgKeyStart;

    /* 2. Schreibzugriff freigeben, Vorteiler und Reload setzen */
    hw::reg(hw::kIwdgKr) = hw::kIwdgKeyEnable;
    hw::reg(hw::kIwdgPr) = kIwdgPrescalerReg;
    hw::reg(hw::kIwdgRlr) = reload;

    /* 3. Auf Übernahme warten (SysTick muss laufen, siehe clock_init) */
    const uint32_t start = millis();
    uint32_t pending = hw::reg(hw::kIwdgSr) & (hw::kIwdgSrPvu | hw::kIwdgSrRvu);
    while (pending != 0u && (millis() - start) < kIwdgUpdateTimeoutMs) {
        pending = hw::reg(hw::kIwdgSr) & (hw::kIwdgSrPvu | hw::kIwdgSrRvu);
    }

    /* 4. Zähler mit dem Reload-Wert laden. Auch bei Zeitüberschreitung, weil der Watchdog läuft. */
    hw::reg(hw::kIwdgKr) = hw::kIwdgKeyReload;

    if (pending == (hw::kIwdgSrPvu | hw::kIwdgSrRvu)) {
        return WatchdogStatus::BothUpdateTimeout;
    }
    if (pending == hw::kIwdgSrPvu) {
        return WatchdogStatus::PrescalerUpdateTimeout;
    }
    if (pending == hw::kIwdgSrRvu) {
        return WatchdogStatus::ReloadUpdateTimeout;
    }
    return WatchdogStatus::Ok;
}

void watchdog_kick()
{
    hw::reg(hw::kIwdgKr) = hw::kIwdgKeyReload;
}

}  // namespace board
