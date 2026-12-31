#!/usr/bin/env python3
"""Baut den Datensatz der Konfiguration (Aufbau: firmware/app/config/edge_config.c).

  config_record.py <Ziel>              fragt alle Werte ab, Kennwoerter unsichtbar
  config_record.py <Ziel> <Quelle>     liest "name = wert" je Zeile aus einer Datei

Ziel und Quelle muessen ausserhalb jedes Git-Repositorys liegen. Das Ziel ist nur fuer den Besitzer lesbar.
Werte werden nie ausgegeben und nie als Argument angenommen (sie stuenden sonst in der Prozessliste).
Namen: knoten land leistung ssid kennwort broker port benutzer brokerkennwort ip maske gateway dns gassensor multigas modbus mqtt fernneustart fernleistung_mqtt fernleistung_modbus ipv6 mac
ip = dhcp oder eine Adresse. gassensor, multigas, modbus, fernneustart, fernleistung_... und ipv6 = ein oder aus (leer = aus).
mqtt = ein oder aus (leer = ein). Bei mqtt = aus duerfen broker und port fehlen, dann muss modbus = ein sein.
mac = aa:bb:cc:dd:ee:ff (auch mit '-'), leer = Adresse des Chips; mit mac entsteht Fassung 3 (324 Byte), sonst Fassung 2 (316 Byte).
Sonst keine Vorgaben: Was fehlt, fuehrt zum Abbruch.
"""
import getpass
import ipaddress
import os
import re
import struct
import sys
import zlib

NAMES = ["knoten", "land", "leistung", "ssid", "kennwort", "broker", "port", "benutzer", "brokerkennwort", "ip", "maske", "gateway", "dns", "gassensor", "multigas", "modbus", "mqtt", "fernneustart", "fernleistung_mqtt", "fernleistung_modbus", "ipv6", "mac"]
OPTIONAL = {"benutzer", "brokerkennwort", "maske", "gateway", "dns", "gassensor", "multigas", "modbus", "mqtt", "fernneustart", "fernleistung_mqtt", "fernleistung_modbus", "ipv6", "mac"}
SECRET = {"kennwort", "brokerkennwort"}


def stop(msg):
    sys.exit("ABBRUCH: " + msg)


def outside_repo(path):
    d = os.path.dirname(os.path.realpath(path))
    while True:
        if os.path.exists(os.path.join(d, ".git")):
            stop("Pfad liegt in einem Git-Repository")
        up = os.path.dirname(d)
        if up == d:
            return
        d = up


def read_file(path):
    v = {}
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            line = line.rstrip("\r\n")
            if not line.strip() or line.lstrip().startswith("#"):
                continue
            name, sep, val = line.partition("=")
            name = name.strip()
            if not sep or name not in NAMES or name in v:
                stop("Zeile %d nicht verstanden" % n)
            v[name] = val[1:] if val.startswith(" ") else val
    return v


def ask():
    v = {}
    for name in NAMES:
        if name in ("maske", "gateway", "dns") and v["ip"] == "dhcp":
            continue
        prompt = name + (" (leer = ohne)" if name in OPTIONAL else "") + ": "
        v[name] = getpass.getpass(prompt) if name in SECRET else input(prompt)
    return v


def text(v, name, lo, hi, field, ascii_only=True):
    b = v.get(name, "").encode("utf-8")
    if not lo <= len(b) <= hi or 0 in b or (ascii_only and any(c < 32 or c > 126 for c in b)):
        stop(name + " ungueltig")
    return b.ljust(field, b"\0")


def number(v, name, hi):
    s = v.get(name, "")
    if not re.fullmatch(r"[0-9]{1,5}", s) or not 1 <= int(s) <= hi:
        stop(name + " ungueltig")
    return int(s)


def ip4(v, name, needed=True):
    s = v.get(name, "")
    if not s and not needed:
        return ipaddress.IPv4Address(0)
    try:
        return ipaddress.IPv4Address(s)
    except ValueError:
        stop(name + " ungueltig")


