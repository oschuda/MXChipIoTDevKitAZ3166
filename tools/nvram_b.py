#!/usr/bin/env python3
"""NVRAM Variante B: eigener NVRAM-Stand fuer den BCM43362 aus einer Parameterdatei (ADR-08 E4).

    python3 tools/nvram_b.py check docs/compliance/nvram-b.params
    python3 tools/nvram_b.py build docs/compliance/nvram-b.params --out nvram.bin --ref-header ref.h [--fw-file fw.bin]

Die Parameterdatei ist in Bloecke gegliedert. Jeder Block muss seine Herkunft und den HF-Pruefpunkt belegen,
sonst weigert sich `build`. Das Werkzeug erfindet keine Werte. Solange irgendwo OFFEN steht, gibt es keinen
verwendbaren NVRAM (Exit-Code 1).

Format (Zeilen, '#' beginnt einen Kommentar):
    [block <name>]
    quelle_art    = board-doku | messung | spezifikation      Pflicht je Block
    quelle        = <Fundstelle, nicht OFFEN>                 Pflicht je Block
    begruendung   = <Text>                                    Pflicht je Block
    hf_pruefpunkt = <Text, was zu pruefen ist>                Pflicht je Block
    hf_geprueft   = ja <JJJJ-MM-TT> <Name>                    Pflicht je Block
    <schluessel>  = <wert>                                    beliebig viele, Wert nicht OFFEN

Ausgabe von `build`: NVRAM-Abbild (je Schluessel "key=value" mit Nullbyte, am Ende ein weiteres Nullbyte, wie die
Treiber es erwarten) und eine Kopfdatei mit Laenge und SHA-256 fuer firmware/sys/sys_blob.h (SYS_BLOB_REF_HEADER).
Die Kopfdatei enthaelt auch Laenge und SHA-256 der Chip-Firmware: aus --fw-file (lokale Datei, nur Hash und Laenge
werden benutzt) oder, ohne Angabe, die bekannten Werte der Herstellerdatei (nur Pruefsumme, nicht die Datei).
Eingaben duerfen nicht in einem Git-Repository liegen, Ausgaben auch nicht.
"""
import argparse
import hashlib
import os
import re
import sys

OPEN = "OFFEN"
SOURCE_KINDS = ("board-doku", "messung", "spezifikation")
META = ("quelle_art", "quelle", "begruendung", "hf_pruefpunkt", "hf_geprueft")
KNOWN_FW_LEN = 213732
KNOWN_FW_HASH = "bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f"
KEY_RE = re.compile(r"^[A-Za-z0-9_.]+$")
VAL_RE = re.compile(r"^[ -~]*$")          # druckbares ASCII, kein '=' ist Pflicht nur im Schluessel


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


def parse(path):
    blocks, cur = [], None
    with open(path, encoding="utf-8") as f:
        for no, raw in enumerate(f, 1):
            line = raw.split("#", 1)[0].strip() if not raw.lstrip().startswith("#") else ""
            if not line:
                continue
            m = re.match(r"^\[block\s+([A-Za-z0-9_-]+)\]$", line)
            if m:
                cur = {"name": m.group(1), "meta": {}, "keys": [], "line": no}
                blocks.append(cur)
                continue
            if cur is None or "=" not in line:
                raise ValueError("Zeile %d: unerwartet: %r" % (no, raw.strip()))
            k, v = [x.strip() for x in line.split("=", 1)]
            if k in META:
                cur["meta"][k] = v
            else:
                cur["keys"].append((k, v, no))
    return blocks


