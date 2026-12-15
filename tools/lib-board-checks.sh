# Gemeinsame Prüfroutinen für flash.sh, restore-backup.sh und probe-readonly.sh.
# Wird per "source" eingebunden, nicht direkt ausgeführt. Ändert, startet und beendet keine Prozesse.

SERIAL_DEV="/dev/ttyACM0"
STLINK_VID_PID="0483:374b"                      # ST-LINK/V2.1 laut lsusb
OPENOCD_SCRIPTS="${OPENOCD_SCRIPTS:-/usr/share/openocd/scripts}"
BACKUP="${EDGE_BACKUP:-/home/<host-user>/edgenode/backup/flash-0x08000000-1M.bin}"
BACKUP_SHA256="495b6cf96140ca1e2c033a4b0e159ff9737612dcaa71b54b765d8c8d0caeeb8f"
BACKUP_BYTES=1048576
SECTOR0_BYTES=$((16 * 1024))

# Hinweis: "init" mit target/stm32f4x.cfg schreibt DBGMCU_CR und DBGMCU_APB1_FZ (Debug-Bits).
OPENOCD=(openocd -s "${OPENOCD_SCRIPTS}" -f interface/stlink.cfg -f target/stm32f4x.cfg)

fail() { echo "ABBRUCH: $*" >&2; exit 1; }

sha256_of() { sha256sum "$1" | cut -d' ' -f1; }

check_backup() {
    [ -f "${BACKUP}" ] || fail "Backup fehlt: ${BACKUP}"
    [ "$(stat -c %s "${BACKUP}")" -eq "${BACKUP_BYTES}" ] || fail "Backup hat nicht ${BACKUP_BYTES} Byte"
    local actual
    actual="$(sha256_of "${BACKUP}")"
    [ "${actual}" = "${BACKUP_SHA256}" ] || fail "Backup-Prüfsumme stimmt nicht. Erwartet ${BACKUP_SHA256}, gefunden ${actual}"
    echo "OK Backup-Prüfsumme ${BACKUP_SHA256}"
}

require_root() {
    [ "$(id -u)" -eq 0 ] || fail "Nicht als root gestartet. Die Holder-Prüfung braucht root (sudo)."
}

# Gibt die fd-Pfade aller Prozesse aus, die auf eines der Muster zeigen.
# Rückgabe 1, wenn mindestens ein Prozess nicht lesbar war (Prozessende zählt nicht).
scan_open_files() {
    local expr=() pattern errors status=0
    for pattern in "$@"; do
        [ "${#expr[@]}" -eq 0 ] || expr+=(-o)
        expr+=(-lname "${pattern}")
    done
    errors="$(mktemp)"
    LC_ALL=C find /proc/[0-9]*/fd -maxdepth 1 \( "${expr[@]}" \) -print 2>"${errors}" || true
    if grep -qv 'No such file or directory' "${errors}"; then
        status=1
    fi
    rm -f "${errors}"
    return "${status}"
}

# USB-Geräteknoten des ST-LINK, z. B. /dev/bus/usb/001/004. Genau ein ST-LINK erwartet.
stlink_usb_node() {
    local list count bus dev
    list="$(lsusb -d "${STLINK_VID_PID}" || true)"
    count="$(grep -c . <<<"${list}" || true)"
    [ "${count}" -eq 1 ] || fail "Erwartet genau einen ST-LINK (${STLINK_VID_PID}), gefunden: ${count}"
    bus="$(awk '{print $2}' <<<"${list}")"
    dev="$(awk '{sub(":", "", $4); print $4}' <<<"${list}")"
    echo "/dev/bus/usb/${bus}/${dev}"
}

# Serielles Gerät und ST-LINK-USB-Knoten dürfen von keinem Prozess gehalten werden.
# Unmittelbar vor dem OpenOCD-Aufruf ausführen.
check_holders() {
    local node hits
    [ -e "${SERIAL_DEV}" ] || fail "${SERIAL_DEV} existiert nicht"
    node="$(stlink_usb_node)" || exit 1
    [ -e "${node}" ] || fail "USB-Knoten ${node} existiert nicht"
    hits="$(scan_open_files '/dev/ttyACM*' "${node}")" \
        || fail "Nicht alle Prozesse lesbar. Belegung nicht vollständig prüfbar."
    [ -z "${hits}" ] || fail "ttyACM oder ST-LINK ist belegt:
${hits}"
    echo "OK kein Prozess hält ttyACM oder den ST-LINK (${node})"
}
