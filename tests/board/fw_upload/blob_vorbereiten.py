#!/usr/bin/env python3
"""Macht aus einer Herstellerdatei die Binaerdatei fuer Schritt B oder C. Kein Download, kein Board-Zugriff.

    python3 blob_vorbereiten.py <43362A2_bin.c oder wifi_nvram_image.h> <Zieldatei>

Quelle und Ziel muessen ausserhalb jedes Git-Repositorys liegen. Beide Pruefsummen muessen stimmen.
Herkunft: SCHRITT_B.md, SCHRITT_C.md und PLAN.md, Abschnitt 2.
"""
import hashlib
import pathlib
import re
import sys


def firmware(raw):
    body = re.search(rb"_bin_data\[\d+\]\s*=\s*\{([^}]*)\}", raw).group(1)
    return bytes(int(x) for x in body.replace(b",", b" ").split())


def nvram(raw):
    """Zeichenketten des Feldes wie ein C-Compiler zusammensetzen, mit dem Nullbyte am Ende (sizeof)."""
    text = raw.decode("ascii")
    mac = re.search(r'#define\s+NVRAM_GENERATED_MAC_ADDRESS\s+("[^"]*")', text).group(1)
    body = text[text.index("wifi_nvram_image[] ="):]
    body = body[:body.index(";")].replace("NVRAM_GENERATED_MAC_ADDRESS", mac)
    return "".join(re.findall(r'"([^"]*)"', body)).replace("\\x00", "\0").encode("ascii") + b"\0"


# SHA-256 der Quelldatei: (Umwandlung, Laenge, SHA-256 des Inhalts)
KNOWN = {
    "68cebdc6b0d2a7a21658ccfd65ec1c8456a4146e98d3814168e6a6b7905d72b6":
        (firmware, 213732, "bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f"),
    "95754f7f29c3210efd98c7e83dbc0fbf17b8ccc2267e7bd70615abce20a80013":
        (nvram, 1066, "e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4"),
}


def outside_git(path):
    path = path.resolve()
    if any((d / ".git").exists() for d in path.parents):
        sys.exit("ABBRUCH: %s liegt in einem Git-Repository" % path.name)
    return path


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, dst = (outside_git(pathlib.Path(a)) for a in sys.argv[1:])
    raw = src.read_bytes()
    known = KNOWN.get(hashlib.sha256(raw).hexdigest())
    if known is None:
        sys.exit("ABBRUCH: Quelldatei hat eine andere Pruefsumme")
    convert, size, sha = known
    data = convert(raw)
    if len(data) != size or hashlib.sha256(data).hexdigest() != sha:
        sys.exit("ABBRUCH: Inhalt hat eine andere Laenge oder Pruefsumme")
    dst.write_bytes(data)
    print("ok: %d Byte, SHA-256 %s" % (size, sha))


main()
