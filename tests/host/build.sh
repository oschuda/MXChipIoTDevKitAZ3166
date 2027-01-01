#!/bin/sh
# tests/host/build.sh - alle Host-Tests (ohne Board, ohne Arm-Toolchain, ohne Flash).
# Jeder Test laeuft zweimal: mit AddressSanitizer und UBSan (Abbruch beim ersten Fehler) und optimiert.
# Die Teile sind unabhaengig voneinander, jeder mit eigenem Arbeitsordner; es laufen JOBS davon gleichzeitig (Vorgabe 3).
# Aufruf: sh tests/host/build.sh                    alles   (CC=clang, CXX=clang++, JOBS=1 moeglich)
#         sh tests/host/build.sh edge_net sys       nur diese Teile
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT="$HERE/../.."
CC_BIN="${CC:-gcc}"
CXX_BIN="${CXX:-g++}"
# langsame zuerst, damit am Ende nicht einer allein laeuft
PARTS="schritt_f sys edge_net bcm_drv schritt_e schritt_d schritt_c schritt_b schritt_a modbus_probe modbus_pdu edge_config hw phase2_main
    app_logic wifi_step mqtt_step net_step port_contract discovery bcm_frame sgp30 mgas lps22 panel led_ctl restart_ctl txp_ctl sys_mem sys_supply phase2_slots oled wpa_crypto wpa2 bcm_wpa2"

if [ "${1:-}" != "--teil" ]; then
    OUT=$(mktemp -d)
    trap 'rm -rf "$OUT"' EXIT
    [ $# -gt 0 ] || set -- $PARTS layout blob_local
    n=0
    for p in "$@"; do
        case $p in
        layout|blob_local) echo "$p einmal"; n=$((n + 1)) ;;
        *) echo "$p san"; echo "$p O2"; n=$((n + 2)) ;;
        esac
    done > "$OUT/liste"
    # Ein Teil gilt nur mit seiner Datei .ok als bestanden. Ein abgestuerzter oder nie gestarteter Teil faellt so auf.
    xargs -P "${JOBS:-3}" -L 1 sh -c 'a=$(date +%s); if sh "$0" --teil "$2" "$3" > "$1/$2.$3.log" 2>&1; then : > "$1/$2.$3.ok"; r=ok; else r=FEHLER; fi
        echo "$r $2 $3 $(($(date +%s) - a)) s"' "$HERE/build.sh" "$OUT" < "$OUT/liste"
    ok=0
    while read -r p o; do
        echo "=== $p $o"
        cat "$OUT/$p.$o.log" || true
        if [ -f "$OUT/$p.$o.ok" ]; then ok=$((ok + 1)); else echo "*** FEHLER in $p $o"; fi
    done < "$OUT/liste"
    if [ "$ok" -ne "$n" ]; then
        echo "tests/host: $((n - ok)) von $n Teilen fehlgeschlagen"
        exit 1
    fi
    echo "tests/host: beide Laeufe ohne Fehler ($n Teile)"
    exit 0
fi

PART=$2
case $3 in
san) O="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all" ;;
O2) O="-O2" ;;
einmal) O="" ;;
*) echo "unbekannter Lauf $3"; exit 1 ;;
esac
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

P2="$ROOT/firmware/app/phase2"
CFG="$ROOT/firmware/app/config"
DRV="$ROOT/firmware/drivers/bcm43362"
SYS="$ROOT/firmware/sys"
HW="$ROOT/firmware/platform/stm32f412rg"
SIM="$HERE/chip_sim"
PC="$HERE/port_contract"
STRICT="-std=c99 -pedantic -Wall -Wextra -Werror $O"
STEPS="$P2/net_step.c $P2/wifi_step.c $P2/mqtt_step.c"
. "$ROOT/firmware/net/sources.sh"

cc_run() {                                      # uebersetzen und ausfuehren
    "$CC_BIN" $STRICT "$@" -o "$WORK/t"
    "$WORK/t"
}
lwip() {
    mkdir "$WORK/lwip"
    for f in $LWIP_SRC; do
        "$CC_BIN" -std=c99 -Wall $O -DEDGE_LWIP_STATS $NET_INC -c "$f" -o "$WORK/lwip/$(basename "$f" .c).o"
    done
}

