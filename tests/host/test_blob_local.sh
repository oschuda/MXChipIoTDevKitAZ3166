#!/bin/sh
# tests/host/test_blob_local.sh - Entkopplung der Herstellerdateien (ADR-08 E3 und E4), ohne Herstellerdatei.
#
# Pruft mit ERFUNDENEN Daten (nichts davon ist Herstellerinhalt):
#   1. Die Vorlage docs/compliance/nvram-b.params ist offen: check und build verweigern.
#   2. Eine vollstaendig belegte Test-Parameterdatei baut einen NVRAM und die Kopfdatei fuer SYS_BLOB_REF_HEADER.
#   3. tools/blob_area.py baut daraus den Flash-Bereich und lehnt veraenderte Dateien ab.
#   4. sys_blob.c mit SYS_BLOB_REF_HEADER nimmt den Bereich an und weist Bitfehler ab; ohne Kopfdatei bleiben die
#      eingebauten Herstellerwerte und der erfundene Bereich wird abgelehnt.
# Aufruf: sh tests/host/test_blob_local.sh   (CC=clang zum Umschalten)
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$HERE/../..
PY=${PYTHON:-python3}
CC_BIN="${CC:-gcc}"
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0
ok() { echo "ok   $1"; }
ng() { echo "FAIL $1"; fail=1; }

# 1. Vorlage ist offen
if $PY -I "$ROOT/tools/nvram_b.py" check "$ROOT/docs/compliance/nvram-b.params" >"$T/c1.txt"; then ng "Vorlage offen: check haette scheitern muessen"; else ok "Vorlage offen: check verweigert"; fi
if $PY -I "$ROOT/tools/nvram_b.py" build "$ROOT/docs/compliance/nvram-b.params" --out "$T/n0.bin" --ref-header "$T/r0.h" >/dev/null; then ng "Vorlage offen: build haette scheitern muessen"; else ok "Vorlage offen: build verweigert"; fi
[ ! -e "$T/n0.bin" ] && [ ! -e "$T/r0.h" ] && ok "Vorlage offen: keine Ausgabe geschrieben" || ng "Vorlage offen: Ausgabe entstanden"

# 2. erfundene, vollstaendige Parameterdatei
cat >"$T/test.params" <<'EOP'
[block a]
quelle_art = messung
quelle = Testprotokoll 0 (erfunden)
begruendung = Testwert
hf_pruefpunkt = Testpunkt
hf_geprueft = ja 2026-01-01 Test
testkey1 = TESTWERT1
testkey2 = TESTWERT2
[block b]
quelle_art = spezifikation
quelle = Testnorm (erfunden)
begruendung = Testwert
hf_pruefpunkt = Testpunkt
hf_geprueft = ja 2026-01-01 Test
testkey3 = TESTWERT3
EOP
sed 's/^hf_geprueft = .*$/hf_geprueft = OFFEN/' "$T/test.params" >"$T/test_offen.params"
$PY -I "$ROOT/tools/nvram_b.py" check "$T/test.params" >/dev/null && ok "Test-Parameter vollstaendig: check ok" || ng "Test-Parameter: check"
$PY -I "$ROOT/tools/nvram_b.py" check "$T/test_offen.params" >/dev/null && ng "fehlende Pruefung wurde akzeptiert" || ok "fehlende HF-Pruefung wird abgelehnt"

# erfundene Firmware (4 097 Byte, kein Herstellerinhalt)
$PY -I -c "import sys; sys.stdout.buffer.write(bytes((i*7+3)&255 for i in range(4097)))" >"$T/fw.bin"
$PY -I "$ROOT/tools/nvram_b.py" build "$T/test.params" --out "$T/nv.bin" --ref-header "$T/ref.h" --fw-file "$T/fw.bin" >/dev/null \
    && ok "build: NVRAM und Kopfdatei" || ng "build"
