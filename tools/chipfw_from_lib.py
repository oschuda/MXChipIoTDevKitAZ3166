#!/usr/bin/env python3
"""Entnimmt die Chip-Firmware des BCM43362 aus der unveraenderten Bibliothek libwiced_drivers.a von Mbed OS 6.17.0.

    python3 tools/chipfw_from_lib.py --out ../fw.bin

Quelle: github.com/ARMmbed/mbed-os, Marke mbed-os-6.17.0,
connectivity/drivers/wifi/TARGET_WICED/TOOLCHAIN_GCC_ARM/TARGET_WIO_EMW3166 (Permissive Binary License 1.0).
Die Bibliothek liegt mit ihrer Lizenz unveraendert in firmware/third_party/mbed-wiced (nicht MIT, siehe NOTICE.md dort).
Bibliothek und Ergebnis werden gegen feste SHA-256-Werte geprueft. Das Ergebnis darf nicht in einem Git-Repository liegen.
Die Kalibrierdaten derselben Bibliothek (Broadcom-Referenzboard WCD4) passen nicht zum EMW3166 und werden nicht entnommen.
"""
import argparse
import hashlib
import os
import struct
import sys

LIB = (3071406, "aad283f694c5e6d120ff7f1f9b6842f93f091912736b19a1a855ef5ef790965c")
FW = (215312, "bf861ab4a3fcae44abe44e78ab93b9f32b9cdb2fce5f720fa8c19cbc537f0174")
LIB_PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                        "firmware", "third_party", "mbed-wiced", "libwiced_drivers.a")
MEMBER, SYMBOL = "43362A2.o", "wifi_firmware_image_data"


def in_git(path):
    d = os.path.dirname(os.path.abspath(path))
    while True:
        if os.path.exists(os.path.join(d, ".git")):
            return True
        n = os.path.dirname(d)
        if n == d:
            return False
        d = n


def matches(data, want):
    return (len(data), hashlib.sha256(data).hexdigest()) == want


def members(ar):
    """Name und Inhalt jedes Eintrags eines ar-Archivs (GNU-Format)."""
    if ar[:8] != b"!<arch>\n":
        raise ValueError("kein ar-Archiv")
    pos, names = 8, b""
    while pos + 60 <= len(ar):
        head = ar[pos:pos + 60]
        if head[58:] != b"`\n":
            raise ValueError("beschaedigter Eintrag im Archiv")
        name, size = head[:16].decode("latin-1").rstrip(), int(head[48:58])
        data = ar[pos + 60:pos + 60 + size]
        if len(data) != size:
            raise ValueError("Archiv ist abgeschnitten")
        pos += 60 + size + (size & 1)
        if name == "//":
            names = data
        elif name[:1] == "/" and name[1:].isdigit():
            o = int(name[1:])
            yield names[o:names.index(b"/", o)].decode("latin-1"), data
        elif name not in ("/", "/SYM64/"):
            yield name.rstrip("/"), data


def symbol(elf, want):
    """Inhalt eines Datensymbols aus einer ELF32-Objektdatei (little endian)."""
    if elf[:6] != b"\x7fELF\x01\x01":
        raise ValueError("keine ELF32-Datei")
    shoff, = struct.unpack_from("<I", elf, 32)
    esize, num = struct.unpack_from("<HH", elf, 46)
    sec = [struct.unpack_from("<10I", elf, shoff + i * esize) for i in range(num)]
    for s in sec:
        if s[1] != 2:                                   # SHT_SYMTAB
            continue
        names = elf[sec[s[6]][4]:sec[s[6]][4] + sec[s[6]][5]]
        for o in range(s[4], s[4] + s[5], 16):
            n, value, size, _, _, idx = struct.unpack_from("<IIIBBH", elf, o)
            if names[n:names.index(b"\0", n)].decode("latin-1") != want or not 0 < idx < num:
                continue
            if sec[idx][1] != 1 or value + size > sec[idx][5]:   # nur SHT_PROGBITS, nur innerhalb des Abschnitts
                raise ValueError("Symbol ohne Inhalt")
            return elf[sec[idx][4] + value:sec[idx][4] + value + size]
    raise ValueError("Symbol %s fehlt" % want)


def extract(lib):
    for name, data in members(lib):
        if name == MEMBER:
            return symbol(data, SYMBOL)
    raise ValueError("Eintrag %s fehlt" % MEMBER)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("lib", nargs="?", default=LIB_PATH, help="Vorgabe: Datei aus firmware/third_party/mbed-wiced")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    if in_git(a.out):
        sys.exit("ABBRUCH: Ausgabe liegt in einem Git-Repository: " + a.out)
    with open(a.lib, "rb") as f:
        lib = f.read()
    if not matches(lib, LIB):
        sys.exit("ABBRUCH: Bibliothek hat andere Laenge oder Pruefsumme als die aus Mbed OS 6.17.0")
    fw = extract(lib)
    if not matches(fw, FW):
        sys.exit("ABBRUCH: entnommene Firmware hat andere Laenge oder Pruefsumme als das Soll")
    with open(a.out, "wb") as f:
        f.write(fw)
    print("ok: %s, %d Byte, SHA-256 %s" % (os.path.basename(a.out), len(fw), FW[1]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
