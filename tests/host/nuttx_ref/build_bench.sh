#!/bin/sh
# tests/host/nuttx_ref/build_bench.sh - Laufzeitvergleich eigener Rahmen-Codec gegen NuttX, nur HOST.
#   NUTTX_DIR=/pfad/zu/nuttx sh tests/host/nuttx_ref/build_bench.sh [Zahl der Laeufe, Vorgabe 4]
# Beide Pfade werden mit denselben Schaltern gebaut. Ohne NUTTX_DIR: Rueckgabe 77.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
DRV="${DRV_DIR:-$HERE/../../../firmware/drivers/bcm43362}"
CC_BIN="${CC:-gcc}"
RUNS="${1:-4}"
PIN=""
command -v taskset > /dev/null && PIN="taskset -c ${BENCH_CPU:-3}"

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

freq() { cat /sys/devices/system/cpu/cpu"${BENCH_CPU:-3}"/cpufreq/scaling_cur_freq 2> /dev/null || echo "?"; }

for MODE in O2 san; do
    if [ "$MODE" = san ]; then
        FL="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
    else
        FL="-O2"
    fi
    O="$WORK/$MODE"
    mkdir -p "$O"
    for s in "$REF/bcmf_sdpcm.c" "$REF/bcmf_cdc.c" "$REF/bcmf_bdc.c" "$REF/bcmf_interface.c" "$HERE/bench_ref.c"; do
        "$CC_BIN" -std=gnu11 -w $FL -I"$HERE/stubs" -I"$WORK/inc" -I"$REF" -I"$HERE" -c "$s" -o "$O/$(basename "$s" .c).o"
    done
    for s in "$DRV/bcm_frame.c" "$HERE/bench_own.c" "$HERE/bench_bus.c" "$HERE/bench_main.c"; do
        "$CC_BIN" -std=c99 -Wall -Wextra -Werror $FL -I"$DRV" -I"$HERE" -c "$s" -o "$O/$(basename "$s" .c).o"
    done
    "$CC_BIN" $FL "$O"/*.o -o "$O/bench"
    i=1
    while [ "$i" -le "$RUNS" ]; do
        $PIN "$O/bench" "$i" > "$O/run$i.csv"       # Laufnummer bestimmt Beginn und Lastreihenfolge
        echo "$MODE Lauf $i: CPU-Takt danach $(freq) kHz"
        i=$((i + 1))
    done
    echo "=== $FL, $RUNS Laeufe zu je 11 Messreihen"
    python3 "$HERE/bench_summary.py" "$O"/run*.csv
done