case $PART in
app_logic)  cc_run -I"$P2" "$P2/app_logic.c" "$HERE/test_app_logic.c" ;;
wifi_step)  cc_run -I"$P2" "$P2/wifi_step.c" "$HERE/test_wifi_step.c" ;;
mqtt_step)  cc_run -I"$P2" "$P2/mqtt_step.c" "$HERE/test_mqtt_step.c" ;;
# Verbindungsschicht (wifi_step + mqtt_step, ein Port-Aufruf je Tick)
net_step)   cc_run -I"$P2" $STEPS "$HERE/test_net_step.c" ;;
# Port-Adapter (Shim -> wifi_port_t / mqtt_port_t) mit Vertragstests T1-T7 (inkl. net_tick-Takt)
port_contract) cc_run -I"$P2" -I"$PC" $STEPS "$PC/port_adapter.c" "$PC/test_port_contract.c" ;;
# Discovery-Configs und ihre Einreihung nach jedem Verbindungsaufbau
discovery)  cc_run -I"$P2" "$P2/discovery.c" $STEPS "$HERE/test_discovery.c" ;;
# Rahmen-Codec fuer den WLAN-Chip, feste Vektoren. Vergleich gegen NuttX: nuttx_ref/build_diff.sh
bcm_frame)  cc_run -I"$DRV" "$DRV/bcm_frame.c" "$HERE/test_bcm_frame.c" ;;
# Treiberablauf gegen den simulierten Chip (Start, Upload, Join, Fehlerpfade)
bcm_drv)    cc_run -DBCM_HOST_WPA2=0 -I"$DRV" -I"$SIM" -I"$PC" -I"$P2" "$DRV/bcm_frame.c" "$DRV/bcm_drv.c" "$SIM/chip_sim.c" "$SIM/test_bcm_drv.c" \
                "$PC/port_adapter.c" "$P2/wifi_step.c" ;;
# Ablauf der Board-Testprogramme fuer Schritt A bis F gegen den simulierten Chip
schritt_?)  cc_run -Wno-unused-function -I"$HERE" -I"$SIM" "$HERE/test_$PART.c" "$SIM/chip_sim.c" ;;
# Krypto der WPA2-Anmeldung: veroeffentlichte Beispiele, dann Zufallsvergleich mit Python (OpenSSL)
wpa_crypto)
    "$CC_BIN" $STRICT -I"$SYS" "$SYS/sys_sha1.c" "$SYS/sys_aes.c" "$HERE/test_wpa_crypto.c" -o "$WORK/t"
    "$WORK/t"
    python3 "$HERE/test_wpa_crypto.py" "$WORK/t" 300 ;;
# WPA2-Anmeldung gegen einen Testrouter, der mit OpenSSL rechnet (braucht libssl-dev)
wpa2)
    cc_run -I"$DRV" -I"$SYS" -I"$HERE/wpa_ap" "$SYS/sys_sha1.c" "$SYS/sys_aes.c" "$DRV/wpa2.c" "$HERE/wpa_ap/wpa_ap.c" "$HERE/test_wpa2.c" -lcrypto ;;
# Treiber mit eigener WPA2-Anmeldung gegen simulierten Chip und Testrouter
bcm_wpa2)
    cc_run -I"$DRV" -I"$SYS" -I"$SIM" -I"$HERE/wpa_ap" "$SYS/sys_sha1.c" "$SYS/sys_aes.c" "$DRV/wpa2.c" "$DRV/bcm_frame.c" "$DRV/bcm_drv.c" \
        "$SIM/chip_sim.c" "$HERE/wpa_ap/wpa_ap.c" "$HERE/wpa_ap/sim_ap.c" "$HERE/test_bcm_wpa2.c" -lcrypto ;;
