#!/usr/bin/env bash
# Liest den gesamten 1-MiB-Flash in eine Datei (Rechte 600) und gibt SHA-256 je Sektor aus. RUND UM LESEND: kein Erase, kein Write, kein Reset.
# OpenOCD "init" setzt die Debug-Bits (DBGMCU) bis zum nächsten Power-on-Reset.
# Nur mit ausdrücklicher Freigabe. Verlangt root, get_throttled 0x0 und freien ttyACM/ST-LINK (wie die Schreibskripte).
#
#   sudo bash tools/dump-flash-state.sh <Zieldatei>        (Zieldatei darf nicht existieren; nicht in einem Git-Repository)

set -euo pipefail
. "$(dirname "$(readlink -f "$0")")/lib-board-checks.sh"

OUT="${1:-}"
[ -n "${OUT}" ] && [ "$#" -eq 1 ] || fail "Aufruf: tools/dump-flash-state.sh <Zieldatei>"
[ ! -e "${OUT}" ] || fail "Zieldatei existiert schon: ${OUT}"
d="$(dirname "$(readlink -f "${OUT}")")"
while [ "${d}" != "/" ]; do [ ! -e "${d}/.git" ] || fail "Zieldatei liegt in einem Git-Repository"; d="$(dirname "${d}")"; done

require_root
check_throttled
check_holders
umask 077
"${OPENOCD[@]}" -c "init" -c "dump_image ${OUT} 0x08000000 0x100000" -c "shutdown"
[ "$(stat -c %s "${OUT}")" -eq 1048576 ] || fail "Abzug hat nicht 1048576 Byte"
chmod 600 "${OUT}"
[ -z "${SUDO_USER:-}" ] || chown "${SUDO_USER}:" "${OUT}"
echo "Abzug ${OUT} sha256 $(sha256_of "${OUT}")"
off=0; n=0
for sz in 16384 16384 16384 16384 65536 131072 131072 131072 131072 131072 131072 131072; do
    printf 'Sektor %-2d 0x%08X %6d B sha256 %s\n' "${n}" $((0x08000000 + off)) "${sz}" "$(dd if="${OUT}" bs=1 skip=${off} count=${sz} status=none | sha256sum | cut -d' ' -f1)"
    off=$((off + sz)); n=$((n + 1))
done
