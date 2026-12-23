#!/usr/bin/env bash
# Teil-Restore der Sektoren 0 bis 4 aus dem Flash-Backup der Herstellerfirmware (nur Planung/Entwurf).
#
# LÖSCHT UND SCHREIBT FLASH, aber nur 0x08000000 bis 0x0801FFFF (Sektoren 0 bis 4, 128 KB).
# Nie Sektor 5, Blob-Bereich (Sektoren 6/7) oder Konfiguration (Sektoren 10/11). Kein --full.
# Nur nach ausdrücklicher Freigabe (docs/compliance/flash-restore-checkliste.md, Abschnitt 8).
# Bisher NICHT auf dem Board erprobt; das Sektorraster ist gegen RM0402 zu bestätigen.
#
#   bash tools/restore-sectors-0-4.sh --dry-run      Größe, Adressen, Prüfsumme des Backups; KEIN Gerätezugriff, kein root
#   sudo bash tools/restore-sectors-0-4.sh           Prüfung samt root und Holder-Prüfung, zeigt den Befehl
#   sudo EDGE_RESTORE_EXECUTE=1 bash tools/restore-sectors-0-4.sh   schreibt
#
# Regel 3.6 (Checkliste): Im echten Lauf muss get_throttled genau 0x0 sein, sonst Abbruch (vor der Holder-Prüfung); im --dry-run wird das nur ausgewiesen.
# Backup-Pfad über EDGE_BACKUP (siehe lib-board-checks.sh).

set -euo pipefail
. "$(dirname "$(readlink -f "$0")")/lib-board-checks.sh"

FLASH_START=$((0x08000000))
RANGE_BYTES=$((128 * 1024))                     # Sektoren 0 bis 3 (4 x 16 KB) und 4 (64 KB)
FLASH_LAST=$((FLASH_START + RANGE_BYTES - 1))   # 0x0801FFFF
FIRST_FORBIDDEN=$((0x08020000))                 # Sektor 5 und alles dahinter

DRY=0
case "${1:-}" in
    "") ;;
    --dry-run) DRY=1 ;;
    *) fail "Unbekanntes Argument '$1' (erlaubt: --dry-run)" ;;
esac
[ "$#" -le 1 ] || fail "Zu viele Argumente"

# Festwerte gegeneinander prüfen, bevor irgendetwas anderes passiert
[ $((FLASH_LAST + 1)) -eq "${FIRST_FORBIDDEN}" ] || fail "interner Fehler: Bereich endet nicht an der Sektor-5-Grenze"
[ "${RANGE_BYTES}" -eq 131072 ] || fail "interner Fehler: Bereich nicht 128 KB"

check_backup
IMAGE="$(mktemp --suffix=.bin)"
trap 'rm -f "${IMAGE}"' EXIT
head -c "${RANGE_BYTES}" "${BACKUP}" > "${IMAGE}"
[ "$(stat -c %s "${IMAGE}")" -eq "${RANGE_BYTES}" ] || fail "Teilabbild hat nicht ${RANGE_BYTES} Byte"
printf 'Teil-Restore: %d B von 0x%08X bis 0x%08X (Sektoren 0 bis 4), sha256 %s\n' \
    "${RANGE_BYTES}" "${FLASH_START}" "${FLASH_LAST}" "$(sha256_of "${IMAGE}")"
echo "Ausgeschlossen: Sektor 5 (ab 0x08020000), Sektoren 6/7 (Blob ab 0x08040000), Sektoren 10/11 (0x080C0000/0x080E0000)"

CMD=("${OPENOCD[@]}" -c "init" -c "reset halt"
     -c "flash write_image erase ${IMAGE} 0x08000000 bin"
     -c "verify_image ${IMAGE} 0x08000000 bin"
     -c "reset run" -c "shutdown")
if [ "${DRY}" -eq 1 ]; then
    echo "Geplanter Befehl: ${CMD[*]}"
    echo "ÜBERSPRUNGEN (Trockenlauf, NICHT ausgeführt): get_throttled-Prüfung (Regel 3.6). Der echte Lauf liest den Wert und bricht bei != 0x0 oder nicht lesbar ab."
    echo "Trockenlauf beendet. Kein Gerätezugriff, nichts geschrieben."
    exit 0
fi

require_root
check_throttled
check_holders
echo "Geplanter Befehl: ${CMD[*]}"
if [ "${EDGE_RESTORE_EXECUTE:-0}" != "1" ]; then
    echo "Nur Prüfung. Nichts geschrieben (EDGE_RESTORE_EXECUTE=1 nötig)."
    exit 0
fi
echo "LÖSCHT UND SCHREIBT Flash (Sektoren 0 bis 4)."
"${CMD[@]}"
