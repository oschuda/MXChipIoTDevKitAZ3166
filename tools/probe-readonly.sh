#!/usr/bin/env bash
# Lesender Test des AZ3166 über ST-LINK. Kein Flash-Schreiben, kein Erase, kein Reset.
#
# "init" hält den Kern nicht für einen Reset an, schreibt aber über target/stm32f4x.cfg die
# Debug-Register DBGMCU_CR und DBGMCU_APB1_FZ (bleiben bis zum Power-on-Reset gesetzt).
#
# Freigabe: Nur mit ausdrücklicher Nutzerfreigabe starten.
# Aufruf:   sudo tools/probe-readonly.sh

set -euo pipefail
. "$(dirname "$(readlink -f "$0")")/lib-board-checks.sh"

command -v openocd >/dev/null || fail "openocd fehlt"
[ -f "${OPENOCD_SCRIPTS}/interface/stlink.cfg" ] || fail "interface/stlink.cfg fehlt unter ${OPENOCD_SCRIPTS}"
[ -f "${OPENOCD_SCRIPTS}/target/stm32f4x.cfg" ] || fail "target/stm32f4x.cfg fehlt unter ${OPENOCD_SCRIPTS}"

require_root
check_holders

# mdw = Speicher lesen. 0x08000000: SP, 0x08000004: Reset-Vektor, 0x1FFFC000: Option Bytes.
echo "Lesender Test. Keine Flash-Schreibbefehle."
"${OPENOCD[@]}" -c "init" -c "mdw 0x08000000 2" -c "mdw 0x1FFFC000 1" -c "shutdown"
