# Lizenznachweis der Laufzeitteile im Abbild (`newlib`, GCC-Startobjekte)

**Stand:** 2026-12-17 · **Gegenstand:** `phase2.elf` mit `EDGE_NET_PORT=ON` (`phase2.bin` SHA-256 `76c63bae9165fd9625298c3fce5fd8fa77c26949096c046485883d9ff219db73`, 108 996 Byte). Der Board-Stand (14 836 Byte) enthält davon nur `memcpy`, `memset` und `__libc_init_array` (544 B `libc_nano`) sowie dieselben Startobjekte (168 B `crt*`). · **Bezug:** ADR-08 Regel 2, DI-02 Risiko R6 und F12.

Das ist eine technische Zusammenstellung der Texte in den Quelldateien, keine Rechtsberatung. Wo ein Nachweis fehlt, steht es dort.

## 1. Methode und Grenzen

- **Welche Objekte gelinkt sind:** aus der Linker-Map des Netz-Ports (`.text`-Beiträge mit Größe, DI-01). Neun Objekte aus `libc_nano.a` tragen Code oder Daten bei, zusammen **2 261 Byte**. Weitere Objekte der Bibliothek (`atexit`, `exit`, `errno`, …) werden geladen, bleiben aber nach `--gc-sections` nicht im Abbild (Größe 0).
- **Welche Quelldatei zu einem Objekt gehört:** aus den Quellpfaden im ELF (`nm -l`: `memcpy-armv7m.S`, `strcmp-armv7.S`, `strlen-armv7.S`, `misc/init.c`) und aus der Auswahllogik der Stub-Dateien in `libc/machine/arm`. Wo nur die Größe und die Auswahllogik vorliegen, steht `[PLAUSIBEL]`.
- **Welche Lizenztexte gelesen wurden:** der Quelltext **`newlib` 3.3.0 aus dem Originalarchiv** (`newlib-3.3.0.tar.gz`, SHA-256 `58dd9e3eaedf519360d92d84205c3deef0b3fc286685d1c562e245914ef72c66`, von `sourceware.org`, außerhalb des Repositorys, nur gelesen). Der Prüfsummenvergleich mit einer zweiten Quelle ist nicht erfolgt.
- **Grenze:** Das installierte Paket (`libnewlib-arm-none-eabi` 3.3.0-1.3) wurde aus dem Debian-/Ubuntu-Quellpaket gebaut, das Patches enthalten kann. Ein Vergleich der gepatchten mit den Originaldateien wurde **nicht** gemacht. Die Köpfe der hier genannten Dateien sind im Originalstand belegt `[BEWIESEN]`, für den gepatchten Stand `[PLAUSIBEL]`.
- Die Dateiköpfe und das Sammelblatt `COPYING.NEWLIB` („Jede Datei kann ihre eigene Lizenz tragen. Soweit im Quelltext nichts anderes steht, gelten die folgenden Hinweise“) bilden zusammen die Rechtsgrundlage.

## 2. Die neun Objekte aus `libc_nano.a`

| Nr. | Objekt (`libc_nano.a`) | Symbole | Byte | Quelldatei in `newlib` 3.3.0 (`newlib/libc/…`) | Lizenz im Kopf der Quelldatei | Copyleft | Hinweispflicht bei Binärweitergabe |
|---|---|---|---|---|---|---|---|
| 1 | `lib_a-memcpy.o` | `memcpy` | 308 | `machine/arm/memcpy-armv7m.S` (belegt: Pfad im ELF) | BSD-3-Clause-artig, Copyright (c) 2013 ARM Ltd; Bedingung 3: Name der Firma nicht zur Werbung | nein | ja: Hinweis und Bedingungen in der Dokumentation |
| 2 | `lib_a-strcmp.o` | `strcmp` | 732 | `machine/arm/strcmp-armv7.S` (belegt: Pfad im ELF) | wie 1, Copyright (c) 2012-2014 ARM Ltd | nein | ja |
| 3 | `lib_a-strlen.o` | `strlen` | 220 | `machine/arm/strlen-armv7.S` (belegt: Pfad im ELF) | BSD-3-Clause, zwei Blöcke: Copyright (c) 2010-2011, 2013 Linaro Limited und Copyright (c) 2015 ARM Ltd | nein | ja |
| 4 | `lib_a-memchr.o` | `memchr` | 160 | `machine/arm/memchr.S`, ARMv7-M-Zweig `[PLAUSIBEL]` (Größe 160 B passt zur Assemblerfassung; kein Quellpfad im ELF) | BSD-3-Clause, zwei Blöcke wie 3 (Linaro 2010-2011, ARM 2015) | nein | ja |
| 5 | `lib_a-memcmp.o` | `memcmp` | 100 | `string/memcmp.c` `[PLAUSIBEL]` (kein ARM-Assembler dafür vorhanden) | **kein Lizenzkopf in der Datei.** Es gilt nach `COPYING.NEWLIB` die Sammellizenz (Red Hat, BSD-artig) | nein | ja (Red Hat-Hinweis) |
| 6 | `lib_a-memset.o` | `memset` | 164 | `string/memset.c` `[PLAUSIBEL]` | wie 5, kein Kopf | nein | ja |
| 7 | `lib_a-memmove.o` | `memmove` | 248 | `string/memmove.c` `[PLAUSIBEL]` | wie 5, kein Kopf | nein | ja |
| 8 | `lib_a-ctype_.o` | `_ctype_` (257 B Tabelle) | 257 | `ctype/ctype_.c` | **BSD mit vier Bedingungen**, Copyright (c) 1989 The Regents of the University of California; **Bedingung 3 ist die Werbeklausel** (siehe 4) | nein | ja, einschließlich der Werbeklausel (siehe 4) |
| 9 | `lib_a-init.o` | `__libc_init_array` | 72 | `misc/init.c` (belegt: Pfad im ELF) | freizügig, Copyright (C) 2004 CodeSourcery, LLC: Nutzen, Kopieren, Ändern, Weitergeben ohne Gebühr, wenn Vermerk und diese Mitteilung in allen Kopien stehen | nein | ja (Vermerk in allen Kopien) |
| | **Summe** | | **2 261** | | | | |

