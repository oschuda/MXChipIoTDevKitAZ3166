"""Prueft tools/chipfw_from_lib.py mit einer selbst gebauten Bibliothek (erfundene Daten).

Die echte Bibliothek liegt nicht bei. Mit WICED_LIB=<Pfad zu libwiced_drivers.a> wird auch die echte Entnahme geprueft."""
import os
import pathlib
import runpy
import struct
import subprocess
import sys
import tempfile

TOOL = pathlib.Path(__file__).resolve().parents[2] / "tools" / "chipfw_from_lib.py"
T = runpy.run_path(str(TOOL))
fails = 0


def check(cond, text):
    global fails
    if not cond:
        fails += 1
        print("FAIL " + text)


def fails_with(fn, text):
    try:
        fn()
    except ValueError:
        return
    check(False, text)


def elf(name, data, before=b"\x11" * 12, size=None):
    strtab = b"\0anderes\0" + name.encode() + b"\0"
    sym = struct.pack("<IIIBBH", 0, 0, 0, 0, 0, 0) + struct.pack("<IIIBBH", 1, 0, 12, 1, 0, 1)
    sym += struct.pack("<IIIBBH", 9, len(before), len(data) if size is None else size, 0x11, 0, 1)
    body = before + data
    o1 = 52
    o2 = o1 + len(body)
    o3 = o2 + len(sym)
    sh = [(0,) * 10, (0, 1, 2, 0, o1, len(body), 0, 0, 4, 0), (0, 2, 0, 0, o2, len(sym), 3, 1, 4, 16), (0, 3, 0, 0, o3, len(strtab), 0, 0, 1, 0)]
    head = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack("<HHIIIIIHHHHHH", 1, 40, 1, 0, 0, o3 + len(strtab), 0, 52, 0, 0, 40, 4, 0)
    return head + body + sym + strtab + b"".join(struct.pack("<10I", *s) for s in sh)


def ar(items):
    out, names = b"!<arch>\n", b""
    parts = []
    for n, d in items:
        if len(n) > 15:
            parts.append(("/%d" % len(names), d))
            names += n.encode() + b"/\n"
        else:
            parts.append((n + "/", d))
    for n, d in [("/", b"\0\0\0\0")] + ([("//", names)] if names else []) + parts:
        out += ("%-16s%-12d%-6d%-6d%-8s%-10d`\n" % (n, 0, 0, 0, "644", len(d))).encode() + d + (b"\n" if len(d) & 1 else b"")
    return out


FW = bytes((i * 13 + 5) & 255 for i in range(1001))
good = elf(T["SYMBOL"], FW)
long_name = "ein_sehr_langer_dateiname.o"
check(T["extract"](ar([("a.o", b"xyz"), (long_name, elf("x", b"1")), (T["MEMBER"], good)])) == FW, "Entnahme")
check([n for n, _ in T["members"](ar([(long_name, b"1"), ("b.o", b"22")]))] == [long_name, "b.o"], "lange Namen")
fails_with(lambda: T["extract"](ar([("a.o", good)])), "fehlender Eintrag muss auffallen")
fails_with(lambda: T["extract"](ar([(T["MEMBER"], elf("falsch", FW))])), "fehlendes Symbol muss auffallen")
fails_with(lambda: T["extract"](ar([(T["MEMBER"], elf(T["SYMBOL"], FW, size=len(FW) + 1))])), "Symbol ueber das Abschnittsende hinaus")
fails_with(lambda: T["extract"](ar([(T["MEMBER"], good)])[:-50]), "abgeschnittenes Archiv")
fails_with(lambda: T["extract"](b"PK\3\4" + b"\0" * 100), "kein Archiv")
with tempfile.TemporaryDirectory() as d:
    lib, out = pathlib.Path(d) / "x.a", pathlib.Path(d) / "fw.bin"
    lib.write_bytes(ar([(T["MEMBER"], good)]))
    r = subprocess.run([sys.executable, "-I", str(TOOL), str(lib), "--out", str(out)], capture_output=True, text=True)
    check(r.returncode != 0 and "ABBRUCH" in r.stderr and not out.exists(), "fremde Bibliothek wird abgelehnt, keine Ausgabe")
    r = subprocess.run([sys.executable, "-I", str(TOOL), "--out", str(out)], capture_output=True, text=True)
    check(r.returncode != 0 and not out.exists(), "ohne Bibliothek keine Ausgabe")
    real = os.environ.get("WICED_LIB")
    if real:
        r = subprocess.run([sys.executable, "-I", str(TOOL), real, "--out", str(out)], capture_output=True, text=True)
        check(r.returncode == 0 and T["matches"](out.read_bytes(), T["FW"]), "Entnahme aus der echten Bibliothek")
        out.unlink(missing_ok=True)
    else:
        print("echte Bibliothek: uebersprungen (WICED_LIB nicht gesetzt)")
    (pathlib.Path(d) / ".git").mkdir()
    r = subprocess.run([sys.executable, "-I", str(TOOL), str(lib), "--out", str(out)], capture_output=True, text=True)
    check(r.returncode != 0 and "Git-Repository" in r.stderr and not out.exists(), "keine Ausgabe in ein Git-Repository")
print("test_chipfw_from_lib: %d Fehler" % fails)
sys.exit(1 if fails else 0)
