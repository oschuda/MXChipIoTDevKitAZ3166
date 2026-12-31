"""Erzeugt firmware/drivers/oled/oled_font.inc aus der gezeichneten Vorlage oled_font.art.

    python tools/oled_font.py            Tabelle schreiben
    python tools/oled_font.py --pruefen  nur vergleichen, Rueckgabe 1 bei Abweichung
"""
import pathlib
import sys

D = pathlib.Path(__file__).resolve().parent.parent / "firmware" / "drivers" / "oled"


def read(text):
    """Vorlage -> Liste (Zeichen, 5 Spaltenbytes), Bit 0 oben."""
    lines, out = text.splitlines(), []
    for i, line in enumerate(lines):
        if not line.startswith("= "):
            continue
        names = [" " if n == "SPACE" else n for n in line[2:].split(" ")]
        rows = [r.split(" ") for r in lines[i + 1:i + 9]]
        for r in rows:
            if len(r) != len(names) or any(len(c) != 5 or set(c) - {".", "#"} for c in r):
                raise SystemExit("Vorlage fehlerhaft im Block '%s': %s" % (line, r))
        for k, n in enumerate(names):
            out.append((n, [sum(1 << y for y in range(8) if rows[y][k][x] == "#") for x in range(5)]))
    if [n for n, _ in out] != [chr(c) for c in range(32, 127)]:
        raise SystemExit("Vorlage unvollstaendig oder in falscher Reihenfolge")
    if len({tuple(c) for _, c in out}) != 95:
        raise SystemExit("Zwei Zeichen sehen gleich aus")
    return out


def table(glyphs):
    s = "/* Erzeugt von tools/oled_font.py aus oled_font.art, nicht von Hand aendern. 5 Spalten je Zeichen, Bit 0 oben. */\n"
    for n, c in glyphs:
        s += "    { %s }, /* %s */\n" % (", ".join("0x%02X" % b for b in c), {" ": "Leer", "\\": "Rueckstrich", "*": "Stern", "/": "Schraegstrich"}.get(n, n))
    return s


if __name__ == "__main__":
    new = table(read((D / "oled_font.art").read_text(encoding="ascii")))
    if "--pruefen" in sys.argv[1:]:
        same = (D / "oled_font.inc").read_text(encoding="ascii") == new
        print("Schrifttabelle", "aktuell" if same else "VERALTET")
        sys.exit(0 if same else 1)
    (D / "oled_font.inc").write_bytes(new.encode("ascii"))
