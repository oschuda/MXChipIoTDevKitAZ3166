#!/usr/bin/env bash
# Teil-Restore der Sektoren 6, 7, 10 und 11 aus dem ZUSTANDSABZUG vom 2026-12-23 (nicht aus dem Original-Backup).
#
# LÖSCHT UND SCHREIBT FLASH im echten Lauf, aber nur diese vier Sektoren (je 128 KB):
#   Sektor 6  0x08040000   Sektor 7  0x08060000   (Blob-Bereich, 256 KB)
#   Sektor 10 0x080C0000   Sektor 11 0x080E0000   (Konfiguration)
# Nie Sektoren 0 bis 5, 8 oder 9. Sektoren 0 bis 4 gehören zu restore-sectors-0-4.sh, das hier unangetastet bleibt.
# Der Zustandsabzug enthält in Sektor 0 das Projektabbild, nicht den Hersteller-Bootloader: Dieses Skript stellt NICHT
# die Herstellerfirmware wieder her. Es setzt die vier Sektoren auf den Stand vom 2026-12-23 zurück.
# Nur nach ausdrücklicher Freigabe (docs/compliance/freigabe-checkliste-board-test.md). NICHT am Board erprobt.
#
#   bash tools/restore-sectors-6-7-10-11.sh                           Standard = Trockenlauf: prüft Abzug und Sektor-SHA-256, KEIN Gerätezugriff, kein root
#   bash tools/restore-sectors-6-7-10-11.sh --dry-run                 dasselbe (gewinnt auch gegen EDGE_RESTORE_HIGH_EXECUTE)
#   sudo EDGE_RESTORE_HIGH_EXECUTE=1 bash tools/restore-sectors-6-7-10-11.sh   echter Lauf: root, get_throttled 0x0, Holder-Prüfung,
#                                                                     Schreiben, verify_image, Readback und SHA-256 je Sektor
#
# Abzug-Pfad über EDGE_ZUSTANDSABZUG (Standard: ~/zustandsabzug/<Datei> des aufrufenden Benutzers).
# Nach dem Lauf bleibt das Ziel angehalten (kein "reset run"); Neustart per Power-Cycle.

set -euo pipefail
. "$(dirname "$(readlink -f "$0")")/lib-board-checks.sh"

DUMP_NAME="zustandsabzug-flash-0x08000000-1M-20261223-1653.bin"
DUMP_HOME=""
command -v getent >/dev/null 2>&1 && DUMP_HOME="$(getent passwd "${SUDO_USER:-${USER:-root}}" | cut -d: -f6 || true)"
DUMP="${EDGE_ZUSTANDSABZUG:-${DUMP_HOME:-${HOME}}/zustandsabzug/${DUMP_NAME}}"
DUMP_SHA256="64e0ce957266c1b4c0ac734bc1dda75e57188ec8d9e61b69ad687bfd5cef9527"
DUMP_BYTES=1048576
FLASH_BASE=$((0x08000000))
SECTOR_BYTES=$((128 * 1024))

# Sektornummer, Adresse, SHA-256 des Sektors im Zustandsabzug
SECTORS=("6 0x08040000 006563987d532dc1b85a23f2b04dec1f1334ccd5a1fb41c1d9f4d93b3603297f"
         "7 0x08060000 e8599f87b01d30461176c9a12f9893b72f2311c9e71e2f6df924bcf9029be022"
         "10 0x080C0000 71c7489dd474c5bbb9fdf5d1b4fc30d60acc488062ff8493bf661f0edeeec141"
         "11 0x080E0000 4a2e12edeaac5155e1059603239f347d253dc52a231d7aa1739ab8c802804812")

ONLY="${EDGE_RESTORE_ONLY:-6 7 10 11}"
SEL=()
for e in "${SECTORS[@]}"; do read -r n _ _ <<<"${e}"; case " ${ONLY} " in *" ${n} "*) SEL+=("${e}") ;; esac; done
for w in ${ONLY}; do case " 6 7 10 11 " in *" ${w} "*) ;; *) fail "EDGE_RESTORE_ONLY: Sektor ${w} nicht erlaubt (nur 6 7 10 11)" ;; esac; done
[ "${#SEL[@]}" -ge 1 ] || fail "EDGE_RESTORE_ONLY: keine Sektoren gewählt"
SECTORS=("${SEL[@]}")

DRY=1
EXEC="${EDGE_RESTORE_HIGH_EXECUTE:-0}"
case "${1:-}" in
    "") [ "${EXEC}" = "1" ] && DRY=0 ;;
    --dry-run) DRY=1 ;;
    *) fail "Unbekanntes Argument '$1' (erlaubt: --dry-run)" ;;
