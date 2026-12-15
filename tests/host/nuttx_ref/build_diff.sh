#!/bin/sh
# tests/host/nuttx_ref/build_diff.sh - Differenztest des eigenen Rahmen-Codecs gegen NuttX.
# Die NuttX-Quellen liegen NICHT im Repo. Aufruf:
#   NUTTX_DIR=/pfad/zu/nuttx sh tests/host/nuttx_ref/build_diff.sh [Startwert ...]
# Ohne NUTTX_DIR wird uebersprungen (Rueckgabe 77).
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
DRV="${DRV_DIR:-$HERE/../../../firmware/drivers/bcm43362}"
CC_BIN="${CC:-gcc}"

if [ -z "${NUTTX_DIR:-}" ]; then
    echo "UEBERSPRUNGEN: NUTTX_DIR ist nicht gesetzt, kein Vergleich gegen NuttX"
    exit 77
fi
REF="$NUTTX_DIR/drivers/wireless/ieee80211/bcm43xxx"

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

# Referenzstand pruefen: andere Dateien ergeben einen Abbruch, keinen stillen Vergleich.
if ! ( cd "$NUTTX_DIR" && sha256sum -c "$HERE/nuttx.sha256" ) > "$WORK/sum" 2>&1; then
    cat "$WORK/sum"
    exit 1
fi

# Nur die zwei Listen-Header aus NuttX; der Rest von include/ wuerde die Host-Bibliothek verdecken.
mkdir -p "$WORK/inc/nuttx"
cp "$NUTTX_DIR/include/nuttx/list.h" "$NUTTX_DIR/include/nuttx/list_type.h" "$WORK/inc/nuttx/"

[ $# -gt 0 ] || set -- 0x43362 1 0xDEADBEEF

for MODE in san O2; do
    if [ "$MODE" = san ]; then
        OWN="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
        # Referenz nur mit ASan: UBSan-Befunde im Fremdcode sind nicht Gegenstand dieses Tests.
        RFL="-O1 -g -fsanitize=address"
    else
        OWN="-O2"
        RFL="-O2"
    fi
    O="$WORK/$MODE"
    mkdir -p "$O"
    RINC="-I$HERE/stubs -I$WORK/inc -I$REF -I$HERE"
    for s in "$REF/bcmf_sdpcm.c" "$REF/bcmf_cdc.c" "$REF/bcmf_bdc.c" "$REF/bcmf_interface.c" "$HERE/ref_nuttx.c"; do
        "$CC_BIN" -std=gnu11 -w $RFL $RINC -c "$s" -o "$O/$(basename "$s" .c).o"
    done
    for s in "$DRV/bcm_frame.c" "$HERE/test_diff_nuttx.c"; do
        "$CC_BIN" -std=c99 -pedantic -Wall -Wextra -Werror $OWN -I"$DRV" -I"$HERE" \
            -c "$s" -o "$O/$(basename "$s" .c).o"
    done
    "$CC_BIN" $OWN "$O"/*.o -o "$O/diff"
    for seed in "$@"; do
        "$O/diff" "$seed"
    done
done
echo "nuttx_ref: alle Laeufe ohne unerwartete Abweichung"
