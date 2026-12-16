#!/bin/bash
# Fuehrt ein RAM-Testprogramm auf dem Board aus. Nur mit ausdruecklicher Freigabe, als root.
#   run.sh <Ordner>/<Programm> <SHA-256 von Programm.bin> <SHA-256 Basisstand> <Groesse Basisstand> [Dienst ...]
# Dienste: systemd-Units, deren Zustand vorher und nachher nur angezeigt wird. Namen nicht im Repo ablegen.
# Kein Schreiben, kein Loeschen im Flash, kein Restore. OpenOCD-Flashbefehle kommen nicht vor.
# Schritt B braucht zusaetzlich: env BLOB=<Firmware ausserhalb des Repos> FREIGABE_B=<SHA-256 von schritt_b.bin>
# Schritt C ebenso: env BLOB=<Firmware> NVRAM=<NVRAM, ebenfalls ausserhalb> FREIGABE_C=<SHA-256 von schritt_c.bin>
# Schritt D wie Schritt C, aber mit FREIGABE_D=<SHA-256 von schritt_d.bin>
# Schritt E (Funk!) wie Schritt C, aber mit FREIGABE_E=<SHA-256 von schritt_e.bin>. Dazu muessen beide
# Hintergrunddienste angegeben sein und laufen, und der Pi darf keine Unterspannung melden.
# Schritt F (Funk und Anmeldung am WLAN) wie Schritt E, aber mit FREIGABE_F=<SHA-256 von schritt_f.bin> und
# CONFIG=<Datensatz aus firmware/tools/config_record.py, ausserhalb des Repos, Rechte 600>. Das RAM wird danach ueberschrieben.
# Ein Programm, das hier nicht bekannt ist, wird nicht ausgefuehrt.
set -euo pipefail
P=$1; D=$(dirname "$P"); WANT=$2; BASE=$3; SIZE=$4; shift 4
SVC=("$@")
DEV=${DEV:-/dev/ttyACM0}                  # nur fuer den Trockenlauf aenderbar
THR=${THR:-/sys/devices/platform/soc/soc:firmware/get_throttled}       # ebenso
OCD=(timeout 300 openocd -s /usr/share/openocd/scripts -f interface/stlink.cfg -f target/stm32f4x.cfg
     -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled")
fail() { echo "ABBRUCH: $*"; exit 1; }
sha() { sha256sum "$1" | cut -d' ' -f1; }
services() {
    [ ${#SVC[@]} -gt 0 ] || { echo "nicht geprueft, keine angegeben"; return 0; }
    systemctl show "${SVC[@]}" -p Id,ActiveState,MainPID,NRestarts | paste -sd' '
}
power_state() {     # 0 = Versorgung des Pi in Ordnung, 1 = Unterspannung jetzt. Fehler, wenn nicht lesbar
    local v
    v=$(cat "$THR" 2> /dev/null) || return 1
    [[ "$v" =~ ^[0-9a-f]+$ ]] || return 1
    echo $((0x$v & 1))
}
WATCH=0; LOW=0
watch_power() { [ "$WATCH" = 0 ] || [ "$(power_state || echo 1)" = 0 ] || LOW=1; }

free() { ! fuser "$DEV" "$NODE" > /dev/null 2>&1; }

LOAD=()
WIPE=()
extern_file() {     # <Variable> <SHA-256> <Adresse>: Herstellerdatei pruefen und zum Laden vormerken
    local f g
    f=$(realpath -e "${!1:-}" 2> /dev/null) || fail "$1 fehlt"
    [[ "$f" =~ ^[A-Za-z0-9/._-]+$ ]] || fail "$1-Pfad enthaelt Sonderzeichen"
    g=$f
    while [ "$g" != / ]; do g=$(dirname "$g"); [ ! -e "${g%/}/.git" ] || fail "$1 liegt in einem Git-Repository"; done
    [ "$(sha "$f")" = "$2" ] || fail "$1 hat eine andere Pruefsumme"
    LOAD+=(-c "load_image $f $3 bin")
}
config_file() {     # Zugangsdaten: nur Ort, Groesse und Rechte pruefen. Keine Pruefsumme: sie waere ein Merkmal des Kennworts
    local f g
    f=$(realpath -e "${CONFIG:-}" 2> /dev/null) || fail "CONFIG fehlt"
    [[ "$f" =~ ^[A-Za-z0-9/._-]+$ ]] || fail "CONFIG-Pfad enthaelt Sonderzeichen"
    g=$f
    while [ "$g" != / ]; do g=$(dirname "$g"); [ ! -e "${g%/}/.git" ] || fail "CONFIG liegt in einem Git-Repository"; done
    [ "$(stat -c '%F %s %a' "$f")" = "regular file 300 600" ] || fail "CONFIG: 300 Byte und Rechte 600 erwartet"
    [ "$(head -c 4 "$f" | tr -d '\0')" = EDGC ] || fail "CONFIG ist kein Datensatz"
    LOAD+=(-c "load_image $f $1 bin")
}
FW=bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f
case "$(basename "$P")" in                      # Sperre vor jedem Geraetezugriff
schritt_b)
    [ "${FREIGABE_B:-}" = "$WANT" ] || fail "Schritt B ist gesperrt: Freigabe fuer Lizenz und SWD fehlt"
    extern_file BLOB $FW 0x2000A000 ;;
schritt_c)
    [ "${FREIGABE_C:-}" = "$WANT" ] || fail "Schritt C ist gesperrt: Freigabe fuer Lizenz und SWD fehlt"
    extern_file BLOB $FW 0x2000A000
    extern_file NVRAM e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4 0x2003F000 ;;
schritt_d)
    [ "${FREIGABE_D:-}" = "$WANT" ] || fail "Schritt D ist gesperrt: Freigabe fuer Lizenz und SWD fehlt"
    extern_file BLOB $FW 0x2000A000
    extern_file NVRAM e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4 0x2003F000 ;;
