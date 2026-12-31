#!/usr/bin/env python3
"""Sammelt auf dem Baurechner die Nachweise fuer di01_sbom.py aus einem fertigen Bau.

Aufruf:  python3 -I di01_nachweise.py <Bauordner mit phase2.elf und firmware.map> <phase2.bin> > nachweise.json
Liest nur. Nur Standardbibliothek, dazu arm-none-eabi-size und dpkg.
"""
import collections
import hashlib
import json
import pathlib
import platform
import re
import subprocess
import sys

B, BIN = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
FLASH = (".isr_vector", ".text", ".rodata", ".ARM", ".init_array", ".fini_array", ".data")
RAM = (".data", ".bss")


def run(*a):
    return subprocess.run(a, capture_output=True, text=True, check=True).stdout


def sha(p):
    return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()


def norm(p):
    m = re.match(r"(.+?)(\([^()]*\))?$", p)
    f, member = m.group(1), m.group(2) or ""
    return (str(pathlib.Path(f).resolve()) if f.startswith("/") else re.sub(r"^\S*phase2\.elf\.dir/", "firmware/", f)) + member


text = (B / "firmware.map").read_text()
text = re.sub(r"\n( \S+)\n\s+(0x)", r"\n\1 \2", text[text.index("Linker script and memory map"):])   # umbrochene Zeilen
contrib = collections.defaultdict(lambda: collections.defaultdict(int))
libs, out, parts = [], None, collections.defaultdict(list)
for line in text.splitlines():
    if line.startswith("LOAD /"):
        p = str(pathlib.Path(line[5:].strip()).resolve())
        if p not in libs:
            libs.append(p)
    m = re.match(r"^(\.[\w.]+)", line)
    if m:
        out = m.group(1)
    elif line[:1] not in (" ", ""):
        out = None
    m = re.match(r"^ (\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)(?:\s+(\S.*))?$", line)
    if m and out in FLASH + RAM and int(m.group(3), 16) and int(m.group(2), 16):
        a = int(m.group(2), 16)
        who = "*fill*" if m.group(1) == "*fill*" or not m.group(4) else "*strings*" if ".str1." in m.group(1) else norm(m.group(4))
        parts[out].append((a, a + int(m.group(3), 16), who))
# Zusammengelegte Texte (.str1.*) nennt die Map je Datei in voller Groesse, auch wenn sie anderswo liegen. Deshalb nach Adressen
# zaehlen: Ein Eintrag reicht hoechstens bis zum naechsten und bis zum Ende des Abschnitts, jedes Byte zaehlt einmal.
rows = {l.split()[0]: l.split()[1:3] for l in run("arm-none-eabi-size", "-A", str(B / "phase2.elf")).splitlines() if l.startswith(".")}
sizes = {k: int(v[0]) for k, v in rows.items()}
for s, ps in parts.items():
    ps.sort(key=lambda x: (x[0], x[2] == "*strings*"))
    stop = int(rows[s][1]) + sizes[s]
    late = [p for p in ps if p[0] >= stop]                             # mit -Os stehen dort nur Texte, die anderswo zusammengelegt sind
    assert all(who == "*strings*" for _, _, who in late), (s, late)
    ps = [p for p in ps if p[0] < stop]
    ends = sorted({a for a, _, _ in ps} | {stop})
    done = set()
    for a, e, who in ps:
        nxt = next(x for x in ends if x > a)
        n = (nxt if who == "*strings*" else min(e, nxt)) - a          # der Vorrat fuellt den Platz bis zum naechsten Eintrag
        if a not in done and n > 0:
            contrib[s][who] += n
            done.add(a)
for s in FLASH + RAM:                       # Reste (Ausrichtung, Stapelreserve) sichtbar machen statt zu verstecken
    rest = sizes.get(s, 0) - sum(contrib[s].values())
    assert rest >= 0, (s, rest)
    if rest:
        contrib[s]["*linker*"] += rest
pk = {}
for p in ("cmake", "ninja-build", "python3", "gcc-arm-none-eabi", "binutils-arm-none-eabi", "libnewlib-arm-none-eabi", "gcc", "g++", "coreutils"):
    r = subprocess.run(["dpkg-query", "-W", "-f=${Version}|${Architecture}", p], capture_output=True, text=True)
    if r.returncode == 0:
        pk[p] = r.stdout.split("|")
osr = dict(l.split("=", 1) for l in open("/etc/os-release", encoding="utf-8").read().splitlines() if "=" in l)
elf = B / "phase2.elf"
json.dump({
    "bin": {"sha256": sha(BIN), "bytes": BIN.stat().st_size}, "elf": {"sha256": sha(elf), "bytes": elf.stat().st_size}, "map": {"sha256": sha(B / "firmware.map")},
    "version": re.search(rb"EDGENODE-FW/([0-9A-Za-z.\-]+)", BIN.read_bytes()).group(1).decode(),
    "sections": {s: sizes.get(s, 0) for s in dict.fromkeys(FLASH + RAM)}, "contrib": {k: dict(sorted(v.items())) for k, v in contrib.items()},
    "objects": sorted(l.split("phase2.elf.dir/")[1].split(".obj")[0] for l in text.splitlines() if l.startswith("LOAD ") and "phase2.elf.dir/" in l),
    "libs": [{"path": p, "sha256": sha(p)} for p in libs],
    "packages": pk, "os": osr["PRETTY_NAME"].strip('"'), "os-id": osr["ID"] + "-" + osr["VERSION_ID"].strip('"'), "machine": platform.machine(),
    "gcc": run("arm-none-eabi-gcc", "--version").splitlines()[0],
}, sys.stdout, indent=1, sort_keys=True)
