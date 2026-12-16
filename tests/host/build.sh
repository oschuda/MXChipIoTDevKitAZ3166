#!/bin/sh
# tests/host/build.sh - Host-Test der Phase-2-Anwendungslogik (reines C, ohne Board).
# Kein CMake, kein Arm-Toolchain, kein Flash, kein ST-LINK/SWD.
# Aufruf: sh tests/host/build.sh   (CC=clang sh tests/host/build.sh zum Umschalten)
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
LOGIC_DIR="$HERE/../../firmware/app/phase2"
CC_BIN="${CC:-gcc}"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

COMMON="-std=c99 -pedantic -Wall -Wextra -Werror -I$LOGIC_DIR"

# Lauf 1: mit AddressSanitizer und UBSan, Abbruch bei jedem Fehler
"$CC_BIN" $COMMON -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    "$LOGIC_DIR/app_logic.c" "$HERE/test_app_logic.c" -o "$WORK/host_test_san"
"$WORK/host_test_san"

# Lauf 2: optimiert, ohne Sanitizer
"$CC_BIN" $COMMON -O2 \
    "$LOGIC_DIR/app_logic.c" "$HERE/test_app_logic.c" -o "$WORK/host_test_O2"
"$WORK/host_test_O2"

# WLAN-Zustandsautomat (wifi_step.c): gleiche Zwei-Lauf-Regel
WIFI_DIR="$HERE/../../firmware/app/phase2"
"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$WIFI_DIR" "$WIFI_DIR/wifi_step.c" "$HERE/test_wifi_step.c" -o "$WORK/wifi_test_san"
"$WORK/wifi_test_san"

"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O2 \
    -I"$WIFI_DIR" "$WIFI_DIR/wifi_step.c" "$HERE/test_wifi_step.c" -o "$WORK/wifi_test_O2"
"$WORK/wifi_test_O2"

# MQTT-Zustandsautomat (mqtt_step.c): gleiche Zwei-Lauf-Regel
"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$WIFI_DIR" "$WIFI_DIR/mqtt_step.c" "$HERE/test_mqtt_step.c" -o "$WORK/mqtt_test_san"
"$WORK/mqtt_test_san"

"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O2 \
    -I"$WIFI_DIR" "$WIFI_DIR/mqtt_step.c" "$HERE/test_mqtt_step.c" -o "$WORK/mqtt_test_O2"
"$WORK/mqtt_test_O2"

# Verbindungsschicht net_step.c (wifi_step + mqtt_step, ein Port-Aufruf je Tick): gleiche Zwei-Lauf-Regel
"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$WIFI_DIR" "$WIFI_DIR/net_step.c" "$WIFI_DIR/wifi_step.c" "$WIFI_DIR/mqtt_step.c" \
    "$HERE/test_net_step.c" -o "$WORK/net_test_san"
"$WORK/net_test_san"

"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O2 \
    -I"$WIFI_DIR" "$WIFI_DIR/net_step.c" "$WIFI_DIR/wifi_step.c" "$WIFI_DIR/mqtt_step.c" \
    "$HERE/test_net_step.c" -o "$WORK/net_test_O2"
"$WORK/net_test_O2"

# Port-Adapter (Shim -> wifi_port_t / mqtt_port_t) mit Vertragstests T1-T7 (inkl. net_tick-Takt)
PC_DIR="$HERE/port_contract"
PC_SRC="$WIFI_DIR/net_step.c $WIFI_DIR/wifi_step.c $WIFI_DIR/mqtt_step.c $PC_DIR/port_adapter.c $PC_DIR/test_port_contract.c"
"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$WIFI_DIR" -I"$PC_DIR" $PC_SRC -o "$WORK/port_contract_san"
"$WORK/port_contract_san"

"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O2 \
    -I"$WIFI_DIR" -I"$PC_DIR" $PC_SRC -o "$WORK/port_contract_O2"
"$WORK/port_contract_O2"

# Discovery-Configs und ihre Einreihung nach jedem Verbindungsaufbau
DISC_SRC="$WIFI_DIR/discovery.c $WIFI_DIR/net_step.c $WIFI_DIR/wifi_step.c $WIFI_DIR/mqtt_step.c $HERE/test_discovery.c"
"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$WIFI_DIR" $DISC_SRC -o "$WORK/discovery_san"
"$WORK/discovery_san"

"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O2 \
    -I"$WIFI_DIR" $DISC_SRC -o "$WORK/discovery_O2"
"$WORK/discovery_O2"

# Rahmen-Codec fuer den WLAN-Chip (bcm_frame.c), feste Vektoren. Vergleich gegen NuttX: nuttx_ref/build_diff.sh
DRV_DIR="$HERE/../../firmware/drivers/bcm43362"
"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$DRV_DIR" "$DRV_DIR/bcm_frame.c" "$HERE/test_bcm_frame.c" -o "$WORK/bcm_frame_san"
"$WORK/bcm_frame_san"

"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O2 \
    -I"$DRV_DIR" "$DRV_DIR/bcm_frame.c" "$HERE/test_bcm_frame.c" -o "$WORK/bcm_frame_O2"
"$WORK/bcm_frame_O2"

