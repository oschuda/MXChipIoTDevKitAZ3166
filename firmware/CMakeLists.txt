# HomeSphere.EdgeNode, Firmware-Grundgerüst (Phase 1, AP 2)
#
# Aufruf über tools/build.sh, oder manuell:
#   cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=<absoluter Pfad>/cmake/arm-none-eabi.cmake -S firmware -B build/release
#   (relativer Pfad wird gegen -S aufgeloest und scheitert)
#   cmake --build build/release -- -j2
#
# Optionen: EDGE_IWDG_ENABLE (ON/OFF), EDGE_IWDG_TEST_HANG_MS (nur Watchdog-Test, 0 = aus),
#           EDGE_PHASE2 (ON/OFF, Standard OFF: zusaetzliches Ziel phase2.elf, siehe cmake/phase2.cmake).

cmake_minimum_required(VERSION 3.22)

project(edgenode LANGUAGES C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

option(EDGE_IWDG_ENABLE "Independent Watchdog starten" OFF)
option(EDGE_PHASE2 "Zusaetzliches Ziel phase2.elf (Phase-2-Sensorlogik) bauen" OFF)
# WLAN (D7): Schalter, Standard OFF. Nur der abstrakte Zustandsautomat existiert (wifi_step.c).
# Ein WLAN-Port ist nicht freigegeben (ADR-08 Regel 5), daher bricht ON den Build ab.
option(EDGE_WLAN_ENABLE "WLAN (D7) einbinden. Nicht freigegeben, Standard OFF" OFF)
if(EDGE_WLAN_ENABLE)
    message(FATAL_ERROR "EDGE_WLAN_ENABLE=ON: kein WLAN-Port freigegeben (ADR-08 Regel 5, D7). Nur wifi_step.c existiert.")
endif()
# Verbindungsschicht (net_step: WLAN- und MQTT-Automat, ohne Funk-Port), Standard OFF.
# Ohne freigegebenen Port bleiben die Ports NULL: kein Funkbetrieb, nur Zustand und Anzeige.
option(EDGE_NET_ENABLE "Verbindungsschicht (net_step) in phase2.elf einbinden, ohne Funk-Port. Standard OFF" OFF)
if(EDGE_NET_ENABLE AND NOT EDGE_PHASE2)
    message(FATAL_ERROR "EDGE_NET_ENABLE=ON braucht EDGE_PHASE2=ON")
endif()
# Netzbetrieb mit Funk-Port in phase2.elf (firmware/sys). Standard OFF: die bisherigen Abbilder bleiben gleich.
# Auf dem Board ungemessen. Die Chipfirmware ist nie Teil des Abbilds (Gate G-B).
option(EDGE_NET_PORT "SDIO, lwIP, Konsole, Flash und Zufall in phase2.elf einbinden. Standard OFF" OFF)
# Lokale Soll-Werte fuer Chip-Firmware und NVRAM (Laengen, SHA-256), siehe firmware/sys/sys_blob.h und
# docs/compliance/wlan-entkopplung.md. Leer = die eingebauten Werte. Die Dateien selbst gehoeren nie in den Build.
set(EDGE_BLOB_REF_HEADER "" CACHE FILEPATH "Optional: Kopfdatei mit den Soll-Werten fuer Chip-Firmware und NVRAM")
# Nur Pruefstand: den Chip-Bereich uebergehen und immer die Chip-Firmware aus dem externen Flash nehmen. Aendert die Versionskennung.
option(EDGE_BLOB_EXT_TEST "Chip-Bereich ignorieren (Pruefstand). Standard OFF" OFF)
if(EDGE_NET_PORT AND NOT EDGE_NET_ENABLE)
    message(FATAL_ERROR "EDGE_NET_PORT=ON braucht EDGE_NET_ENABLE=ON")
endif()
set(EDGE_IWDG_TEST_HANG_MS 0 CACHE STRING "Nur Test: ab dieser Zeit (ms) nicht mehr fuettern, 0 = aus")
if(EDGE_IWDG_TEST_HANG_MS GREATER 0 AND NOT EDGE_IWDG_ENABLE)
    message(FATAL_ERROR "EDGE_IWDG_TEST_HANG_MS braucht EDGE_IWDG_ENABLE=ON")
endif()

set(PLATFORM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/platform/stm32f412rg)

add_executable(edgenode.elf
    ${PLATFORM_DIR}/startup.c
    ${PLATFORM_DIR}/system_clock.cpp
    ${PLATFORM_DIR}/uart_backend.cpp
    ${PLATFORM_DIR}/reset_watchdog.cpp
    ${PLATFORM_DIR}/fault.cpp
    core/log.cpp
    app/main.cpp
)

target_include_directories(edgenode.elf PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PLATFORM_DIR}
)

target_compile_definitions(edgenode.elf PRIVATE
    EDGE_IWDG_ENABLE=$<BOOL:${EDGE_IWDG_ENABLE}>
    EDGE_IWDG_TEST_HANG_MS=${EDGE_IWDG_TEST_HANG_MS}
)

target_link_options(edgenode.elf PRIVATE
    -T${PLATFORM_DIR}/linker/STM32F412RGHx_FLASH.ld
    -Wl,--gc-sections
)

# Binärformate für Flash-Werkzeuge
add_custom_command(TARGET edgenode.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:edgenode.elf> edgenode.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:edgenode.elf> edgenode.hex
    COMMENT "Erzeuge edgenode.bin und edgenode.hex"
)

# Phase-2-Ziel nur bei EDGE_PHASE2=ON (Standard OFF). Release-Ziel oben bleibt unverändert.
if(EDGE_PHASE2)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/phase2.cmake)
endif()
