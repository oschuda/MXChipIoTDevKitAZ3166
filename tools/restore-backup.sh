#!/usr/bin/env bash
# Wiederherstellung aus dem Flash-Backup der Herstellerfirmware.
#
# LÖSCHT UND SCHREIBT FLASH. Nur nach ausdrücklicher Freigabe ausführen.
# Ohne EDGE_RESTORE_EXECUTE=1 laufen nur die Prüfungen.
#
#   Standard:  nur Sektor 0 (16 KB), der einzige bisher veränderte Sektor (E-055)
#   --full:    gesamter 1-MB-Flash
#
# Aufruf (als root):
#   sudo tools/restore-backup.sh [--full]                            # nur Prüfung
#   sudo EDGE_RESTORE_EXECUTE=1 tools/restore-backup.sh [--full]     # schreibt
#
# Beide Wege sind bisher nicht auf dem Board erprobt.

set -euo pipefail
. "$(dirname "$(readlink -f "$0")")/lib-board-checks.sh"

MODE="sector0"
case "${1:-}" in
    "") ;;
    --full) MODE="full" ;;
    *) fail "Unbekanntes Argument '$1' (erlaubt: --full)" ;;
esac
[ "$#" -le 1 ] || fail "Zu viele Argumente"

check_backup
require_root

if [ "${MODE}" = "full" ]; then
    IMAGE="${BACKUP}"
else
    IMAGE="$(mktemp --suffix=.bin)"
    trap 'rm -f "${IMAGE}"' EXIT
    head -c "${SECTOR0_BYTES}" "${BACKUP}" > "${IMAGE}"
fi
echo "Modus ${MODE}: $(stat -c %s "${IMAGE}") B ab 0x08000000, sha256 $(sha256_of "${IMAGE}")"

check_holders

# write_image erase löscht nur die vom Abbild belegten Sektoren.
CMD=("${OPENOCD[@]}" -c "init" -c "reset halt"
     -c "flash write_image erase ${IMAGE} 0x08000000 bin"
     -c "verify_image ${IMAGE} 0x08000000 bin"
     -c "reset run" -c "shutdown")
echo "Geplanter Befehl: ${CMD[*]}"
if [ "${EDGE_RESTORE_EXECUTE:-0}" != "1" ]; then
    echo "Nur Prüfung. Nichts geschrieben (EDGE_RESTORE_EXECUTE=1 nötig)."
    exit 0
fi
echo "LÖSCHT UND SCHREIBT Flash (Modus ${MODE})."
"${CMD[@]}"