Rechnung: 308 + 732 + 220 + 160 + 100 + 164 + 248 + 257 + 72 = 2 261. Das stimmt mit dem Anteil `libc_nano.a` (9 Objekte) in `DI-01` überein.

**Ergebnis:** Keines der neun Objekte steht unter GPL oder LGPL. Es entsteht **kein Copyleft** für den eigenen MIT-Code. Alle verlangen bei Weitergabe eines Binärs den Abdruck des Urhebervermerks und der Bedingungen; die Texte stehen in `THIRD-PARTY-NOTICES`. Die LGPL- und GPL-Teile in `COPYING.NEWLIB` (Nr. 21, 22: Free Software Foundation und Xavier Leroy, nur `*-linux*`-Ziele; weitere nur für andere Zielarchitekturen) betreffen keines dieser Objekte.

## 3. Offene Punkte zu den neun Objekten

| Punkt | Stand |
|---|---|
| `memcmp.c`, `memset.c`, `memmove.c` tragen keinen eigenen Kopf | gedeckt durch den Satz in `COPYING.NEWLIB` zum Standard; ein Autor ist nicht genannt. Als Hinweis wird der Red-Hat-Text aus `COPYING.NEWLIB` abgedruckt. Eine Einzelprüfung der Entstehung gibt der Quelltext nicht her `[UNBEKANNT]` |
| Quelldatei für `memchr`, `memcmp`, `memmove`, `memset` ist abgeleitet, nicht aus dem ELF belegt | Nachprüfung: die gepatchten Quellen des Pakets (`apt source newlib`) auf dem Baurechner ansehen. Nicht Teil dieses Schritts |
| Gepatchtes Paket gegen Originalquelle | nicht verglichen |

## 4. Die Werbeklausel in `ctype_.c`

- Die Datei `ctype/ctype_.c` trägt im Kopf die ursprüngliche BSD-Lizenz **mit vier Bedingungen**: Bedingung 3 verlangt, dass **Werbematerial, das Eigenschaften oder die Benutzung der Software erwähnt**, den Satz zeigt: „This product includes software developed by the University of California, Berkeley and its contributors.“
- Die University of California hat diese Klausel für ihre Software im Jahr 1999 zurückgenommen (Hinweis auf `README.Impt.License.Change` im Berkeley-Archiv, so im Debian-Lizenzblatt des Pakets erwähnt). `COPYING.NEWLIB` Nr. 2 führt den Berkeley-Text deshalb mit drei Bedingungen. Der Kopf der Datei selbst wurde in newlib 3.3.0 **nicht** angepasst.
- **Behandlung im Projekt:** Die Klausel wird vorsorglich erfüllt. Der Satz steht in `THIRD-PARTY-NOTICES`; das Projekt wirbt nirgends mit der Funktionalität dieser Datei. Die Auswirkung ist damit gering. Ob die Rücknahme von 1999 diese konkrete Datei sicher erfasst, ist eine Rechtsfrage und bleibt **offen** (`[PLAUSIBEL]`).
- Der Anteil im Abbild ist eine Tabelle von 257 Byte (`_ctype_`), verwendet von `ctype`-Makros. Wird sie durch eine eigene Tabelle ersetzt, entfällt der Punkt (DI-05).

## 5. GCC-Startobjekte und die GCC-Laufzeitausnahme

**Linker-Eingaben der Startobjekte** (aus der Map): `crti.o`, `crtbegin.o`, `crtn.o`, außerdem `crtend.o` (0 Byte). Anteile im Abbild: `crtbegin.o` 144 Byte (28 Byte RAM), `crti.o` 8 Byte, `crtn.o` 16 Byte, zusammen **168 Byte** Flash und **28 Byte** RAM. `crt0.o` aus `newlib`/libgloss wird geladen, trägt aber 0 Byte bei (eigener Startcode in `startup.c`). `libgcc.a` und `libm.a` sind gelinkt, tragen **0 Byte** bei (DI-01, über `--gc-sections` entfernt, per `nm` bestätigt).