esac
[ "$#" -le 1 ] || fail "Zu viele Argumente"

# Festwerte prüfen, bevor irgendetwas anderes passiert: genau diese vier Adressen, 128 KB, keine Überschneidung mit 0 bis 5, 8, 9
ALLOWED=" 0x08040000 0x08060000 0x080C0000 0x080E0000 "
for e in "${SECTORS[@]}"; do
    read -r n addr _ <<<"${e}"
    case "${ALLOWED}" in *" ${addr} "*) ;; *) fail "interner Fehler: Adresse ${addr} nicht erlaubt" ;; esac
    [ $((addr)) -ge $((0x08040000)) ] || fail "interner Fehler: ${addr} unterhalb Sektor 6"
    if [ $((addr)) -ge $((0x08080000)) ] && [ $((addr)) -lt $((0x080C0000)) ]; then fail "interner Fehler: ${addr} liegt in Sektor 8 oder 9"; fi
    [ $((addr + SECTOR_BYTES)) -le $((0x08100000)) ] || fail "interner Fehler: ${addr} über dem Flash-Ende"
done

[ -f "${DUMP}" ] || fail "Zustandsabzug fehlt: ${DUMP}"
[ "$(stat -c %s "${DUMP}")" -eq "${DUMP_BYTES}" ] || fail "Zustandsabzug hat nicht ${DUMP_BYTES} Byte"
[ "$(sha256_of "${DUMP}")" = "${DUMP_SHA256}" ] || fail "Prüfsumme des Zustandsabzugs stimmt nicht"
echo "OK Zustandsabzug ${DUMP_SHA256}"

WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT
chmod 700 "${WORK}"
OCD_WRITE=()
for e in "${SECTORS[@]}"; do
    read -r n addr want <<<"${e}"
    f="${WORK}/s${n}.bin"
    dd if="${DUMP}" of="${f}" bs=1 skip=$((addr - FLASH_BASE)) count="${SECTOR_BYTES}" status=none
    [ "$(stat -c %s "${f}")" -eq "${SECTOR_BYTES}" ] || fail "Sektor ${n}: Teilabbild nicht ${SECTOR_BYTES} Byte"
    got="$(sha256_of "${f}")"
    [ "${got}" = "${want}" ] || fail "Sektor ${n}: SHA-256 ${got} statt ${want}"
    printf 'OK Sektor %-2s %s  %d B  sha256 %s\n' "${n}" "${addr}" "${SECTOR_BYTES}" "${got}"
    OCD_WRITE+=(-c "flash write_image erase ${f} ${addr} bin" -c "verify_image ${f} ${addr} bin")
done
echo "Ausgeschlossen: Sektoren 0 bis 5 (flash-phase2.sh und restore-sectors-0-4.sh bleiben allein zuständig), Sektoren 8 und 9"

CMD=("${OPENOCD[@]}" -c "init" -c "reset halt" "${OCD_WRITE[@]}" -c "shutdown")

if [ "${DRY}" -eq 1 ]; then
    echo "Geplanter Befehl: ${CMD[*]}"
    echo "Geplanter Readback je Sektor: dump_image <Datei> <Adresse> 0x20000, danach SHA-256 gegen die Werte oben"
    echo "ÜBERSPRUNGEN (Trockenlauf, NICHT ausgeführt): root, get_throttled (Regel 3.6), Holder-Prüfung, OpenOCD."
    echo "Trockenlauf beendet. Kein Gerätezugriff, nichts geschrieben."
    exit 0
fi

require_root
check_throttled
check_holders
echo "Geplanter Befehl: ${CMD[*]}"
echo "LÖSCHT UND SCHREIBT Flash (Sektoren 6, 7, 10, 11)."
"${CMD[@]}"

# Readback und SHA-256 je Sektor (nur lesend)
RB=()
for e in "${SECTORS[@]}"; do
    read -r n addr _ <<<"${e}"
    RB+=(-c "dump_image ${WORK}/rb${n}.bin ${addr} ${SECTOR_BYTES}")
done
"${OPENOCD[@]}" -c "init" "${RB[@]}" -c "shutdown"
bad=0
for e in "${SECTORS[@]}"; do
    read -r n addr want <<<"${e}"
    got="$(sha256_of "${WORK}/rb${n}.bin")"
    if [ "${got}" = "${want}" ]; then echo "READBACK OK Sektor ${n} ${got}"; else echo "READBACK FEHLER Sektor ${n}: ${got} statt ${want}" >&2; bad=1; fi
done
[ "${bad}" -eq 0 ] || fail "Readback stimmt nicht: nichts weiter schreiben, Befund sichern"
echo "Fertig. Ziel bleibt angehalten; Neustart per Power-Cycle."