def build(v):
    no_broker = v.get("mqtt") == "aus" and not v.get("broker") and not v.get("port")
    for name in NAMES:
        if name not in v and name not in OPTIONAL and not (no_broker and name in ("broker", "port")):
            stop(name + " fehlt")
    if not re.fullmatch(r"[a-z0-9_-]{1,16}", v["knoten"]):
        stop("knoten ungueltig")
    land = v["land"]
    if not re.fullmatch(r"[A-Z]{2}", land) or land == "XX":
        stop("land ungueltig")
    host = v.get("broker", "")
    if no_broker:
        host_is_ip = True                                 # kein Name, also kein DNS noetig
    elif re.fullmatch(r"[0-9.]+", host):
        a = ip4({"broker": host}, "broker")
        host_is_ip = True
        if a.packed[0] in (0, 127) or a.packed[0] >= 224:
            stop("broker ungueltig")
    else:
        host_is_ip = False
        if not re.fullmatch(r"[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?(\.[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?)*", host):
            stop("broker ungueltig")
    if v.get("brokerkennwort") and not v.get("benutzer"):
        stop("brokerkennwort ohne benutzer")
    if v["ip"] == "dhcp":
        if any(v.get(n) for n in ("maske", "gateway", "dns")):
            stop("maske, gateway oder dns passt nicht zu dhcp")
        mode, addr = 1, b"\0" * 16
    else:
        ip, mask, gw, dns = ip4(v, "ip"), ip4(v, "maske"), ip4(v, "gateway", False), ip4(v, "dns", False)
        inv = ~int(mask) & 0xFFFFFFFF
        bad = inv < 3 or inv & (inv + 1) or int(mask) == 0 or ip.packed[0] in (0, 127) or ip.packed[0] >= 224
        bad = bad or int(ip) & inv in (0, inv)
        if int(gw):
            bad = bad or int(gw) & int(mask) != int(ip) & int(mask) or gw == ip or int(gw) & inv in (0, inv)
        if bad or (not host_is_ip and not int(dns)):
            stop("ip, maske, gateway oder dns ungueltig")
        mode, addr = 2, ip.packed + mask.packed + gw.packed + dns.packed
    options = 0                                           # Byte 22: Bit 0 SGP30, 1 Multichannel, 2 Modbus ein, 3 MQTT aus, 4 Fernneustart, 5 und 6 Sendeleistung ueber MQTT und Modbus, 7 IPv6. Byte 23 bleibt 0
    for key, bit in (("gassensor", 1), ("multigas", 2), ("modbus", 4), ("mqtt", 8), ("fernneustart", 16), ("fernleistung_mqtt", 32), ("fernleistung_modbus", 64), ("ipv6", 128)):
        val = v.get(key, "")
        if val not in ("", "ein", "aus"):
            stop(key + " ungueltig")
        if val == ("aus" if key == "mqtt" else "ein"):
            options |= bit
    if options & 12 == 8:
        stop("mqtt und modbus sind beide aus")
    body = land.encode() + bytes([number(v, "leistung", 127), mode]) + struct.pack("<HBB", 0 if no_broker else number(v, "port", 65535), options, 0) + addr
    body += text(v, "ssid", 1, 32, 32, False) + text(v, "kennwort", 8, 63, 64) + text(v, "broker", 0 if no_broker else 1, 63, 64)
    body += text(v, "benutzer", 0, 32, 36) + text(v, "brokerkennwort", 0, 64, 64)
    body += text(v, "knoten", 1, 16, 16)
    mac = v.get("mac", "")
    if mac:
        if not re.fullmatch(r"[0-9A-Fa-f]{2}([:-][0-9A-Fa-f]{2}){5}", mac):
            stop("mac ungueltig")
        mb = bytes(int(x, 16) for x in re.split("[:-]", mac))
        if mb[0] & 1 or not any(mb):
            stop("mac ungueltig")
        body += mb + b"\0\0"                                # Fassung 3: Byte 316 bis 321 MAC, 322 und 323 null
        head = struct.pack("<HHI", 3, 324, 1)
    else:
        head = struct.pack("<HHI", 2, 316, 1)
    rec = b"EDGC" + head + struct.pack("<I", zlib.crc32(head + body)) + body
    assert len(rec) == (324 if mac else 316)
    return rec


def main():
    if len(sys.argv) not in (2, 3) or sys.argv[1].startswith("-"):
        sys.exit(__doc__)
    dst = sys.argv[1]
    outside_repo(dst)
    if len(sys.argv) == 3:
        outside_repo(sys.argv[2])
        v = read_file(sys.argv[2])
    else:
        v = ask()
    rec = build(v)
    fd = os.open(dst, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)      # nichts ueberschreiben
    with os.fdopen(fd, "wb") as f:
        f.write(rec)
    print("Datensatz geschrieben, %d Byte. Nach Gebrauch loeschen." % len(rec))


if __name__ == "__main__":
    main()