# Gassensoren gegen simulierte Sensoren
sgp30|mgas) cc_run -I"$P2" "$P2/$PART.c" "$HERE/test_$PART.c" ;;
# LED-Zustand und Modbus-Protokollkern
led_ctl)    cc_run -I"$P2" "$P2/led_ctl.c" "$HERE/test_led_ctl.c" ;;
restart_ctl) cc_run -I"$P2" "$P2/restart_ctl.c" "$HERE/test_restart_ctl.c" ;;
lps22)      cc_run -I"$P2" "$P2/lps22.c" "$HERE/test_lps22.c" ;;
panel)      cc_run -I"$P2" "$P2/panel.c" "$HERE/test_panel.c" ;;
txp_ctl)    cc_run -I"$P2" "$P2/txp_ctl.c" "$HERE/test_txp_ctl.c" ;;
modbus_pdu) cc_run -I"$P2" -I"$CFG" "$P2/led_ctl.c" "$P2/restart_ctl.c" "$P2/txp_ctl.c" "$P2/modbus_pdu.c" "$HERE/test_modbus_pdu.c" ;;
# Abnahmewerkzeug tools/modbus_probe.py gegen denselben Protokollkern hinter einem Linux-Socket
modbus_probe)
    "$CC_BIN" $STRICT -I"$P2" -I"$CFG" "$P2/led_ctl.c" "$P2/restart_ctl.c" "$P2/txp_ctl.c" "$P2/modbus_pdu.c" "$HERE/modbus_socket.c" -o "$WORK/modbus_socket"
    sh "$HERE/test_modbus_probe.sh" "$WORK/modbus_socket" ;;
# Konfiguration (Pruefung, Datensatz, Speicher, Konsole) und das Werkzeug, das den Datensatz fuer Schritt F baut
edge_config)
    "$CC_BIN" $STRICT -DBCM_HOST_WPA2=0 -I"$CFG" -I"$DRV" "$CFG/edge_config.c" "$CFG/config_store.c" "$CFG/config_console.c" "$DRV/bcm_drv.c" "$DRV/bcm_frame.c" \
        "$HERE/test_edge_config.c" -o "$WORK/edge_config"
    sh "$HERE/test_config_record.sh" "$WORK/edge_config" ;;
