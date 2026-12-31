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
    ${PLATFORM_DIR}/oled_port_i2c1.c
    ${PLATFORM_DIR}/app_clock_port.c
    # Core
    core/log.cpp
    # Anwendung (Phase 2)
    ${PHASE2_DIR}/app_logic.c
    ${PHASE2_DIR}/phase2_slots.c
    ${PHASE2_DIR}/phase2_main.cpp
    ${PHASE2_DIR}/sgp30.c
    ${PHASE2_DIR}/mgas.c
    drivers/oled/oled.c
    # Fremdtreiber (ST), siehe firmware/third_party/*/NOTICE.md
    ${THIRD_PARTY_DIR}/st-mems/HTS221_driver.c
    ${THIRD_PARTY_DIR}/st-mems/LSM6DSL_acc_gyro_driver.c
    ${THIRD_PARTY_DIR}/st-mems/lis2mdl_reg.c
)

target_include_directories(phase2.elf PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PLATFORM_DIR}
    ${PHASE2_DIR}
    ${THIRD_PARTY_DIR}/st-mems
    ${CMAKE_CURRENT_SOURCE_DIR}/drivers/oled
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

# Netzbetrieb mit Funk-Port: eigener Treiber, lwIP, Konsole, Flash, Zufall. Chipfirmware bleibt ausserhalb (Gate G-B).
if(EDGE_NET_PORT)
    set(SYS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/sys)
    set(LWIP_DIR ${THIRD_PARTY_DIR}/lwip/src)
    set(LWIP_FILES netif/ethernet.c apps/mqtt/mqtt.c)
    foreach(f def dns inet_chksum init ip mem memp netif pbuf stats tcp tcp_in tcp_out timeouts udp
              ipv4/dhcp ipv4/etharp ipv4/icmp ipv4/ip4 ipv4/ip4_addr)
        list(APPEND LWIP_FILES core/${f}.c)
    endforeach()
    list(TRANSFORM LWIP_FILES PREPEND ${LWIP_DIR}/)
    set_source_files_properties(${LWIP_FILES} PROPERTIES COMPILE_OPTIONS "-Wno-unused-parameter;-Os")
    # Texte, Pruefregeln, WLAN-Treiber und WPA2-Anmeldung: klein uebersetzen, nichts davon ist an kurze Fristen gebunden. Das Abbild muss unter 131072 Byte bleiben,
    # in Sektor 5 (ab 0x08020000) liegen auf dem Board noch Herstellerdaten.
    set_source_files_properties(${SYS_DIR}/sys_netapp.c ${PHASE2_DIR}/discovery.c
        ${CMAKE_CURRENT_SOURCE_DIR}/app/config/edge_config.c
        ${CMAKE_CURRENT_SOURCE_DIR}/app/config/config_console.c ${PHASE2_DIR}/phase2_main.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/drivers/bcm43362/wpa2.c
        ${CMAKE_CURRENT_SOURCE_DIR}/drivers/bcm43362/bcm_drv.c PROPERTIES COMPILE_OPTIONS "-Os")
    set_source_files_properties(${SYS_DIR}/sys_aes.c ${SYS_DIR}/sys_sha1.c PROPERTIES COMPILE_OPTIONS "-O2;-fno-inline-small-functions")

    target_sources(phase2.elf PRIVATE
        ${PLATFORM_DIR}/sys_flash_stm32.c
        ${PLATFORM_DIR}/sys_keys.c
        ${PLATFORM_DIR}/sys_led.c
        ${PLATFORM_DIR}/sys_mem_stm32.c
        ${PLATFORM_DIR}/sys_qspi_stm32.c
        ${PLATFORM_DIR}/sys_reset.c
        ${PLATFORM_DIR}/sys_rng_stm32.c
        ${PLATFORM_DIR}/sys_sdio_stm32.c
        ${PLATFORM_DIR}/sys_supply_stm32.c
        ${PLATFORM_DIR}/sys_uart_rx.c
        ${SYS_DIR}/sys_aes.c
        ${SYS_DIR}/sys_blob.c
        ${SYS_DIR}/sys_flash.c
        ${SYS_DIR}/sys_lock_view.c
        ${SYS_DIR}/sys_mem.c
        ${SYS_DIR}/sys_netapp.c
        ${SYS_DIR}/sys_ring.c
        ${SYS_DIR}/sys_rng.c
        ${SYS_DIR}/sys_sdio.c
        ${SYS_DIR}/sys_sha1.c
        ${SYS_DIR}/sys_sha256.c
        ${SYS_DIR}/sys_supply.c
        ${CMAKE_CURRENT_SOURCE_DIR}/app/config/edge_config.c
        ${CMAKE_CURRENT_SOURCE_DIR}/app/config/config_store.c
        ${CMAKE_CURRENT_SOURCE_DIR}/app/config/config_console.c
        ${CMAKE_CURRENT_SOURCE_DIR}/drivers/bcm43362/bcm_drv.c
        ${CMAKE_CURRENT_SOURCE_DIR}/drivers/bcm43362/bcm_frame.c
        ${CMAKE_CURRENT_SOURCE_DIR}/drivers/bcm43362/wpa2.c
        ${CMAKE_CURRENT_SOURCE_DIR}/net/edge_net.c
        ${CMAKE_CURRENT_SOURCE_DIR}/net/ip_port.c
        ${CMAKE_CURRENT_SOURCE_DIR}/net/modbus_tcp.c
        ${PHASE2_DIR}/led_ctl.c
        ${PHASE2_DIR}/lps22.c
        ${PHASE2_DIR}/panel.c
        ${PHASE2_DIR}/modbus_pdu.c
        ${PHASE2_DIR}/restart_ctl.c
        ${PHASE2_DIR}/txp_ctl.c
        ${LWIP_FILES}
    )
    target_include_directories(phase2.elf PRIVATE
        ${SYS_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/net
        ${CMAKE_CURRENT_SOURCE_DIR}/app/config
        ${CMAKE_CURRENT_SOURCE_DIR}/drivers/bcm43362
        ${LWIP_DIR}/include
    )
    target_compile_definitions(phase2.elf PRIVATE EDGE_NET_PORT=1 EDGE_BLOB_EXT_TEST=$<BOOL:${EDGE_BLOB_EXT_TEST}>)
    if(EDGE_BLOB_REF_HEADER)
        if(NOT EXISTS "${EDGE_BLOB_REF_HEADER}")
            message(FATAL_ERROR "EDGE_BLOB_REF_HEADER zeigt auf keine Datei: ${EDGE_BLOB_REF_HEADER}")
        endif()
        target_compile_definitions(phase2.elf PRIVATE "SYS_BLOB_REF_HEADER=\"${EDGE_BLOB_REF_HEADER}\"")
    endif()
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
