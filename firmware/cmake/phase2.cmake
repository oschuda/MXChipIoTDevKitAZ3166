# Phase-2-Ziel phase2.elf. Nur eingebunden bei EDGE_PHASE2=ON (Standard OFF).
#
# Explizite Quelllisten, kein GLOB. tests/oled_sensor/ bleibt bewusst außerhalb.
# Nicht geflasht. Nicht hardwaregeprüft.

set(PHASE2_DIR ${CMAKE_CURRENT_SOURCE_DIR}/app/phase2)
set(THIRD_PARTY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party)

add_executable(phase2.elf
    # Plattform (Release-Quellen, unverändert)
    ${PLATFORM_DIR}/startup.c
    ${PLATFORM_DIR}/system_clock.cpp
    ${PLATFORM_DIR}/uart_backend.cpp
    ${PLATFORM_DIR}/reset_watchdog.cpp
    ${PLATFORM_DIR}/fault.cpp
    # Phase-2-Portschicht
    ${PLATFORM_DIR}/i2c1_poll.c
    ${PLATFORM_DIR}/sensor_port_i2c1.c
    ${PLATFORM_DIR}/ssd1306_port_i2c1.c
    ${PLATFORM_DIR}/app_clock_port.c
    # Core
    core/log.cpp
    # Anwendung (Phase 2)
    ${PHASE2_DIR}/app_logic.c
    ${PHASE2_DIR}/phase2_slots.c
    ${PHASE2_DIR}/phase2_main.cpp
    # Fremdtreiber (ST, SSD1306), siehe firmware/third_party/*/NOTICE.md
    ${THIRD_PARTY_DIR}/st-mems/HTS221_driver.c
    ${THIRD_PARTY_DIR}/st-mems/LSM6DSL_acc_gyro_driver.c
    ${THIRD_PARTY_DIR}/st-mems/lis2mdl_reg.c
    ${THIRD_PARTY_DIR}/ssd1306/ssd1306.c
    ${THIRD_PARTY_DIR}/ssd1306/ssd1306_fonts.c
)

target_include_directories(phase2.elf PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PLATFORM_DIR}
    ${PHASE2_DIR}
    ${THIRD_PARTY_DIR}/st-mems
    ${THIRD_PARTY_DIR}/ssd1306
)

target_compile_definitions(phase2.elf PRIVATE
    EDGE_IWDG_ENABLE=$<BOOL:${EDGE_IWDG_ENABLE}>
    EDGE_NET_ENABLE=$<BOOL:${EDGE_NET_ENABLE}>
)

# Verbindungsschicht nur bei EDGE_NET_ENABLE=ON. Kein Funk-Port, keine Hersteller-Dateien.
if(EDGE_NET_ENABLE)
    target_sources(phase2.elf PRIVATE
        ${PHASE2_DIR}/wifi_step.c
        ${PHASE2_DIR}/mqtt_step.c
        ${PHASE2_DIR}/net_step.c
        ${PHASE2_DIR}/discovery.c
    )
endif()

target_link_options(phase2.elf PRIVATE
    -T${PLATFORM_DIR}/linker/STM32F412RGHx_FLASH.ld
    -Wl,--gc-sections
)

# Nm-Werkzeug der Toolchain (gleicher Ordner wie objcopy)
string(REPLACE "objcopy" "nm" PHASE2_NM "${CMAKE_OBJCOPY}")

# Vor dem Binärformat: verbotene Libc-Symbole abbrechen
add_custom_command(TARGET phase2.elf POST_BUILD
    COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_phase2_symbols.sh ${PHASE2_NM} $<TARGET_FILE:phase2.elf>
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:phase2.elf> phase2.bin
    COMMENT "Symbolprüfung phase2.elf, erzeuge phase2.bin"
)