schritt_e|schritt_f)                            # schaltet den Funk ein
    if [ "$(basename "$P")" = schritt_e ]; then
        [ "${FREIGABE_E:-}" = "$WANT" ] || fail "Schritt E ist gesperrt: Freigabe fuer Lizenz und SWD fehlt"
    else
        [ "${FREIGABE_F:-}" = "$WANT" ] || fail "Schritt F ist gesperrt: Freigabe fuer Lizenz und SWD fehlt"
        config_file 0x2003F800
        WIPE=(-c "reset halt" -c "mww 0x20000000 0 65536")      # 256 KB RAM: keine Zugangsdaten zuruecklassen
    fi
    extern_file BLOB $FW 0x2000A000
    extern_file NVRAM e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4 0x2003F000
    [ ${#SVC[@]} -ge 2 ] || fail "beide Hintergrunddienste angeben"
    for s in "${SVC[@]}"; do systemctl is-active -q "$s" || fail "ein Hintergrunddienst laeuft nicht"; done
    power_state > /dev/null || fail "Unterspannungsmeldung des Pi nicht lesbar"
    [ "$(power_state)" = 0 ] || fail "der Pi meldet Unterspannung"
    WATCH=1 ;;
sdio_basis|schritt_a) ;;                        # ohne Herstellerdateien
*) fail "unbekanntes Programm" ;;
esac
[ "$(id -u)" = 0 ] || fail "braucht root fuer die Belegungspruefung"
[ "$(sha "$P.bin")" = "$WANT" ] || fail "Testprogramm hat eine andere Pruefsumme"
ADDR=$(lsusb -d 0483:374b | sed -nE 's/^Bus ([0-9]+) Device ([0-9]+):.*/\1\/\2/p')
NODE=/dev/bus/usb/$ADDR
[ -c "$NODE" ] || fail "nicht genau ein ST-LINK gefunden"
free || fail "$DEV oder ST-LINK belegt"
SUM=$(python3 -c 'import struct,sys; b=open(sys.argv[1],"rb").read(); print("0x%08X" % (sum(struct.unpack("<%dI" % (len(b)//4), b)) & 0xFFFFFFFF))' "$P.bin")
ENTRY=$(arm-none-eabi-nm "$P.elf" | awk '$3=="entry"{print "0x"$1}')
echo "Dienste vorher: $(services)"