# Treiberablauf bcm_drv.c gegen den simulierten Chip (Start, Upload, Join, Fehlerpfade), Stufe 2
SIM_DIR="$HERE/chip_sim"
SIM_SRC="$DRV_DIR/bcm_frame.c $DRV_DIR/bcm_drv.c $SIM_DIR/chip_sim.c $SIM_DIR/test_bcm_drv.c $PC_DIR/port_adapter.c $WIFI_DIR/wifi_step.c"
"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$DRV_DIR" -I"$SIM_DIR" -I"$PC_DIR" -I"$WIFI_DIR" $SIM_SRC -o "$WORK/bcm_drv_san"
"$WORK/bcm_drv_san"

"$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O2 \
    -I"$DRV_DIR" -I"$SIM_DIR" -I"$PC_DIR" -I"$WIFI_DIR" $SIM_SRC -o "$WORK/bcm_drv_O2"
"$WORK/bcm_drv_O2"

# Ablauf der Board-Testprogramme fuer Schritt A bis F gegen den simulierten Chip
for o in "-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all" "-O2"; do
    "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -Wno-unused-function $o -I"$HERE" -I"$SIM_DIR" \
        "$HERE/test_schritt_a.c" "$SIM_DIR/chip_sim.c" -o "$WORK/schritt_a"
    "$WORK/schritt_a"
    "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -Wno-unused-function $o -I"$HERE" -I"$SIM_DIR" \
        "$HERE/test_schritt_b.c" "$SIM_DIR/chip_sim.c" -o "$WORK/schritt_b"
    "$WORK/schritt_b"
    "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -Wno-unused-function $o -I"$HERE" -I"$SIM_DIR" \
        "$HERE/test_schritt_c.c" "$SIM_DIR/chip_sim.c" -o "$WORK/schritt_c"
    "$WORK/schritt_c"
    "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -Wno-unused-function $o -I"$HERE" -I"$SIM_DIR" \
        "$HERE/test_schritt_d.c" "$SIM_DIR/chip_sim.c" -o "$WORK/schritt_d"
    "$WORK/schritt_d"
    "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -Wno-unused-function $o -I"$HERE" -I"$SIM_DIR" \
        "$HERE/test_schritt_e.c" "$SIM_DIR/chip_sim.c" -o "$WORK/schritt_e"
    "$WORK/schritt_e"
    "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -Wno-unused-function $o -I"$HERE" -I"$SIM_DIR" \
        "$HERE/test_schritt_f.c" "$SIM_DIR/chip_sim.c" -o "$WORK/schritt_f"
    "$WORK/schritt_f"
done

# Konfiguration (Pruefung, Datensatz, Speicher, Konsole) und das Werkzeug, das den Datensatz fuer Schritt F baut
CFG_DIR="$HERE/../../firmware/app/config"
CFG_SRC="$CFG_DIR/edge_config.c $CFG_DIR/config_store.c $CFG_DIR/config_console.c $DRV_DIR/bcm_drv.c $DRV_DIR/bcm_frame.c $HERE/test_edge_config.c"
for o in "-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all" "-O2"; do
    "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror $o -I"$CFG_DIR" -I"$DRV_DIR" $CFG_SRC -o "$WORK/edge_config"
    sh "$HERE/test_config_record.sh" "$WORK/edge_config"
done

# Netzbetrieb: Treiber, lwIP, MQTT und die Automaten gegen simulierten Chip, Accesspoint und Broker
ROOT="$HERE/../.."
. "$ROOT/firmware/net/sources.sh"
for o in "-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all" "-O2"; do
    rm -rf "$WORK/lwip" && mkdir "$WORK/lwip"
    for f in $LWIP_SRC; do
        "$CC_BIN" -std=c99 -Wall $o -DEDGE_LWIP_STATS $NET_INC -c "$f" -o "$WORK/lwip/$(basename "$f" .c).o"
    done
    "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror $o -DEDGE_LWIP_STATS $NET_INC -I"$SIM_DIR" -I"$HERE/net_sim" \
        $NET_SRC $APP_SRC "$SIM_DIR/chip_sim.c" "$HERE/net_sim/net_sim.c" "$HERE/test_edge_net.c" "$WORK"/lwip/*.o -o "$WORK/edge_net"
    "$WORK/edge_net"
done

# Bausteine fuer phase2.elf (firmware/sys): Ring, SHA-256, Zufall, Flash, Anzeige, Blob, SDIO-Bus und der Gesamtablauf
SYS_DIR="$ROOT/firmware/sys"
SYS_SRC="$SYS_DIR/sys_ring.c $SYS_DIR/sys_rng.c $SYS_DIR/sys_sha256.c $SYS_DIR/sys_flash.c $SYS_DIR/sys_lock_view.c \
    $SYS_DIR/sys_blob.c $SYS_DIR/sys_sdio.c $SYS_DIR/sys_netapp.c $CFG_DIR/config_store.c $CFG_DIR/config_console.c"
for o in "-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all" "-O2"; do
    rm -rf "$WORK/lwip" && mkdir "$WORK/lwip"
    for f in $LWIP_SRC; do
        "$CC_BIN" -std=c99 -Wall $o -DEDGE_LWIP_STATS $NET_INC -c "$f" -o "$WORK/lwip/$(basename "$f" .c).o"
    done
    "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror $o -DEDGE_LWIP_STATS $NET_INC -I"$SYS_DIR" -I"$SIM_DIR" -I"$HERE/net_sim" \
        $NET_SRC $APP_SRC $SYS_SRC "$SIM_DIR/chip_sim.c" "$HERE/net_sim/net_sim.c" "$HERE/test_sys.c" "$WORK"/lwip/*.o -o "$WORK/sys"
    "$WORK/sys"
done

echo "tests/host: beide Laeufe ohne Fehler"
