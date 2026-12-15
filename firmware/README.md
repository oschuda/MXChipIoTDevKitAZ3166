# firmware/

Quellcode der HomeSphere.EdgeNode-Firmware. Stand 2026-12-14.

Noch leer. Das Grundgerüst (Startup, Takt, Logging, Watchdog) ist Phase 1, AP 2.

Vor dem ersten Build wird benötigt:

- `firmware/CMakeLists.txt` (Phase 1)
- Linker-Skript für STM32F412RG
- Toolchain: siehe `cmake/arm-none-eabi.cmake` und ADR-05

Build: `tools/build.sh` (erst nach Installation der Toolchain).
