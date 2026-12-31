#!/bin/sh
# tests/host/test_config_record.sh <test_edge_config> - prueft firmware/tools/config_record.py gegen den C-Leser.
# Erfundene Werte. Arbeitet in einem eigenen Ordner ausserhalb jedes Repositorys.
set -eu
TOOL="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/../../firmware/tools/config_record.py"
CHK=$1; N=0
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
die() { echo "FAIL config_record: $*"; exit 1; }
base() { printf 'knoten = edge-test1\nland = DE\nleistung = 10\nssid = TESTNETZ\nkennwort = testpass123\nbroker = broker.example\nport = 1883\n'; }
no() {      # <Beschreibung> <erwartetes Wort>: Aufruf muss scheitern, ohne Ziel und ohne Werte in der Ausgabe
    rm -f "$W/x.cfg"
    if python3 "$TOOL" "$W/x.cfg" "$W/q" > "$W/o" 2>&1; then die "angenommen: $1"; fi
    grep -q "ABBRUCH: .*$2" "$W/o" || die "falsche Meldung: $1"
    [ ! -e "$W/x.cfg" ] || die "Ziel trotz Fehler: $1"
    ! grep -q "testpass\|TESTNETZ\|brokerpass\|example" "$W/o" || die "Wert in der Ausgabe: $1"
    N=$((N + 1))
}
{ base; printf 'benutzer = edge\nbrokerkennwort = brokerpass456\nip = dhcp\n'; } > "$W/q"
python3 "$TOOL" "$W/a.cfg" "$W/q" > "$W/o"
! grep -q "testpass\|TESTNETZ" "$W/o" || die "Wert in der Ausgabe"
[ "$(stat -c '%a %s' "$W/a.cfg")" = "600 316" ] || die "Rechte oder Laenge"
if python3 "$TOOL" "$W/a.cfg" "$W/q" > /dev/null 2>&1; then die "ueberschreibt"; fi
{ cat "$W/q"; echo 'gassensor = ein'; } > "$W/qg"
python3 "$TOOL" "$W/c.cfg" "$W/qg" > /dev/null
[ "$(od -An -tu1 -j22 -N2 "$W/c.cfg" | tr -s ' ')" = " 1 0" ] || die "Gassensor: Byte 22/23"
[ "$(od -An -tu1 -j22 -N2 "$W/a.cfg" | tr -s ' ')" = " 0 0" ] || die "ohne Angabe: Byte 22/23"
{ cat "$W/q"; echo 'gassensor = aus'; } > "$W/qa"
python3 "$TOOL" "$W/d.cfg" "$W/qa" > /dev/null
cmp -s "$W/a.cfg" "$W/d.cfg" || die "gassensor = aus ist nicht gleich dem Satz ohne Angabe" 
{ cat "$W/q"; echo 'multigas = ein'; } > "$W/qm"
python3 "$TOOL" "$W/m.cfg" "$W/qm" > /dev/null
[ "$(od -An -tu1 -j22 -N2 "$W/m.cfg" | tr -s ' ')" = " 2 0" ] || die "Multigas: Byte 22/23"
{ cat "$W/q"; echo 'gassensor = ein'; echo 'multigas = ein'; } > "$W/qb"
python3 "$TOOL" "$W/n.cfg" "$W/qb" > /dev/null
[ "$(od -An -tu1 -j22 -N2 "$W/n.cfg" | tr -s ' ')" = " 3 0" ] || die "beide Optionen: Byte 22/23"
{ cat "$W/q"; echo 'mac = 02-ed-00-00-00-01'; } > "$W/qc"
python3 "$TOOL" "$W/c3.cfg" "$W/qc" > /dev/null
[ "$(stat -c '%a %s' "$W/c3.cfg")" = "600 324" ] || die "MAC: Laenge 324"
[ "$(od -An -tu1 -j4 -N4 "$W/c3.cfg" | tr -s ' ')" = " 3 0 68 1" ] || die "MAC: Fassung und Laenge"
[ "$(od -An -tx1 -j316 -N8 "$W/c3.cfg" | tr -s ' ')" = " 02 ed 00 00 00 01 00 00" ] || die "MAC: Byte 316 bis 323"
{ cat "$W/q"; echo 'mac ='; } > "$W/qe"
python3 "$TOOL" "$W/c4.cfg" "$W/qe" > /dev/null
cmp -s "$W/a.cfg" "$W/c4.cfg" || die "leere mac ist nicht gleich dem Satz ohne Angabe"
{ cat "$W/q"; echo 'modbus = ein'; echo 'mqtt = ein'; } > "$W/qx"
python3 "$TOOL" "$W/x1.cfg" "$W/qx" > /dev/null
[ "$(od -An -tu1 -j22 -N2 "$W/x1.cfg" | tr -s ' ')" = " 4 0" ] || die "Modbus und MQTT: Byte 22/23"
{ cat "$W/q"; echo 'modbus = aus'; echo 'mqtt = ein'; } > "$W/qy"
python3 "$TOOL" "$W/x2.cfg" "$W/qy" > /dev/null
cmp -s "$W/a.cfg" "$W/x2.cfg" || die "modbus = aus, mqtt = ein ist nicht gleich dem Satz ohne Angabe"
{ base | grep -v '^broker \|^port '; printf 'ip = dhcp\nmodbus = ein\nmqtt = aus\n'; } > "$W/qz"
python3 "$TOOL" "$W/e.cfg" "$W/qz" > /dev/null
[ "$(od -An -tu1 -j20 -N4 "$W/e.cfg" | tr -s ' ')" = " 0 0 12 0" ] || die "nur Modbus: Byte 20 bis 23"
{ cat "$W/q"; echo 'fernneustart = ein'; } > "$W/qr"
python3 "$TOOL" "$W/r.cfg" "$W/qr" > /dev/null
[ "$(od -An -tu1 -j22 -N2 "$W/r.cfg" | tr -s ' ')" = " 16 0" ] || die "Fernneustart: Byte 22/23"
{ cat "$W/q"; printf 'fernleistung_mqtt = ein\nfernleistung_modbus = ein\n'; } > "$W/qt"
python3 "$TOOL" "$W/t.cfg" "$W/qt" > /dev/null
[ "$(od -An -tu1 -j22 -N2 "$W/t.cfg" | tr -s ' ')" = " 96 0" ] || die "Fernleistung: Byte 22/23"
{ cat "$W/q"; echo 'ipv6 = ein'; } > "$W/qv"
python3 "$TOOL" "$W/v.cfg" "$W/qv" > /dev/null
[ "$(od -An -tu1 -j22 -N2 "$W/v.cfg" | tr -s ' ')" = " 128 0" ] || die "IPv6: Byte 22/23"
{ base; printf '# Kommentar\n\nip = 192.0.2.50\nmaske = 255.255.255.0\ngateway = 192.0.2.1\ndns = 192.0.2.1\n'; } > "$W/q"
python3 "$TOOL" "$W/b.cfg" "$W/q" > /dev/null
"$CHK" "$W/a.cfg" "$W/b.cfg" "$W/c.cfg" "$W/c3.cfg" "$W/e.cfg" "$W/r.cfg" "$W/t.cfg" "$W/v.cfg"
for k in knoten land leistung ssid kennwort broker port; do { base | grep -v "^$k "; echo 'ip = dhcp'; } > "$W/q"; no "ohne $k" "$k fehlt"; done
base > "$W/q"; no "ohne ip" "ip fehlt"
set_to() { { base | grep -v "^$1 "; [ "$1" = ip ] || echo 'ip = dhcp'; printf '%s\n' "$1 = $2"; } > "$W/q"; no "$1" "$1"; }
set_to knoten Edge1; set_to knoten a/b; set_to knoten abcdefghijklmnopq; set_to land XX; set_to land de; set_to leistung 0; set_to leistung 128; set_to kennwort kurz; set_to port 0; set_to port 65536
set_to broker 300.1.1.1; set_to broker a..b; set_to brokerkennwort brokerpass456; set_to ssid 123456789012345678901234567890123
set_to gateway 192.0.2.1; set_to ip 192.0.2.300; set_to gassensor an; set_to gassensor EIN; set_to multigas an; set_to multigas EIN; set_to modbus an; set_to fernneustart an; set_to fernleistung_mqtt an; set_to fernleistung_modbus EIN; set_to ipv6 an; set_to mqtt an; set_to mqtt aus; set_to mac 01:00:5e:00:00:01; set_to mac 00:00:00:00:00:00; set_to mac 02:ED:00:00:00; set_to mac 02ED00000001; set_to mac 02:ED:00:00:00:0G
{ base; printf 'ip = 192.0.2.50\nmaske = 255.255.255.0\n'; } > "$W/q"; no "Name ohne DNS" "dns"
{ base | grep -v '^port '; printf 'ip = dhcp\nmodbus = ein\nmqtt = aus\n'; } > "$W/q"; no "Broker ohne Port" "port fehlt"
{ base | grep -v '^broker \|^port '; printf 'ip = dhcp\nmodbus = ein\n'; } > "$W/q"; no "MQTT ohne Broker" "broker fehlt"
{ base; printf 'ip = dhcp\nland = DE\n'; } > "$W/q"; no "doppelt" "Zeile 9"
{ base; printf 'ip = dhcp\nunbekannt = 1\n'; } > "$W/q"; no "unbekannt" "Zeile 9"
{ base; echo 'ip = dhcp'; } > "$W/q"
mkdir -p "$W/repo/.git" "$W/repo/tief"; ln -s "$W/repo/tief" "$W/link"
for d in repo repo/tief link; do
    if python3 "$TOOL" "$W/$d/x.cfg" "$W/q" > "$W/o" 2>&1; then die "schreibt ins Repository"; fi
    grep -q "Git-Repository" "$W/o" || die "falsche Meldung"; N=$((N + 1))
done
cp "$W/q" "$W/repo/q"
if python3 "$TOOL" "$W/y.cfg" "$W/repo/q" > /dev/null 2>&1; then die "liest aus dem Repository"; fi
echo "config_record: $((N + 1)) Ablehnungen wie erwartet"
