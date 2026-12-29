#!/bin/sh
# Trockenlauf von tools/modbus_probe.py gegen den echten Protokollkern. Aufruf: test_modbus_probe.sh <modbus_socket> (etwa 35 s)
set -eu
TOOL="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/../../tools/modbus_probe.py"
PORT=$((20000 + $$ % 20000))
"$1" $PORT &
SRV=$!
trap 'kill $SRV 2>/dev/null || true' EXIT
sleep 0.5
probe() { python3 "$TOOL" --port $PORT 127.0.0.1 "$@"; }
has() { echo "$OUT" | grep -qF -- "$1" || { echo "FAIL modbus_probe: '$1' fehlt in:"; echo "$OUT"; exit 1; }; }

OUT=$(probe lesen)
has "-5.6 C, 47.3 %"; has "12 -7 1003 mg"; has "-212 70000 -70000 mG"; has "gelb aus, RGB aus, Farbe 255,255,255"
OUT=$(probe farbe 255 128 0); has "RGB aus, Farbe 255,128,0"
OUT=$(probe led rgb ein); has "gelb aus, RGB ein, Farbe 255,128,0"
OUT=$(probe led gelb ein); has "gelb ein, RGB ein"
OUT=$(probe led rgb aus); has "gelb ein, RGB aus, Farbe 255,128,0"
if OUT=$(probe farbe 256 0 0); then echo "FAIL modbus_probe: 256 angenommen"; exit 1; fi
has "Ausnahme 03"
probe regeln
probe last --sekunden 5 --pause 0.01
probe verbindung
kill $SRV; wait $SRV 2>/dev/null || true
if OUT=$(probe lesen); then echo "FAIL modbus_probe: ohne Server kein Fehler"; exit 1; fi
echo "modbus_probe: Trockenlauf ohne Fehler"
