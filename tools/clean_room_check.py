#!/usr/bin/env python3
"""Textvergleich: eigener Treiber gegen Referenzquellen (Clean-Room-Nachweis, ADR-08 Regel 4).

Aufruf:
    python3 tools/clean_room_check.py --own firmware/drivers/bcm43362 \
        --ref nuttx=/pfad/nuttx --ref linux=/pfad/linux --ref whd=/pfad/whd [--json ergebnis.json]

Die Referenzquellen liegen AUSSERHALB des Repositorys (nur lesen). Das Werkzeug aendert nichts.

Verfahren (nur Python-Standardbibliothek):
  1. Kommentare entfernen, Quelltext in Token zerlegen (Namen, Zahlen, Zeichenketten, Satzzeichen).
  2. Zwei Vergleiche, jeweils mit gleitenden Token-Fenstern (Shingles):
       exakt      Fenster von 10 Token, Namen und Zahlen unveraendert, mit Praeprozessorzeilen
       normiert   Fenster von 16 Token, alle Namen = ID, alle Zahlen = NUM (findet umbenannte Kopien),
                  OHNE Praeprozessorzeilen (Folgen von #define waeren sonst trivial gleich) und ohne
                  Fenster mit weniger als 7 verschiedenen Token (Aufzaehlungen wie "uint32_t a; uint32_t b;")
  3. Je eigener Datei: Anteil der Fenster, die in irgendeiner Referenz vorkommen, und die
     laengste zusammenhaengende Uebereinstimmung (in Token) mit Fundstelle.
Ein Treffer ist kein Beleg fuer Kopie: Registerwerte, Strukturen mit festem Aufbau und Bedienvorgaben des
Chips sind Fakten und erscheinen zwangslaeufig gleich. Die Auswertung steht in
docs/compliance/bcm43362-clean-room.md.
"""
import argparse
import json
import os
import re
import sys

EXT = (".c", ".h", ".s")
N_EXACT, N_NORM = 10, 16
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_][A-Za-z_0-9]*|0[xX][0-9A-Fa-f]+[uUlL]*|\d+[uUlL]*|->|<<|>>|<=|>=|==|!=|&&|\|\||\+\+|--|[^\s]')
IDENT = re.compile(r"[A-Za-z_]")
NUM = re.compile(r"\d")
KEYWORDS = set("""if else for while do switch case default break continue return goto sizeof static const volatile
struct union enum typedef extern void char short int long unsigned signed float double inline""".split())


def strip_comments(text):
    out, i, n, line = [], 0, len(text), 1
    res = []  # (zeichen, zeile)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            line += text.count("\n", i, j)
            res.append((" ", line))
            i = j
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            j = text.find("\n", i)
            j = n if j < 0 else j
            i = j
            continue
        if c == '"' or c == "'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            seg = text[i:j + 1]
            for ch in seg:
                res.append((ch, line))
            line += seg.count("\n")
            i = j + 1
            continue
        res.append((c, line))
        if c == "\n":
            line += 1
        i += 1
    return res


def tokens(path):
    with open(path, encoding="utf-8", errors="replace", newline="") as f:
        text = f.read().replace("\r\n", "\n")
    chars = strip_comments(text)
    flat = "".join(c for c, _ in chars)
    lines = [ln for _, ln in chars]
    # Zeilen des Praeprozessors (mit Fortsetzungszeilen) merken
    pp, cont = set(), False
    for no, ln in enumerate(flat.split("\n"), 1):
        st = ln.lstrip()
        if cont or st.startswith("#"):
            pp.add(no)
            cont = ln.rstrip().endswith("\\")
        else:
            cont = False
    out = []
    for m in TOKEN.finditer(flat):
        t = m.group(0)
        out.append((t, lines[m.start()], (lines[m.start()] in pp)))
    return out


def norm(t):
    if t[0] in ('"', "'"):
        return "STR"
    if IDENT.match(t) and t not in KEYWORDS:
        return "ID"
    if NUM.match(t):
        return "NUM"
    return t


MIN_DISTINCT = 7   # normierte Fenster mit weniger verschiedenen Token sind Aufzaehlungen (uint32_t ID; ...), kein Ablauf


def shingles(seq, n, low=0):
    """Hashes aller Fenster. Mit low > 0: Fenster mit weniger als low verschiedenen Token liefern None."""
    out = []
    for i in range(len(seq) - n + 1):
        w = tuple(seq[i:i + n])
        out.append(hash(w) if (low == 0 or len(set(w)) >= low) else None)
    return out


def files(root):
    for d, _, fs in os.walk(root):
        for f in sorted(fs):
            if f.lower().endswith(EXT):
                yield os.path.join(d, f)