def problems(blocks):
    """Liste aller Maengel. Leer = der Stand ist vollstaendig belegt."""
    out, seen = [], set()
    if not blocks:
        out.append("keine Bloecke")
    for b in blocks:
        n, m = b["name"], b["meta"]
        for k in META:
            if k not in m or m[k] == "" or m[k].upper() == OPEN:
                out.append("[%s] %s ist OFFEN" % (n, k))
        if m.get("quelle_art", OPEN) != OPEN and m.get("quelle_art") not in SOURCE_KINDS:
            out.append("[%s] quelle_art muss %s sein" % (n, " | ".join(SOURCE_KINDS)))
        if m.get("hf_geprueft", OPEN).upper() != OPEN and not re.match(r"^ja \d{4}-\d{2}-\d{2} \S+", m.get("hf_geprueft", "")):
            out.append("[%s] hf_geprueft muss 'ja JJJJ-MM-TT Name' lauten" % n)
        if not b["keys"]:
            out.append("[%s] enthaelt keinen Schluessel" % n)
        for k, v, no in b["keys"]:
            if not KEY_RE.match(k):
                out.append("[%s] Schluessel %r ungueltig (Zeile %d)" % (n, k, no))
            if k in seen:
                out.append("[%s] Schluessel %s doppelt (Zeile %d)" % (n, k, no))
            seen.add(k)
            if v == "" or v.upper() == OPEN:
                out.append("[%s] %s ist OFFEN" % (n, k))
            elif not VAL_RE.match(v):
                out.append("[%s] Wert von %s hat unzulaessige Zeichen (Zeile %d)" % (n, k, no))
    return out


def image(blocks):
    parts = []
    for b in blocks:
        for k, v, _ in b["keys"]:
            parts.append(("%s=%s" % (k, v)).encode("ascii") + b"\0")
    return b"".join(parts) + b"\0"


def c_bytes(h):
    return ",".join("0x%02x" % x for x in bytes.fromhex(h))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=("check", "build"))
    ap.add_argument("params")
    ap.add_argument("--out")
    ap.add_argument("--ref-header")
    ap.add_argument("--fw-file")
    a = ap.parse_args()
    blocks = parse(a.params)
    pr = problems(blocks)
    nkeys = sum(len(b["keys"]) for b in blocks)
    print("%d Bloecke, %d Schluessel, %d offene oder fehlerhafte Punkte" % (len(blocks), nkeys, len(pr)))
    for p in pr[:200]:
        print("  - " + p)
    if a.cmd == "check":
        return 1 if pr else 0
    if pr:
        print("ABBRUCH: kein verwendbarer NVRAM, solange Punkte offen sind.")
        return 1
    if not (a.out and a.ref_header):
        sys.exit("build braucht --out und --ref-header")
    for p in (a.out, a.ref_header):
        if in_git(p):
            sys.exit("ABBRUCH: Ausgabe liegt in einem Git-Repository: " + p)
    nv = image(blocks)
    fw_len, fw_hash = KNOWN_FW_LEN, KNOWN_FW_HASH
    if a.fw_file:
        if in_git(a.fw_file):
            sys.exit("ABBRUCH: --fw-file liegt in einem Git-Repository")
        data = open(a.fw_file, "rb").read()
        fw_len, fw_hash = len(data), hashlib.sha256(data).hexdigest()
    nv_hash = hashlib.sha256(nv).hexdigest()
    with open(a.out, "wb") as f:
        f.write(nv)
    with open(a.ref_header, "w", encoding="ascii", newline="\n") as f:
        f.write("/* Erzeugt von tools/nvram_b.py. Nur Laengen und Pruefsummen, keine Dateiinhalte. */\n")
        f.write("#define SYS_BLOB_REF_FW_LEN  %du\n" % fw_len)
        f.write("#define SYS_BLOB_REF_NV_LEN  %du\n" % len(nv))
        f.write("#define SYS_BLOB_REF_FW_HASH %s\n" % c_bytes(fw_hash))
        f.write("#define SYS_BLOB_REF_NV_HASH %s\n" % c_bytes(nv_hash))
    print("ok: NVRAM %d Byte, SHA-256 %s; Firmware (Soll) %d Byte, SHA-256 %s" % (len(nv), nv_hash, fw_len, fw_hash))
    return 0


if __name__ == "__main__":
    sys.exit(main())
