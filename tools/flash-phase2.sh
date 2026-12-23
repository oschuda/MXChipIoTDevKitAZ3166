#!/usr/bin/env bash
# Schreibt das freigegebene Netz-Port-Abbild phase2.bin in die Sektoren 0 bis 4 (nur Planung/Entwurf).
#
# SCHREIBT AUF DAS BOARD. Nur mit ausdrücklicher Freigabe (docs/compliance/flash-restore-checkliste.md, Abschnitt 8).
# tools/flash.sh (höchstens 16 KB, Sektor 0) bleibt unverändert und ist für dieses Abbild nicht benutzbar.
# Bisher NICHT auf dem Board erprobt.
#
# Regel 3.6 (Checkliste): Im echten Lauf muss get_throttled genau 0x0 sein, sonst Abbruch (vor der Holder-Prüfung); im --dry-run wird das nur ausgewiesen.
#
# Festwerte unten gelten für genau EIN Abbild. Ein neuer Bau (andere Toolchain, anderer Code) ändert Größe und
# Prüfsumme: Dann diese Werte bewusst und sichtbar im Commit ändern, nicht per Argument umgehen.
#
#   bash tools/flash-phase2.sh --dry-run <phase2.bin>       Größe, SHA-256, Vektoren, Sektoren; KEIN Gerätezugriff, kein root
#   sudo bash tools/flash-phase2.sh <phase2.bin>            Prüfung samt Backup, root, Holder; zeigt den Befehl
#   sudo EDGE_FLASH_EXECUTE=1 bash tools/flash-phase2.sh <phase2.bin>   schreibt

set -euo pipefail
. "$(dirname "$(readlink -f "$0")")/lib-board-checks.sh"

PHASE2_BYTES=105268
PHASE2_SHA256="6ec952cb72cba01435cdf2c4ad24b7f2ffac95fdddd201f91e19d96570d065f9"   # GCC 14.2.1, Stand 38c9dc7, NICHT freigegeben
FLASH_START=$((0x08000000))
LAST_ALLOWED=$((0x08019B33))                    # letztes Abbildbyte (Ende ausschließend 0x08019B34)
FIRST_FORBIDDEN=$((0x08020000))                 # Sektor 5 und alles dahinter (6/7 Blob, 10/11 Konfiguration)

DRY=0
if [ "${1:-}" = "--dry-run" ]; then DRY=1; shift; fi
BIN="${1:-}"
[ -n "${BIN}" ] && [ "$#" -eq 1 ] || fail "Aufruf: tools/flash-phase2.sh [--dry-run] <phase2.bin>"
[ -f "${BIN}" ] || fail "Datei nicht gefunden: ${BIN}"

[ $((FLASH_START + PHASE2_BYTES - 1)) -eq "${LAST_ALLOWED}" ] || fail "interner Fehler: Größe und Zielende passen nicht zusammen"
size="$(stat -c %s "${BIN}")"
[ "${size}" -eq "${PHASE2_BYTES}" ] || fail "Abbild hat ${size} B, erwartet genau ${PHASE2_BYTES} B"
actual="$(sha256_of "${BIN}")"
[ "${actual}" = "${PHASE2_SHA256}" ] || fail "Prüfsumme stimmt nicht. Erwartet ${PHASE2_SHA256}, gefunden ${actual}"
end=$((FLASH_START + size - 1))
[ "${end}" -le "${LAST_ALLOWED}" ] && [ "${end}" -lt "${FIRST_FORBIDDEN}" ] || fail "Abbild reicht über 0x08019B33 hinaus"
read -r sp_hex reset_hex < <(od -An -tx4 -N8 "${BIN}")
sp=$((16#${sp_hex}))
reset=$((16#${reset_hex}))
[ "${sp}" -gt $((0x20000000)) ] && [ "${sp}" -le $((0x20040000)) ] && [ $((sp % 8)) -eq 0 ] \
    || fail "Stack-Startwert 0x${sp_hex} liegt nicht im SRAM oder ist nicht 8-Byte-ausgerichtet"
[ $((reset & 1)) -eq 1 ] && [ $((reset - 1)) -ge $((0x08000008)) ] && [ $((reset - 1)) -le "${end}" ] \
    || fail "Reset-Vektor 0x${reset_hex} zeigt nicht als Thumb-Adresse in das Abbild"

# Belegte Sektoren aus dem Raster des STM32F412RG (4 x 16 KB, 1 x 64 KB, dann 128 KB; gegen RM0402 zu bestätigen)
SECT_START=(0x08000000 0x08004000 0x08008000 0x0800C000 0x08010000 0x08020000)
used=()
for i in 0 1 2 3 4 5; do
    [ $((SECT_START[i])) -le "${end}" ] && used+=("${i}")
done
[ "${used[*]}" = "0 1 2 3 4" ] || fail "Abbild belegt Sektoren '${used[*]}', erlaubt sind genau 0 bis 4"
printf 'OK Abbild %s: %d B, sha256 %s, SP 0x%s, Reset 0x%s, 0x%08X bis 0x%08X (einschließlich) = Sektoren %s\n' \
    "${BIN}" "${size}" "${actual}" "${sp_hex}" "${reset_hex}" "${FLASH_START}" "${end}" "${used[*]}"
echo "Ausgeschlossen: Sektor 5 (ab 0x08020000), Sektoren 6/7 (Blob ab 0x08040000), Sektoren 10/11 (0x080C0000/0x080E0000)"

CMD=("${OPENOCD[@]}" -c "init" -c "program ${BIN} 0x08000000 verify reset exit")
if [ "${DRY}" -eq 1 ]; then
    echo "Geplanter Befehl: ${CMD[*]}"
    echo "ÜBERSPRUNGEN (Trockenlauf, NICHT ausgeführt): get_throttled-Prüfung (Regel 3.6). Der echte Lauf liest den Wert und bricht bei != 0x0 oder nicht lesbar ab."
    echo "Trockenlauf beendet. Kein Gerätezugriff, nichts geschrieben (Backup-, root- und Holder-Prüfung folgen im echten Lauf)."
    exit 0
fi

if [ "${EDGE_A2_ACCEPTED:-0}" = "1" ]; then
    echo "WARNUNG: Original-Backup (495b6cf9...) NICHT geprüft. Restrisiko A2 vom Auftraggeber ausdrücklich akzeptiert (EDGE_A2_ACCEPTED=1)."
else
    check_backup
fi
require_root
check_throttled
check_holders
echo "Geplanter Befehl: ${CMD[*]}"
if [ "${EDGE_FLASH_EXECUTE:-0}" != "1" ]; then
    echo "Nur Prüfung. Nichts geschrieben (EDGE_FLASH_EXECUTE=1 nötig)."
    exit 0
fi
echo "SCHREIBT auf das Board (EDGE_FLASH_EXECUTE=1), Sektoren 0 bis 4."
"${CMD[@]}"