[ "$(wc -c <"$T/nv.bin" | tr -d ' ')" = "$(printf 'testkey1=TESTWERT1\0testkey2=TESTWERT2\0testkey3=TESTWERT3\0\0' | wc -c | tr -d ' ')" ] \
    && ok "NVRAM-Laenge" || ng "NVRAM-Laenge"
cmp -s "$T/nv.bin" "$T/nv.bin" || true
printf 'testkey1=TESTWERT1\0testkey2=TESTWERT2\0testkey3=TESTWERT3\0\0' >"$T/nv_soll.bin"
cmp -s "$T/nv.bin" "$T/nv_soll.bin" && ok "NVRAM-Inhalt wie erwartet" || ng "NVRAM-Inhalt"

# 3. Bereich
$PY -I "$ROOT/tools/blob_area.py" --fw "$T/fw.bin" --nvram "$T/nv.bin" --out "$T/area.bin" --ref-header "$T/ref.h" >/dev/null \
    && ok "blob_area: Bereich gebaut" || ng "blob_area"
[ "$(wc -c <"$T/area.bin" | tr -d ' ')" = "262144" ] && ok "Bereichsgroesse 262144" || ng "Bereichsgroesse"
cp "$T/fw.bin" "$T/fw2.bin"; printf 'X' | dd of="$T/fw2.bin" bs=1 seek=10 conv=notrunc 2>/dev/null
$PY -I "$ROOT/tools/blob_area.py" --fw "$T/fw2.bin" --nvram "$T/nv.bin" --out "$T/area2.bin" --ref-header "$T/ref.h" >/dev/null 2>&1 \
    && ng "veraenderte Firmware wurde akzeptiert" || ok "veraenderte Firmware wird abgelehnt"
# ohne NVRAM: Kopf mit Laenge 0, dahinter nichts
$PY -I "$ROOT/tools/blob_area.py" --fw "$T/fw.bin" --out "$T/area3.bin" --ref-header "$T/ref.h" >/dev/null \
    && $PY -I -c "import sys,struct; d=open(sys.argv[1],'rb').read(); sys.exit(not (struct.unpack('<4sIII',d[:16])==(b'WBLB',4097,0,0) and set(d[16+4100:])=={255} and len(d)==262144))" "$T/area3.bin" \
    && ok "blob_area ohne NVRAM" || ng "blob_area ohne NVRAM"
$PY -I "$ROOT/tests/host/test_chipfw_from_lib.py" && ok "chipfw_from_lib" || ng "chipfw_from_lib"
mkdir -p "$T/fakerepo/.git"      # nachgestelltes Repository: Ausgabe darin muss abgelehnt werden
$PY -I "$ROOT/tools/blob_area.py" --fw "$T/fw.bin" --nvram "$T/nv.bin" --out "$T/fakerepo/bereich.bin" --ref-header "$T/ref.h" >/dev/null 2>&1 \
    && ng "Ausgabe im Repository wurde akzeptiert" || ok "Ausgabe im Repository wird abgelehnt"

# 4. C-Pruefung
SRC="$ROOT/firmware/sys/sys_blob.c $ROOT/firmware/sys/sys_sha256.c $HERE/test_blob_local.c"
FLAGS="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -I$ROOT/firmware/sys"
"$CC_BIN" $FLAGS "-DSYS_BLOB_REF_HEADER=\"$T/ref.h\"" $SRC -o "$T/t_over" && "$T/t_over" "$T/area.bin" override \
    && ok "sys_blob mit lokaler Kopfdatei" || ng "sys_blob mit lokaler Kopfdatei"
"$CC_BIN" $FLAGS $SRC -o "$T/t_def" && "$T/t_def" "$T/area.bin" default \
    && ok "sys_blob ohne Kopfdatei weist den erfundenen Bereich ab" || ng "sys_blob ohne Kopfdatei"

[ "$fail" = 0 ] && echo "test_blob_local: alle Pruefungen bestanden" || { echo "test_blob_local: FEHLER"; exit 1; }