def build_index(refs):
    """refs: {name: pfad}. Liefert {art: {hash: (name, datei, zeile)}} (erste Fundstelle)."""
    idx = {"exakt": {}, "normiert": {}}
    count = {}
    for name, root in refs.items():
        count[name] = 0
        for p in files(root):
            tk = tokens(p)
            count[name] += 1
            rel = os.path.relpath(p, root).replace("\\", "/")
            exact = [t for t, _, _ in tk]
            code = [x for x in tk if not x[2]]          # ohne Praeprozessorzeilen
            nrm = [norm(t) for t, _, _ in code]
            for art, seq, n, src, low in (("exakt", exact, N_EXACT, tk, 0), ("normiert", nrm, N_NORM, code, MIN_DISTINCT)):
                for i, h in enumerate(shingles(seq, n, low)):
                    if h is not None:
                        idx[art].setdefault(h, (name, rel, src[i][1]))
    return idx, count


def analyse(own_files, idx):
    result = []
    for p in own_files:
        tk = tokens(p)
        exact = [t for t, _, _ in tk]
        code = [x for x in tk if not x[2]]
        nrm = [norm(t) for t, _, _ in code]
        row = {"datei": os.path.basename(p), "token": len(tk), "token_ohne_praeprozessor": len(code)}
        for art, seq, n, src, low in (("exakt", exact, N_EXACT, tk, 0), ("normiert", nrm, N_NORM, code, MIN_DISTINCT)):
            sh = shingles(seq, n, low)
            hit = [(h is not None and h in idx[art]) for h in sh]
            sh = [h for h in sh]
            row[art + "_fenster"] = sum(1 for h in sh if h is not None)
            row[art + "_treffer"] = sum(hit)
            # laengste zusammenhaengende Uebereinstimmung
            best, cur, start, bstart = 0, 0, 0, 0
            for i, h in enumerate(hit):
                if h:
                    if cur == 0:
                        start = i
                    cur += 1
                    if cur > best:
                        best, bstart = cur, start
                else:
                    cur = 0
            row[art + "_laengste"] = (best + n - 1) if best else 0
            if best:
                ref = idx[art][sh[bstart]]
                row[art + "_laengste_stelle"] = {"eigen_zeile": src[bstart][1],
                                                 "eigen_zeile_ende": src[min(bstart + best + n - 2, len(src) - 1)][1],
                                                 "referenz": ref[0], "datei": ref[1], "zeile": ref[2]}
        result.append(row)
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--own", required=True, help="Ordner mit dem eigenen Treiber")
    ap.add_argument("--ref", action="append", required=True, metavar="NAME=ORDNER")
    ap.add_argument("--json", help="Ergebnis zusaetzlich als JSON schreiben")
    a = ap.parse_args()
    refs = {}
    for r in a.ref:
        if "=" not in r:
            sys.exit("--ref erwartet NAME=ORDNER")
        k, v = r.split("=", 1)
        if not os.path.isdir(v):
            sys.exit("Ordner fehlt: " + v)
        refs[k] = v
    # Referenzen duerfen nicht im eigenen Baum liegen
    own_abs = os.path.abspath(a.own)
    for v in refs.values():
        if os.path.abspath(v).startswith(own_abs + os.sep):
            sys.exit("ABBRUCH: Referenz liegt im eigenen Treiberordner")
    idx, count = build_index(refs)
    own = list(files(a.own))
    res = analyse(own, idx)
    print("Referenzen:", ", ".join("%s (%d Dateien)" % (k, v) for k, v in count.items()))
    print("Fenster: exakt %d Token, normiert %d Token (Namen=ID, Zahlen=NUM, ohne #-Zeilen)\n" % (N_EXACT, N_NORM))
    print("%-14s %7s | %-24s | %-30s" % ("Datei", "Token", "exakt: Treffer / laengste", "normiert: Treffer / laengste"))
    for r in res:
        def cell(art):
            f = r[art + "_fenster"]
            t = r[art + "_treffer"]
            pct = (100.0 * t / f) if f else 0.0
            return "%5.1f %% (%d)  %3d Tok" % (pct, t, r[art + "_laengste"])
        print("%-14s %7d | %-24s | %-30s" % (r["datei"], r["token"], cell("exakt"), cell("normiert")))
    for r in res:
        for art in ("exakt", "normiert"):
            s = r.get(art + "_laengste_stelle")
            if s:
                print("%s %s: laengste Stelle %d Token, eigene Zeilen %d-%d, %s %s:%d" % (
                    r["datei"], art, r[art + "_laengste"], s["eigen_zeile"], s["eigen_zeile_ende"],
                    s["referenz"], s["datei"], s["zeile"]))
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump({"referenzen": count, "ergebnis": res}, f, indent=1, ensure_ascii=False)
    return 0


if __name__ == "__main__":
    sys.exit(main())
