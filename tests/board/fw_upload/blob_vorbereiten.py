#!/usr/bin/env python3
"""Macht aus 43362A2_bin.c die Binaerdatei fuer Schritt B. Kein Download, kein Board-Zugriff.

    python3 blob_vorbereiten.py <43362A2_bin.c> <Zieldatei>

Quelle und Ziel muessen ausserhalb jedes Git-Repositorys liegen. Beide Pruefsummen muessen stimmen.
Herkunft: eclipse-threadx/iot-devkit, Commit 4d8a667098adaad5eaf88cc7603cc1b8226e602d, MXChip/AZ3166/lib/wiced_sdk/.
"""
import hashlib
import pathlib
import re
import sys

SIZE = 213732
SHA_C = "68cebdc6b0d2a7a21658ccfd65ec1c8456a4146e98d3814168e6a6b7905d72b6"
SHA_BIN = "bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f"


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
    if hashlib.sha256(raw).hexdigest() != SHA_C:
        sys.exit("ABBRUCH: Quelldatei hat eine andere Pruefsumme")
    body = re.search(rb"\[%d\]\s*=\s*\{([^}]*)\}" % SIZE, raw)
    if body is None:
        sys.exit("ABBRUCH: Feld mit %d Byte nicht gefunden" % SIZE)
    data = bytes(int(x) for x in body.group(1).replace(b",", b" ").split())
    if len(data) != SIZE or hashlib.sha256(data).hexdigest() != SHA_BIN:
        sys.exit("ABBRUCH: Feldinhalt hat eine andere Laenge oder Pruefsumme")
    dst.write_bytes(data)
    print("ok: %d Byte, SHA-256 %s" % (len(data), SHA_BIN))


main()
