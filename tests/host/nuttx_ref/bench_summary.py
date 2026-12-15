#!/usr/bin/env python3
"""Fasst mehrere CSV-Laeufe von bench_main.c zusammen: Median der Laufmediane, Streuung, Verhaeltnis."""
import statistics as st
import sys

GLEICH, PRUEFEN = 1.10, 1.50      # vor dem ersten Lauf festgelegt, siehe README
rows, order = {}, []
for path in sys.argv[1:]:
    for line in open(path, encoding="utf-8"):
        g, name, who, nbytes, *v = line.strip().split(";")
        key = (g, name)
        if key not in rows:
            rows[key] = {"b": int(nbytes), "eigen": [], "nuttx": []}
            order.append(key)
        # v: angenommen, Soll, Erstlauf, Median, min, max, Vorgaenge, Dauer ms, kuerzeste Reihe ms
        rows[key][who].append([float(x) for x in v])

P = ("eigen", "nuttx")
zahl = lambda x: f"{x:,.0f}".replace(",", " ")


def med(r, w, i):
    return st.median(x[i] for x in r[w])


print("| Bereich | Last | eigen ns | NuttX ns | eigen/NuttX | eigen Vorg./s | NuttX Vorg./s | eigen MB/s | NuttX MB/s | Urteil |")
print("|---|---|---|---|---|---|---|---|---|---|")
for g, name in order:
    r = rows[g, name]
    a, b = med(r, "eigen", 3), med(r, "nuttx", 3)
    f = max(a / b, b / a)
    urteil = "gleich" if f < GLEICH else ("auffaellig" if f < PRUEFEN else "begruenden")
    mb = ["–" if g == "Fehler" else f"{r['b'] * 1e3 / x:.0f}" for x in (a, b)]
    print(f"| {g} | {name} | {a:.0f} | {b:.0f} | {a / b:.2f} | {zahl(1e9 / a)} | {zahl(1e9 / b)} | {mb[0]} | {mb[1]} | {urteil} |")

print("\nGuete der Messung (Werte eigen / NuttX)\n")
print("| Bereich | Last | angenommen | Soll | Vorgaenge gesamt | Dauer gesamt ms | kuerzeste Reihe ms | Erstlauf ns | groesste Abweichung eines Laufs |")
print("|---|---|---|---|---|---|---|---|---|")
for g, name in order:
    r = rows[g, name]
    paar = lambda fn: " / ".join(fn(w) for w in P)
    print(f"| {g} | {name} | {paar(lambda w: zahl(r[w][0][0]))} | {paar(lambda w: zahl(r[w][0][1]))} "
          f"| {paar(lambda w: zahl(sum(x[6] for x in r[w])))} | {paar(lambda w: zahl(sum(x[7] for x in r[w])))} "
          f"| {paar(lambda w: f'{min(x[8] for x in r[w]):.0f}')} | {paar(lambda w: zahl(med(r, w, 2)))} "
          f"| {paar(lambda w: f'{max(abs(x[3] / med(r, w, 3) - 1) for x in r[w]) * 100:.1f} %')} |")
