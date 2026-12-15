# CMake-Toolchain-Datei für STM32F412RG (ARM Cortex-M4F) auf dem MXChip AZ3166
#
# Verwendung:
#   cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake -B build firmware
#
# Stand: 2026-12-14. Toolchain-Version laut ADR-05: gcc-arm-none-eabi 15:10.3-2021.07-4 (Ubuntu 22.04 armhf).
# Ungeprüft: Compiler-Flags gegen Datenblatt und Build-Ergebnis auf dem Pi (Phase 1).

set(CMAKE_SYSTEM_NAME      Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(TOOLCHAIN_PREFIX arm-none-eabi)

find_program(CMAKE_C_COMPILER   ${TOOLCHAIN_PREFIX}-gcc REQUIRED)
find_program(CMAKE_CXX_COMPILER ${TOOLCHAIN_PREFIX}-g++ REQUIRED)
find_program(CMAKE_ASM_COMPILER ${TOOLCHAIN_PREFIX}-gcc REQUIRED)
find_program(CMAKE_OBJCOPY      ${TOOLCHAIN_PREFIX}-objcopy REQUIRED)
find_program(CMAKE_SIZE         ${TOOLCHAIN_PREFIX}-size REQUIRED)

# Testkompilierung nur als statische Bibliothek (kein Hostlink)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# CPU-Flags: Cortex-M4F mit Single-Precision-FPU
set(CPU_FLAGS "-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard")

set(CMAKE_C_FLAGS_INIT   "${CPU_FLAGS} -ffunction-sections -fdata-sections -Wall -Wextra")
set(CMAKE_CXX_FLAGS_INIT "${CPU_FLAGS} -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti -Wall -Wextra")
set(CMAKE_ASM_FLAGS_INIT "${CPU_FLAGS}")

set(CMAKE_EXE_LINKER_FLAGS_INIT "${CPU_FLAGS} -Wl,--gc-sections -Wl,-Map=firmware.map --specs=nano.specs --specs=nosys.specs")

# Keine dynamische Speicherallokation im Pfad: Heap-Nutzung wird im Linker-Skript begrenzt (Phase 1).
