#!/usr/bin/env python3
"""Baut das Abbild des Flash-Bereichs fuer Chip-Firmware und NVRAM (Sektoren 6 und 7, 0x08040000, 256 KB).

    python3 tools/blob_area.py --fw fw.bin [--nvram nvram.bin] --out bereich.bin [--ref-header ref.h]

Aufbau wie firmware/sys/sys_blob.h: 16 Byte Kopf "WBLB", fw_len (LE32), nvram_len (LE32), 0; danach Firmware und NVRAM,
je auf 4 Byte aufgefuellt; Rest 0xFF. Laenge und SHA-256 beider Dateien muessen zu den Soll-Werten passen: aus --ref-header
(Kopfdatei fuer SYS_BLOB_REF_HEADER, erzeugt von tools/nvram_b.py) oder, ohne Angabe, die bekannten Herstellerwerte
(Firmware 213 732 Byte oder 215 312 Byte aus tools/chipfw_from_lib.py, NVRAM 1 066 Byte). Ohne --nvram steht im Kopf
nvram_len 0, dann sucht das Board die Kalibrierdaten in seinem Werksbestand (sys_blob_load). Das Werkzeug schreibt NICHT in den Flash und greift auf keine Hardware zu.
Eingabe- und Ausgabedateien duerfen nicht in einem Git-Repository liegen: Herstellerdateien gehoeren nie ins Repository
(ADR-08 Regel 5).
"""
import argparse
import hashlib
import os
import re
import struct
import sys

AREA = 0x40000
KNOWN = {
    "fw": [(213732, "bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f"),
           (215312, "bf861ab4a3fcae44abe44e78ab93b9f32b9cdb2fce5f720fa8c19cbc537f0174")],
    "nv": (1066, "e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4"),
}


def in_git(path):
    p = os.path.abspath(path)
    d = p if os.path.isdir(p) else os.path.dirname(p)
    while True:
        if os.path.exists(os.path.join(d, ".git")):
            return True
        n = os.path.dirname(d)
        if n == d:
            return False
        d = n


def read_ref(path):
    t = open(path, encoding="ascii").read()

    def num(name):
        m = re.search(r"#define\s+SYS_BLOB_REF_%s\s+(\d+)u" % name, t)
        if not m:
            sys.exit("Kopfdatei ohne " + name)
        return int(m.group(1))

    def hexv(name):
        m = re.search(r"#define\s+SYS_BLOB_REF_%s\s+((?:0x[0-9a-fA-F]{2},?\s*){32})" % name, t)
        if not m:
            sys.exit("Kopfdatei ohne " + name)
        return "".join(x[2:] for x in re.findall(r"0x[0-9a-fA-F]{2}", m.group(1))).lower()

    return {"fw": (num("FW_LEN"), hexv("FW_HASH")), "nv": (num("NV_LEN"), hexv("NV_HASH"))}


def up4(n):
    return (n + 3) & ~3


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--fw", required=True)
    ap.add_argument("--nvram")
    ap.add_argument("--out", required=True)
    ap.add_argument("--ref-header")
    a = ap.parse_args()
    for p in filter(None, (a.fw, a.nvram, a.out)):
        if in_git(p):
            sys.exit("ABBRUCH: liegt in einem Git-Repository: " + p)
    want = read_ref(a.ref_header) if a.ref_header else KNOWN
    fw = open(a.fw, "rb").read()
    nv = open(a.nvram, "rb").read() if a.nvram else b""
    for name, data in (("fw", fw), ("nv", nv)):
        if name == "nv" and not a.nvram:
            continue
        soll = want[name] if isinstance(want[name], list) else [want[name]]
        if (len(data), hashlib.sha256(data).hexdigest()) not in soll:
            sys.exit("ABBRUCH: %s hat andere Laenge oder Pruefsumme als das Soll" % ("Firmware" if name == "fw" else "NVRAM"))
    body = struct.pack("<4sIII", b"WBLB", len(fw), len(nv), 0)
    body += fw + b"\0" * (up4(len(fw)) - len(fw)) + nv + b"\0" * (up4(len(nv)) - len(nv))
    if len(body) > AREA:
        sys.exit("ABBRUCH: passt nicht in %d Byte" % AREA)
    body += b"\xff" * (AREA - len(body))
    with open(a.out, "wb") as f:
        f.write(body)
    print("ok: %s, %d Byte, SHA-256 %s" % (os.path.basename(a.out), len(body), hashlib.sha256(body).hexdigest()))
    print("Hinweis: Schreiben in den Flash ist ein eigener, freizugebender Schritt (nicht Teil dieses Werkzeugs).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
