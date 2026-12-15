#!/bin/sh
# tests/host/nuttx_ref/build_sim.sh - Unveraenderter NuttX-Treiber gegen den simulierten Chip (Stufe 2).
# Prueft den Simulator mit fremdem Code und vergleicht den eigenen Treiberablauf bcm_drv.c.
# Die NuttX-Quellen liegen NICHT im Repo. Aufruf:
#   NUTTX_DIR=/pfad/zu/nuttx sh tests/host/nuttx_ref/build_sim.sh
# Ohne NUTTX_DIR wird uebersprungen (Rueckgabe 77).
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
DRV="${DRV_DIR:-$HERE/../../../firmware/drivers/bcm43362}"
SIM="$HERE/../chip_sim"
CC_BIN="${CC:-gcc}"

if [ -z "${NUTTX_DIR:-}" ]; then
    echo "UEBERSPRUNGEN: NUTTX_DIR ist nicht gesetzt, kein Vergleich gegen NuttX"
    exit 77
fi
REF="$NUTTX_DIR/drivers/wireless/ieee80211/bcm43xxx"

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

if ! ( cd "$NUTTX_DIR" && sha256sum -c "$HERE/nuttx.sha256" ) > "$WORK/sum" 2>&1; then
    cat "$WORK/sum"
    exit 1
fi
mkdir -p "$WORK/inc/nuttx"
cp "$NUTTX_DIR/include/nuttx/list.h" "$NUTTX_DIR/include/nuttx/list_type.h" "$WORK/inc/nuttx/"

# NuttX laeuft hier ohne Sanitizer: der Bus-Thread ist eine Koroutine mit eigenem Stapel.
RINC="-I$HERE/stubs_sim -I$HERE/stubs -I$WORK/inc -I$REF -I$HERE -I$SIM"
RDEF="-D_GNU_SOURCE -DCONFIG_NET_ETH_PKTSIZE=1514 -DCONFIG_IEEE80211_BROADCOM_SCAN_RESULT_ENTRIES=10
      -DCONFIG_IEEE80211_BROADCOM_SCHED_PRIORITY=100 -DCONFIG_IEEE80211_BROADCOM_SCHED_STACKSIZE=2048"
for s in bcmf_sdpcm bcmf_cdc bcmf_bdc bcmf_interface bcmf_core bcmf_sdio bcmf_driver bcmf_chip_43362; do
    "$CC_BIN" -std=gnu11 -w -O1 -g $RDEF $RINC -c "$REF/$s.c" -o "$WORK/$s.o"
done
"$CC_BIN" -std=gnu11 -w -O1 -g $RDEF $RINC -c "$HERE/sim_nuttx.c" -o "$WORK/sim_nuttx.o"
for s in "$DRV/bcm_frame.c" "$DRV/bcm_drv.c" "$SIM/chip_sim.c" "$HERE/test_sim_nuttx.c"; do
    "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -I"$DRV" -I"$SIM" -I"$HERE" \
        -c "$s" -o "$WORK/$(basename "$s" .c).o"
done
"$CC_BIN" "$WORK"/*.o -o "$WORK/sim"
"$WORK/sim"