| Objekt | Quelle (GCC) | Kopf der Quelldatei | Prüfstand |
|---|---|---|---|
| `crtbegin.o`, `crtend.o` | `libgcc/crtstuff.c` | GPL Version 3 oder neuer, dazu: „Under Section 7 of GPL version 3, you are granted additional permissions described in the GCC Runtime Library Exception, version 3.1“ | Kopf gelesen in **GCC 10.3.0** (Original). Die installierte Version ist 10.3.1 (Arm-Zweig 10.3-2021.07); deren Quelle wurde **nicht** eingesehen `[PLAUSIBEL]` |
| `crti.o` | `libgcc/config/arm/crti.S` | wie oben, Copyright (C) 2001-2020 Free Software Foundation, Nick Clifton | gelesen in GCC 10.3.0 |
| `crtn.o` | `libgcc/config/arm/crtn.S` | wie oben | gelesen in GCC 10.3.0 |

Prüfsummen der gelesenen Originale (GCC 10.3.0, Mirror `gcc-mirror/gcc`, Tag `releases/gcc-10.3.0`): `crtstuff.c` `371ab7d8…`, `crti.S` `b70f7e90…`, `crtn.S` `4751b33d…`, `COPYING.RUNTIME` `9d6b43ce…`.

**Inhalt der GCC Runtime Library Exception 3.1 (Fassung vom 31. März 2009)**, soweit hier erheblich:

- Sie ist eine zusätzliche Erlaubnis nach Abschnitt 7 der GPLv3 und gilt für Dateien, die einen Vermerk des Rechteinhabers tragen, dass sie unter GPLv3 mit dieser Ausnahme stehen. Das ist bei den drei Quelldateien der Fall.
- Abschnitt 1: Man darf ein Werk aus **Target Code** verbreiten, das die Laufzeitbibliothek mit **Independent Modules** verbindet, auch wenn das sonst gegen die GPLv3 verstieße, **sofern aller Target Code durch zulässige Übersetzungsvorgänge (Eligible Compilation Process) entstanden ist**. Man darf diese Verbindung dann **„under terms of your choice, consistent with the licensing of the Independent Modules“** weitergeben.
- Ein Übersetzungsvorgang ist zulässig, wenn er mit GCC allein oder zusammen mit GPL-kompatibler Software erfolgt.

**Anwendung auf dieses Projekt:**

| Voraussetzung | Stand |
|---|---|
| Der eigene Code ist ein „Independent Module“ (benötigt die Laufzeitbibliothek, ist nicht auf ihr aufgebaut) | ja, nach Definition `[BEWIESEN]` am Text |
| Übersetzung nur mit GCC und GPL-kompatibler Software | Aufrufe in `commands.txt` (DI-01): `arm-none-eabi-gcc`, GNU Binutils; **kein** `-flto`, **kein** Plugin, keine fremde Optimierung `[BEWIESEN]` (Treffer für `flto|fplugin|linker-plugin`: 0) |
| Verbindung der Startobjekte mit dem Programm durch den GNU-Linker | ja |

**Ergebnis:** Der eigene Code unter MIT kann mit `crtbegin.o`, `crti.o` und `crtn.o` verbunden und als Abbild unter den Bedingungen von MIT (zusammen mit den Hinweisen aus `THIRD-PARTY-NOTICES`) weitergegeben werden. Es entsteht **kein ungewolltes Copyleft** auf den eigenen Code. Das ist die Auslegung des Ausnahmetextes durch das Projekt, keine Rechtsberatung.

**Nicht belegt:** die Köpfe der Arm-GNU-Zweigquellen 10.3.1 und ob Arm eigene Änderungen an diesen drei Dateien vornimmt. Das Debian-Lizenzblatt des Pakets `gcc-arm-none-eabi` nennt nur „GNU General Public License“ für die Paketierung. Deshalb bleibt die Aussage für die installierten Binärobjekte `[PLAUSIBEL]`, bis der Kopf der Arm-Quelle gelesen ist.

## 6. Folgen für die Auslieferung

1. `LICENSE` und `THIRD-PARTY-NOTICES` beilegen (enthält die Texte aus Abschnitt 2 und 4).
2. Quellangebot für GPL ist für **das Abbild** nicht nötig (die Ausnahme erlaubt die Weitergabe unter eigenen Bedingungen). Werden **Werkzeuge** weitergegeben (z. B. ein fertiges Bau-Image), gelten deren eigene Pflichten.
3. Ändert sich das Abbild (andere Funktionen aus `libc_nano`, andere Optimierung), ist die Tabelle in Abschnitt 2 neu aus der Map zu erstellen.
