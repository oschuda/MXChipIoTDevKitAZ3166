#!/usr/bin/env bash
# Schreibender Flash-Test für das AZ3166 über ST-LINK/V2.1 (OpenOCD 0.11.0).
#
# SCHREIBT AUF DAS BOARD. Nur mit ausdrücklicher Freigabe ausführen.
# Ohne EDGE_FLASH_EXECUTE=1 laufen nur die Prüfungen, der Befehl wird angezeigt.
#
# Aufruf (als root, siehe ADR-06):
#   sudo tools/flash.sh <firmware.bin> <erwartete-sha256>                       # nur Prüfung
#   sudo EDGE_FLASH_EXECUTE=1 tools/flash.sh <firmware.bin> <erwartete-sha256>  # schreibt
#
# Die erwartete Prüfsumme stammt aus dem geprüften Build, nicht aus der Datei beim Flashen.
# Nicht Teil dieses Skripts: Prozesse beenden oder ändern, Voll-Erase, Konsolenzugriff.

set -euo pipefail
. "$(dirname "$(readlink -f "$0")")/lib-board-checks.sh"

BIN="${1:-}"
EXPECTED="${2:-}"
[ -n "${BIN}" ] && [ -n "${EXPECTED}" ] || fail "Aufruf: tools/flash.sh <firmware.bin> <erwartete-sha256>"
[[ "${EXPECTED}" =~ ^[0-9a-f]{64}$ ]] || fail "Erwartete Prüfsumme ist keine SHA-256 (64 Hex-Zeichen, klein)"
[ -f "${BIN}" ] || fail "Datei nicht gefunden: ${BIN}"

# Abbild: Größe, Prüfsumme, Vektorfeld
size="$(stat -c %s "${BIN}")"
[ "${size}" -ge 8 ] && [ "${size}" -le "${SECTOR0_BYTES}" ] \
    || fail "Abbild ${size} B liegt nicht zwischen 8 und ${SECTOR0_BYTES} B (Sektor 0). Größer braucht eine eigene Freigabe."
actual="$(sha256_of "${BIN}")"
[ "${actual}" = "${EXPECTED}" ] || fail "Firmware-Prüfsumme stimmt nicht. Erwartet ${EXPECTED}, gefunden ${actual}"
read -r sp_hex reset_hex < <(od -An -tx4 -N8 "${BIN}")
sp=$((16#${sp_hex}))
reset=$((16#${reset_hex}))
[ "${sp}" -gt $((0x20000000)) ] && [ "${sp}" -le $((0x20040000)) ] && [ $((sp % 8)) -eq 0 ] \
    || fail "Stack-Startwert 0x${sp_hex} liegt nicht im SRAM oder ist nicht 8-Byte-ausgerichtet"
[ $((reset & 1)) -eq 1 ] && [ $((reset - 1)) -ge $((0x08000008)) ] && [ $((reset - 1)) -lt $((0x08000000 + size)) ] \
    || fail "Reset-Vektor 0x${reset_hex} zeigt nicht als Thumb-Adresse in das Abbild"
echo "OK Firmware ${BIN} (${size} B), sha256 ${actual}, SP 0x${sp_hex}, Reset 0x${reset_hex}"

check_backup
require_root
check_holders

CMD=("${OPENOCD[@]}" -c "init" -c "program ${BIN} 0x08000000 verify reset exit")
echo "Geplanter Befehl: ${CMD[*]}"
if [ "${EDGE_FLASH_EXECUTE:-0}" != "1" ]; then
    echo "Nur Prüfung. Nichts geschrieben (EDGE_FLASH_EXECUTE=1 nötig)."
    exit 0
fi
echo "SCHREIBT auf das Board (EDGE_FLASH_EXECUTE=1)."
"${CMD[@]}"
