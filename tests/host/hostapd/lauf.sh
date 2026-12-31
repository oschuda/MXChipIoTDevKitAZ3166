#!/bin/sh
# lauf.sh - die eigene WPA2-Anmeldung (wpa2.c) gegen ein echtes hostapd. Braucht Linux, root, hostapd, iw, mac80211_hwsim.
# Alles laeuft in zwei eigenen Netz-Namensraeumen mit simulierten Funkkarten. Vorhandene Schnittstellen werden nicht angefasst,
# deshalb auch kein country_code in hostapd (das wuerde fuer den ganzen Rechner gelten). Dauer rund eine Minute.
# Aufruf: sudo sh tests/host/hostapd/lauf.sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT="$HERE/../../.."
W=$(mktemp -d)
HP=""
if lsmod | grep -q '^mac80211_hwsim'; then echo "mac80211_hwsim ist schon geladen, Abbruch"; exit 2; fi
ende() {
    [ -z "$HP" ] || kill "$HP" 2>/dev/null || true
    ip netns del wpa_ap 2>/dev/null || true
    ip netns del wpa_sta 2>/dev/null || true
    sleep 1
    modprobe -r mac80211_hwsim 2>/dev/null || true
    rm -rf "$W"
}
trap ende EXIT
trap 'exit 1' INT TERM

gcc -std=gnu99 -O2 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all -I"$ROOT/firmware/sys" -I"$ROOT/firmware/drivers/bcm43362" \
    "$HERE/live.c" "$ROOT/firmware/drivers/bcm43362/wpa2.c" "$ROOT/firmware/sys/sys_sha1.c" "$ROOT/firmware/sys/sys_aes.c" -o "$W/live"

modprobe mac80211_hwsim radios=2
ip netns add wpa_ap
ip netns add wpa_sta
set -- $(for d in /sys/class/mac80211_hwsim/hwsim*; do ls "$d/ieee80211"; done)
iw phy "$1" set netns name wpa_ap
iw phy "$2" set netns name wpa_sta
AP="ip netns exec wpa_ap"; ST="ip netns exec wpa_sta"
AI=$($AP iw dev | awk '/Interface/{print $2; exit}')
SI=$($ST iw dev | awk '/Interface/{print $2; exit}')
$AP ip link set lo up
$ST ip link set "$SI" up
$ST ip addr add 10.99.0.2/24 brd + dev "$SI"
$ST sysctl -qw net.ipv4.icmp_echo_ignore_broadcasts=0
MAC=$($AP cat "/sys/class/net/$AI/address" 2>/dev/null || $AP ip -br link show "$AI" | awk '{print $3}')
fails=0

# fall <Name> <Kennwort des Teilnehmers> <Sekunden> <m2|m4|-> <Zeilen fuer hostapd> <Bedingung in awk ueber die Werte> <ping: ja|nein|egal>
fall() {
    printf 'interface=%s\ndriver=nl80211\nssid=EdgeNode-Test\nhw_mode=g\nchannel=1\nauth_algs=1\nwpa=2\nwpa_key_mgmt=WPA-PSK\nrsn_pairwise=CCMP\nwpa_passphrase=nur-zum-testen\n%b' "$AI" "$5" > "$W/h.conf"
    $AP hostapd "$W/h.conf" > "$W/h.log" 2>&1 &
    HP=$!
    i=0
    while ! grep -q "AP-ENABLED" "$W/h.log"; do i=$((i + 1)); [ $i -lt 50 ] || { cat "$W/h.log"; exit 1; }; sleep 0.1; done
    $AP ip addr replace 10.99.0.1/24 brd + dev "$AI"
    a=$4; [ "$a" != - ] || a=""
    $ST "$W/live" "$SI" EdgeNode-Test "$2" "$MAC" 2412 "$3" $a > "$W/s.log" 2>&1 &
    LP=$!
    sleep 1
    # ping des Teilnehmers prueft den Paarschluessel, Rundsendungen des Routers (nur mit dem Gruppenschluessel lesbar) den Gruppenschluessel
    $AP ping -q -b -i 0.2 -w $(($3 - 2)) 10.99.0.255 > "$W/g.log" 2>&1 &
    GP=$!
    $ST ping -q -i 0.2 -w $(($3 - 2)) 10.99.0.1 > "$W/p.log" 2>&1 || true
    wait $GP || true
    wait $LP || true
    erg=$(grep '^ERGEBNIS' "$W/s.log" || true)
    loss=$(sed -n 's/.* \([0-9.]*\)% packet loss.*/\1/p' "$W/p.log")
    gl=$(sed -n 's/.* \([0-9.]*\)% packet loss.*/\1/p' "$W/g.log")
    ok=1
    echo "$erg" | tr ' ' '\n' | awk -F= -v loss="${loss:-100}" -v gl="${gl:-100}" 'NF==2{v[$1]=$2} END{'"$6"'; exit !ok}' || ok=0
    [ -n "$erg" ] || ok=0
    if [ $ok = 1 ]; then echo "ok     $1: $erg, Verlust ${loss:-?} %, Rundsendungen ${gl:-?} %"; else
        fails=$((fails + 1)); echo "FEHLER $1: $erg, Verlust ${loss:-?} %, Rundsendungen ${gl:-?} %"; cat "$W/s.log"; tail -40 "$W/h.log"; fi
    kill $HP 2>/dev/null || true
    wait $HP 2>/dev/null || true
    HP=""
    $ST iw dev "$SI" disconnect 2>/dev/null || true
    sleep 0.3
}

P=nur-zum-testen
fall "verbinden"                    $P 6 -  ""                       'ok = v["verbunden"]==1 && v["ptk"]==1 && v["gtk"]==1 && v["bad"]==0 && v["fern"]==0 && loss<5 && gl<5'
fall "Gruppenschluessel alle 2 s"   $P 11 - "wpa_group_rekey=2\n"    'ok = v["verbunden"]==1 && v["ptk"]==1 && v["n5"]>=3 && v["gtk"]==v["n5"]+1 && v["bad"]==0 && v["fern"]==0 && loss<5 && gl<5'
fall "Paarschluessel alle 3 s"      $P 11 - "wpa_ptk_rekey=3\n"      'ok = v["verbunden"]==1 && v["ptk"]>=3 && v["bad"]==0 && v["fern"]==0 && loss<10 && gl<10'
fall "falsches Kennwort"            falsch-falsch 8 - ""             'ok = v["verbunden"]==0 && v["ptk"]==0 && v["gtk"]==0 && loss==100 && gl==100'
fall "Antwort auf N1 verloren"      $P 8 m2 ""                       'ok = v["verbunden"]==1 && v["ptk"]==1 && v["fern"]==0'
fall "Antwort auf N3 verloren"      $P 14 m4 ""                      'ok = v["verbunden"]==1'
echo "hostapd: $fails Fehler ($(hostapd -v 2>&1 | head -1))"
[ $fails = 0 ]
