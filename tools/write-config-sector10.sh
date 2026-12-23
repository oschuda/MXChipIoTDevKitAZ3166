#!/usr/bin/env bash
# Schreibt EINEN Konfigurationssatz (316 Byte, Fassung 2) in Sektor 10 (0x080C0000), wie cfg_save auf einem leeren Gerät (Kopie 0).
# Sektor 11 bleibt unberührt. LÖSCHT UND SCHREIBT FLASH im echten Lauf, aber nur Sektor 10 (128 KB).
# Nur nach ausdrücklicher Freigabe. Der Satz enthält Zugangsdaten: Datei außerhalb jedes Git-Repositorys, Rechte 600; das Skript gibt nichts davon aus.
#
#   bash tools/write-config-sector10.sh <satz.cfg>                              Standard = Trockenlauf (kein Gerätezugriff, kein root)
#   sudo EDGE_CONFIG_EXECUTE=1 bash tools/write-config-sector10.sh <satz.cfg>   echter Lauf: root, get_throttled 0x0, Holder-Prüfung,
#                                                                              Schreiben, verify_image, Readback des ganzen Sektors mit SHA-256
# Erwartete SHA-256 des Satzes: EDGE_CONFIG_SHA256 (Pflicht). Nach dem Lauf bleibt das Ziel angehalten (kein "reset run").

set -euo pipefail
. "$(dirname "$(readlink -f "$0")")/lib-board-checks.sh"

SECTOR_ADDR=$((0x080C0000))
SECTOR_BYTES=$((128 * 1024))
REC_BYTES=316

DRY=1
[ "${EDGE_CONFIG_EXECUTE:-0}" = "1" ] && DRY=0
if [ "${1:-}" = "--dry-run" ]; then DRY=1; shift; fi
REC="${1:-}"
[ -n "${REC}" ] && [ "$#" -eq 1 ] || fail "Aufruf: tools/write-config-sector10.sh [--dry-run] <satz.cfg>"
[ -f "${REC}" ] || fail "Satz nicht gefunden"
WANT="${EDGE_CONFIG_SHA256:-}"
[[ "${WANT}" =~ ^[0-9a-f]{64}$ ]] || fail "EDGE_CONFIG_SHA256 fehlt oder ist keine SHA-256"

d="$(dirname "$(readlink -f "${REC}")")"
while [ "${d}" != "/" ]; do [ ! -e "${d}/.git" ] || fail "Satz liegt in einem Git-Repository"; d="$(dirname "${d}")"; done
[ "$(stat -c %s "${REC}")" -eq "${REC_BYTES}" ] || fail "Satz hat nicht ${REC_BYTES} Byte"
[ "$(head -c 4 "${REC}")" = "EDGC" ] || fail "Kennung EDGC fehlt"
[ "$(od -An -tu2 -j4 -N2 "${REC}" | tr -d ' ')" = "2" ] || fail "Fassung nicht 2"
[ "$(od -An -tu2 -j6 -N2 "${REC}" | tr -d ' ')" = "${REC_BYTES}" ] || fail "Länge im Satz nicht ${REC_BYTES}"
[ "$(sha256_of "${REC}")" = "${WANT}" ] || fail "SHA-256 des Satzes stimmt nicht"
echo "OK Satz ${REC_BYTES} B, sha256 ${WANT}, Fassung 2"

WORK="$(mktemp -d)"; chmod 700 "${WORK}"; trap 'rm -rf "${WORK}"' EXIT
# Soll-Inhalt des Sektors: Satz, danach 0xFF
{ cat "${REC}"; head -c $((SECTOR_BYTES - REC_BYTES)) /dev/zero | tr '\0' '\377'; } > "${WORK}/soll.bin"
[ "$(stat -c %s "${WORK}/soll.bin")" -eq "${SECTOR_BYTES}" ] || fail "interner Fehler: Soll-Sektor nicht ${SECTOR_BYTES} Byte"
SOLL="$(sha256_of "${WORK}/soll.bin")"
echo "Soll-Sektor 10: 0x080C0000, ${SECTOR_BYTES} B, sha256 ${SOLL}. Ausgeschlossen: alle anderen Sektoren (auch 11)."

CMD=("${OPENOCD[@]}" -c "init" -c "reset halt" -c "flash write_image erase ${REC} 0x080C0000 bin" -c "verify_image ${REC} 0x080C0000 bin" -c "shutdown")
if [ "${DRY}" -eq 1 ]; then
    echo "Geplanter Befehl: ${CMD[*]}"
    echo "Geplanter Readback: dump_image <Datei> 0x080C0000 0x20000, SHA-256 gegen ${SOLL}"
    echo "ÜBERSPRUNGEN (Trockenlauf, NICHT ausgeführt): root, get_throttled (Regel 3.6), Holder-Prüfung, OpenOCD."
    echo "Trockenlauf beendet. Kein Gerätezugriff, nichts geschrieben."
    exit 0
fi

require_root
check_throttled
check_holders
echo "LÖSCHT UND SCHREIBT Flash (Sektor 10)."
"${CMD[@]}"
"${OPENOCD[@]}" -c "init" -c "dump_image ${WORK}/rb.bin 0x080C0000 ${SECTOR_BYTES}" -c "shutdown"
got="$(sha256_of "${WORK}/rb.bin")"
if [ "${got}" = "${SOLL}" ]; then echo "READBACK OK Sektor 10 ${got}"; else echo "READBACK FEHLER Sektor 10: ${got} statt ${SOLL}" >&2; fail "Readback stimmt nicht: nichts weiter schreiben"; fi
echo "Fertig. Ziel bleibt angehalten."