TOUCHED=0
finish() {
    if [ "$TOUCHED" = 1 ]; then
        echo "--- Abschluss: Reset in die normale Firmware"
        if [ ${#WIPE[@]} -gt 0 ]; then
            "${OCD[@]}" -c init "${WIPE[@]}" -c shutdown > "$D/ocd_wipe.log" 2>&1 && echo "RAM ueberschrieben" || echo "RAM NICHT UEBERSCHRIEBEN: Zugangsdaten koennen noch darin stehen"
        fi
        "${OCD[@]}" -c init -c "reset run" -c shutdown > "$D/ocd_end.log" 2>&1 && echo "Reset ok" || { echo "RESET FEHLGESCHLAGEN"; cat "$D/ocd_end.log"; }
    fi
    echo "Dienste nachher: $(services)"
}
trap finish EXIT
TOUCHED=1

echo "--- 1 Reset, Halt, Flash lesen"
"${OCD[@]}" -c init -c "reset halt" -c "reg pc" -c "dump_image $D/vorher.bin 0x08000000 0x100000" -c shutdown > "$D/ocd1.log" 2>&1 || { cat "$D/ocd1.log"; fail "Lesen"; }
grep -E "halted|pc|dumped|Warn|Error" "$D/ocd1.log" || true
head -c "$SIZE" "$D/vorher.bin" > "$D/v.bin"
[ "$(sha "$D/v.bin")" = "$BASE" ] || fail "Flash entspricht nicht dem Basisstand"
echo "Flash vorher: erste $SIZE Byte = $BASE, 1 MiB = $(sha "$D/vorher.bin")"

echo "--- 2 Testprogramm ins RAM laden und starten, Einsprung $ENTRY"
stty -F $DEV 115200 raw -echo -crtscts
timeout 170 cat $DEV > "$D/uart.log" & CAT=$!
sleep 0.5
"${OCD[@]}" -c init -c "reset halt" "${LOAD[@]}" -c "load_image $P.bin 0x20000000 bin" -c "resume $ENTRY" -c shutdown > "$D/ocd2.log" 2>&1 || { cat "$D/ocd2.log"; fail "Laden"; }
grep -E "halted|downloaded|written|Warn|Error" "$D/ocd2.log" || true
for _ in $(seq 1 320); do watch_power; grep -aq "=== ENDE\|!!! Fault" "$D/uart.log" 2> /dev/null && break; sleep 0.5; done
sleep 0.5
kill $CAT 2> /dev/null || true; wait $CAT 2> /dev/null || true
cat "$D/uart.log"
OK=1
watch_power
[ "$LOW" = 0 ] || { echo "PI MELDETE UNTERSPANNUNG WAEHREND DES LAUFS"; OK=0; }
grep -aq "Abbildsumme=$SUM" "$D/uart.log" || { echo "ABBILDSUMME FEHLT ODER FALSCH, erwartet $SUM"; OK=0; }
grep -aq "=== ENDE: bestanden [0-9]* nicht bestanden 0" "$D/uart.log" || { echo "TEST NICHT BESTANDEN ODER NICHT BEENDET"; OK=0; }

echo "--- 3 Reset, Halt, Flash erneut lesen"
"${OCD[@]}" -c init -c "reset halt" -c "dump_image $D/nachher.bin 0x08000000 0x100000" -c shutdown > "$D/ocd3.log" 2>&1 || { cat "$D/ocd3.log"; fail "Lesen nachher"; }
head -c "$SIZE" "$D/nachher.bin" > "$D/n.bin"
echo "Flash nachher: erste $SIZE Byte = $(sha "$D/n.bin"), 1 MiB = $(sha "$D/nachher.bin")"
[ "$(sha "$D/n.bin")" = "$BASE" ] && cmp "$D/vorher.bin" "$D/nachher.bin" && echo "FLASH UNVERAENDERT (1 MiB byteweise gleich)" || { echo "FLASH WEICHT AB"; OK=0; }

timeout 15 cat $DEV > "$D/base.log" & CAT=$!
sleep 0.5
finish; TOUCHED=0
wait $CAT 2> /dev/null || true
echo "--- 4 Ausgabe der normalen Firmware nach dem Reset"
head -c 1500 "$D/base.log"
[ "$OK" = 1 ]