# Netzbetrieb: Treiber, lwIP, MQTT, Modbus und die Automaten gegen simulierten Chip, Accesspoint, Broker und Gegenstellen
edge_net)
    lwip
    cc_run -DEDGE_LWIP_STATS $NET_INC -I"$SIM" -I"$HERE/net_sim" -I"$HERE/wpa_ap" $NET_SRC $APP_SRC "$SIM/chip_sim.c" "$HERE/net_sim/net_sim.c" \
        "$HERE/wpa_ap/wpa_ap.c" "$HERE/wpa_ap/sim_ap.c" "$HERE/test_edge_net.c" "$WORK"/lwip/*.o -lcrypto ;;
# Bausteine fuer phase2.elf (firmware/sys): Ring, SHA-256, Zufall, Flash, Anzeige, Blob, SDIO-Bus und der Gesamtablauf
sys)
    lwip
    cc_run -DEDGE_LWIP_STATS $NET_INC -I"$SYS" -I"$SIM" -I"$HERE/net_sim" -I"$HERE/wpa_ap" $NET_SRC $APP_SRC "$SYS/sys_ring.c" "$SYS/sys_rng.c" \
        "$SYS/sys_sha256.c" "$SYS/sys_flash.c" "$SYS/sys_lock_view.c" "$SYS/sys_blob.c" "$SYS/sys_sdio.c" "$SYS/sys_netapp.c" \
        "$CFG/config_store.c" "$CFG/config_console.c" "$SIM/chip_sim.c" "$HERE/net_sim/net_sim.c" "$HERE/wpa_ap/wpa_ap.c" "$HERE/wpa_ap/sim_ap.c" "$HERE/test_sys.c" "$WORK"/lwip/*.o -lcrypto ;;
# Hardwareschichten gegen ein Registermodell
hw)
    INC="-I$HW -I$SYS -I$CFG -I$DRV"
    MOCK="-std=gnu99 -Wall -Wextra -Werror $O -DSYS_HW_MOCK"
    for f in sys_flash_stm32 sys_sdio_stm32 sys_uart_rx sys_rng_stm32 sys_keys sys_led sys_qspi_stm32 sys_reset sys_supply_stm32; do
        "$CC_BIN" $MOCK -include "$HERE/hw_mock/mock_hw.h" $INC -c "$HW/$f.c" -o "$WORK/$f.o"
    done
    # dieselbe Datei mit umgekehrter Polaritaet, unter anderen Namen
    "$CC_BIN" $MOCK -DLED_USER_ACTIVE_LOW=1 -DLED_RGB_ACTIVE_LOW=1 -DLED_NET_ACTIVE_LOW=1 -Dsys_led_net=low_led_net -Dsys_led_init=low_led_init -Dsys_led_set=low_led_set \
        -Dsys_led_rgb=low_led_rgb -include "$HERE/hw_mock/mock_hw.h" $INC -c "$HW/sys_led.c" -o "$WORK/sys_led_low.o"
    "$CC_BIN" -std=c99 -Wall -Wextra -Werror $O $INC "$HERE/test_hw.c" "$SYS/sys_flash.c" "$SYS/sys_sdio.c" "$SYS/sys_ring.c" "$SYS/sys_supply.c" \
        "$CFG/edge_config.c" "$CFG/config_store.c" "$WORK"/*.o -o "$WORK/t"
    "$WORK/t" ;;
# Hauptschleife von phase2_main.cpp
phase2_main)
    INC="-I$HERE/phase2_stub -I$ROOT/firmware -I$HW -I$P2 -I$SYS -I$CFG -I$DRV -I$ROOT/firmware/drivers/oled -I$ROOT/firmware/net -I$ROOT/firmware/third_party/lwip/src/include -I$ROOT/firmware/third_party/st-mems"
    DEF="-DEDGE_NET_ENABLE=1 -DEDGE_NET_PORT=1 -DEDGE_IWDG_ENABLE=1"
    for f in "$SYS/sys_ring.c" "$SYS/sys_flash.c" "$SYS/sys_sdio.c" "$SYS/sys_supply.c" "$P2/sgp30.c" "$P2/mgas.c" "$P2/restart_ctl.c" "$P2/lps22.c" "$P2/panel.c"; do
        "$CC_BIN" -std=c99 -Wall -Wextra -Werror $O $DEF $INC -c "$f" -o "$WORK/$(basename "$f" .c).o"
    done
    "$CXX_BIN" -std=gnu++17 -Wall $O $DEF $INC -Dmain=phase2_entry -c "$P2/phase2_main.cpp" -o "$WORK/phase2_main.o"
    "$CXX_BIN" -std=gnu++17 -Wall $O $DEF $INC -c "$HERE/test_phase2_main.cpp" -o "$WORK/test_phase2_main.o"
    "$CXX_BIN" -std=gnu++17 $O $DEF $INC -c "$ROOT/firmware/core/log.cpp" -o "$WORK/log.o"
    "$CXX_BIN" $O "$WORK"/*.o -o "$WORK/t"
    "$WORK/t" ;;
# Hoechststand des Stapels
sys_mem)
    "$CC_BIN" $STRICT -I"$SYS" "$SYS/sys_mem.c" "$HERE/test_sys_mem.c" -o "$WORK/t"
    "$WORK/t" ;;
sys_supply) cc_run -I"$SYS" "$SYS/sys_supply.c" "$HERE/test_sys_supply.c" ;;
# Displayzeilen aus phase2_slots.c mit nachgestellten Sensoren und nachgestelltem Display
phase2_slots)
    "$CC_BIN" -std=gnu99 -Wall -Wextra -Werror $O -DEDGE_NET_ENABLE=1 -DEDGE_NET_PORT=1 -I"$HERE/phase2_stub" -I"$ROOT/firmware/drivers/oled" -I"$P2" -I"$ROOT/firmware/net" -I"$DRV" -I"$CFG" \
        -I"$ROOT/firmware/third_party/lwip/src/include" -isystem "$ROOT/firmware/third_party/st-mems" "$P2/phase2_slots.c" "$P2/app_logic.c" "$P2/lps22.c" $STEPS \
        "$HERE/test_phase2_slots.c" -o "$WORK/t"
    "$WORK/t" ;;
# Displaytreiber gegen ein Modell des SSD1306, dazu die Schrifttabelle gegen ihre Vorlage
oled)
    python3 "$ROOT/tools/oled_font.py" --pruefen
    cc_run -I"$ROOT/firmware/drivers/oled" "$ROOT/firmware/drivers/oled/oled.c" "$HERE/test_oled.c" ;;
layout)     python3 "$HERE/test_layout.py" "$ROOT" ;;
# Entkopplung der Herstellerdateien: lokaler Bereich und eigener NVRAM mit erfundenen Daten (ADR-08 E3, E4)
blob_local) sh "$HERE/test_blob_local.sh" ;;
*) echo "unbekannter Teil $PART"; exit 1 ;;
esac
