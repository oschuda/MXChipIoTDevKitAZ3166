# Lizenznachweis der Laufzeitteile im Abbild (`newlib`, GCC-Startobjekte)

**Stand:** 2026-12-17, ergänzt am selben Tag um die Prüfung der installierten Pakete und der Arm-Quellen · **Gegenstand:** `phase2.elf` mit `EDGE_NET_PORT=ON` (`phase2.bin` SHA-256 `76c63bae9165fd9625298c3fce5fd8fa77c26949096c046485883d9ff219db73`, 108 996 Byte). Der Board-Stand (14 836 Byte) enthält davon nur `memcpy`, `memset` und `__libc_init_array` (544 B `libc_nano`) sowie dieselben Startobjekte (168 B `crt*`). · **Bezug:** ADR-08 Regel 2, DI-02 Risiko R6 und F12.

Das ist eine technische Zusammenstellung der Texte in den Quelldateien, keine Rechtsberatung. Wo ein Nachweis fehlt, steht es dort.

> **Der heutige Bau benutzt GCC 14.2.1 und newlib 4.5.0: siehe Abschnitt 7.** Die Abschnitte 1 bis 6 beschreiben die früheren Abbilder mit GCC 10.3.1 und newlib 3.3.0.

## 1. Methode und Grenzen

- **Welche Objekte gelinkt sind:** aus der Linker-Map des Netz-Ports (`.text`-Beiträge mit Größe, DI-01). Neun Objekte aus `libc_nano.a` tragen Code oder Daten bei, zusammen **2 261 Byte**. Weitere Objekte der Bibliothek (`atexit`, `exit`, `errno`, …) werden geladen, bleiben aber nach `--gc-sections` nicht im Abbild (Größe 0).
- **Welche Quelldatei zu einem Objekt gehört:** aus den Quellpfaden im ELF (`nm -l`: `memcpy-armv7m.S`, `strcmp-armv7.S`, `strlen-armv7.S`, `misc/init.c`) und aus der Auswahllogik der Stub-Dateien in `libc/machine/arm`. Wo nur die Größe und die Auswahllogik vorliegen, steht `[PLAUSIBEL]`.
- **Welche Lizenztexte gelesen wurden:** der Quelltext **`newlib` 3.3.0 aus dem Originalarchiv** (`newlib-3.3.0.tar.gz`, SHA-256 `58dd9e3eaedf519360d92d84205c3deef0b3fc286685d1c562e245914ef72c66`, von `sourceware.org`, außerhalb des Repositorys, nur gelesen). Die SHA-256 stimmt mit dem Eintrag in der `.dsc` des Ubuntu-Quellpakets überein (die GPG-Signatur der `.dsc` wurde nicht geprüft).
- **Installierte Pakete (Baurechner, Ubuntu 22.04.5 LTS armhf, lesend abgefragt):** `gcc-arm-none-eabi` `15:10.3-2021.07-4`, `libnewlib-arm-none-eabi` und `libnewlib-dev` `3.3.0-1.3` (Quellpaket `newlib`), `libstdc++-arm-none-eabi-newlib` `15:10.3-2021.07-4+17`, `binutils-arm-none-eabi` `2.38-3ubuntu1+15build1`. Alle aus `jammy/universe`, Maintainer „Ubuntu Developers“. Die gelinkte Datei `/usr/lib/arm-none-eabi/newlib/thumb/v7e-m+fp/hard/libc_nano.a` (SHA-256 `21de86c3…`) ist in DI-01 dem Paket `libnewlib-arm-none-eabi` zugeordnet `[BEWIESEN]`. Die Quellpfade im ELF (`/build/newlib-pB30de/newlib-3.3.0/…`) passen zum Quellpaket `newlib` 3.3.0.
- **Quellpaket `newlib` 3.3.0-1.3 gelesen** (Ubuntu-Archiv, `.dsc` und `debian.tar.xz`): Das Original `newlib_3.3.0.orig.tar.gz` hat laut `.dsc` dieselbe SHA-256 (`58dd9e3e…`) wie das hier gelesene Archiv `[BEWIESEN]`. Das Debian-Paket hat **nur zwei Patches** (`fix-include-paths-nano-specs.patch` an `libgloss/arm/elf-nano.specs`, `reproducible-builds-locale.patch` an `Makefile.am`/`Makefile.in`). **Keiner berührt die neun Quelldateien oder ihre Köpfe** `[BEWIESEN]`. Die Quelltextköpfe der Originaldatei gelten damit auch für das Debian-Paket.
- **Nicht erfolgt (offen):** Die **kompilierten** Objekte in `libc_nano.a` wurden nicht aus dieser Quelle neu gebaut und nicht mit den installierten verglichen. Dass die installierte Datei genau aus diesen Quellen entstand, stützt sich auf den Quellpfad im ELF und das Debian-Quellpaket, nicht auf einen Binärvergleich `[PLAUSIBEL]`. Die Zuordnung von `memchr`, `memcmp`, `memmove` und `memset` zu einer Quelldatei bleibt abgeleitet (Tabelle 2).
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

## 4. Die Werbeklausel in `ctype_.c` (`_ctype_`)

**Wortlaut in `newlib` 3.3.0, `newlib/libc/ctype/ctype_.c`, Zeilen 2 bis 26 (unverändert aus dem Original):**

```
Copyright (c) 1989 The Regents of the University of California.
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:
1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.
3. All advertising materials mentioning features or use of this software
   must display the following acknowledgement:
        This product includes software developed by the University of
        California, Berkeley and its contributors.
4. Neither the name of the University nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.
```

(Es folgt der übliche Haftungsausschluss „THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS''…“; vollständig in `THIRD-PARTY-NOTICES`, Abschnitt 5.5.)

**Fakten `[BEWIESEN]`:**

- Bedingung 3 verlangt die Angabe nur in **Werbematerial, das Eigenschaften oder die Benutzung der Software erwähnt**. Bedingung 4 verbietet die Namensnutzung zur Werbung.
- Der Anteil im Abbild ist die Tabelle `_ctype_` mit 257 Byte (Datenabschnitt `.rodata`).
- `COPYING.NEWLIB` Nr. 2 (University of California, Berkeley, 1981–2000) führt den Berkeley-Text **mit drei Bedingungen, ohne die Werbeklausel**. Der Kopf der Datei `ctype_.c` selbst wurde in 3.3.0 nicht angepasst; nach `COPYING.NEWLIB` gilt „soweit im Quelltext nichts anderes steht“ der Text im Quelltext.

**Öffentlich belegte Rücknahme der Klausel (nur Fakten):**

| Quelle | Aussage | Stand der Einsicht |
|---|---|---|
| Free Software Foundation, „The BSD License Problem“ (`https://www.gnu.org/licenses/bsd.html`) | Die University of California hat die Werbeklausel im **Juni 1999** aus der BSD-Lizenz entfernt. Frühere Dateien tragen den Text weiter | abgerufen 2026-12-17 `[BEWIESEN]` |
| Debian-Lizenzblatt des installierten Pakets `libnewlib-arm-none-eabi` (`/usr/share/doc/libnewlib-arm-none-eabi/copyright`, SHA-256 `0383bc85…`) | verweist unter dem Berkeley-Abschnitt auf `ftp://ftp.cs.berkeley.edu/pub/4bsd/README.Impt.License.Change` | gelesen `[BEWIESEN]` |
| Berkeley-Schreiben `README.Impt.License.Change` selbst | – | **nicht abrufbar** (FTP-Adresse antwortete nicht), **nicht gelesen** `[UNBEKANNT]` |

**Behandlung im Projekt:** Die Klausel wird **vorsorglich erfüllt**: Der Satz „This product includes software developed by the University of California, Berkeley and its contributors.“ steht in `THIRD-PARTY-NOTICES` (Abschnitt 5.5), zusammen mit dem vollständigen Text. Das Projekt wirbt nirgends mit Eigenschaften oder der Benutzung dieser Datei. Das ist die technische Behandlung, **keine rechtliche Entscheidung**.

**Verbleibender Prüfpunkt für eine optionale anwaltliche Durchsicht (ein Satz):** Ob die Rücknahme von 1999 die **konkrete Datei** `ctype_.c` (Kopf von 1989 mit vier Bedingungen, in `newlib` 3.3.0 unverändert) für Dritte sicher erfasst, und ob die vorsorgliche Erfüllung in `THIRD-PARTY-NOTICES` dafür ausreicht, falls das nicht gilt. Entfällt, wenn `_ctype_` durch eine eigene Tabelle ersetzt wird (DI-05).

## 5. GCC-Startobjekte und die GCC-Laufzeitausnahme

**Linker-Eingaben der Startobjekte** (aus der Map): `crti.o`, `crtbegin.o`, `crtn.o`, außerdem `crtend.o` (0 Byte). Anteile im Abbild: `crtbegin.o` 144 Byte (28 Byte RAM), `crti.o` 8 Byte, `crtn.o` 16 Byte, zusammen **168 Byte** Flash und **28 Byte** RAM. `crt0.o` aus `newlib`/libgloss wird geladen, trägt aber 0 Byte bei (eigener Startcode in `startup.c`). `libgcc.a` und `libm.a` sind gelinkt, tragen **0 Byte** bei (DI-01, über `--gc-sections` entfernt, per `nm` bestätigt).

**Quelle und installierte Pakete:**

| Punkt | Befund |
|---|---|
| Installiertes Paket | `gcc-arm-none-eabi` `15:10.3-2021.07-4` (`dpkg -S` ordnet die drei Startobjekte diesem Paket zu `[BEWIESEN]`), GCC 10.3.1 20210621 |
| Quellpaket (Ubuntu) | Original `gcc-arm-none-eabi_10.3-2021.07.orig.tar.bz2`, SHA-256 `6808c27a6e10aaea97a80b72500c619ff281335cd450c204b4910cb26e970e5d` (gleich der `.dsc`), Inhalt: Arm-Quelle mit `gcc/gcc/BASE-VER` = `10.3.1` `[BEWIESEN]` |
| Debian-Patches | vier: `0003` (`include_next` in `libstdc++-v3`-Headern), `0004` (`libstdc++` stdio), `gcc-gfdl-build.patch` (`gcc/Makefile.in`), `provide-stdint-for-embedded.patch` (`gcc/config.gcc`). **Keiner berührt `libgcc/crtstuff.c`, `libgcc/config/arm/crti.S` oder `crtn.S`** `[BEWIESEN]` |
| Lizenzblatt des Pakets | `/usr/share/doc/gcc-arm-none-eabi/copyright` (SHA-256 `ba40708b…`) sagt ausdrücklich: Es **deckt nur die Paketierung**, nicht den Compiler (GPL, Keith Packard 2013). Es belegt die Lizenz der Startobjekte **nicht** |

**Quelltextköpfe in der Arm-Quelle 10.3.1** (aus dem Originalarchiv gelesen, **bytegleich** zu den Dateien aus GCC 10.3.0, Mirror `gcc-mirror/gcc`, Tag `releases/gcc-10.3.0`):

| Objekt | Quelle | Kopf | SHA-256 der Quelldatei (Arm 10.3.1 = GCC 10.3.0) |
|---|---|---|---|
| `crtbegin.o`, `crtend.o` | `libgcc/crtstuff.c` | GPL Version 3 oder neuer; „Under Section 7 of GPL version 3, you are granted additional permissions described in the GCC Runtime Library Exception, version 3.1“ | `371ab7d8…` |
| `crti.o` | `libgcc/config/arm/crti.S` | wie oben, Copyright 2001–2020 Free Software Foundation, Nick Clifton | `b70f7e90…` |
| `crtn.o` | `libgcc/config/arm/crtn.S` | wie oben | `4751b33d…` |
| Ausnahmetext | `COPYING.RUNTIME` (Version 3.1, 31. März 2009) | | `9d6b43ce…` |

**Damit belegt `[BEWIESEN]`:** Die **Quellen** der drei Startobjekte stehen in der Arm-Quelle des installierten Pakets unter GPLv3 mit GCC Runtime Library Exception 3.1.

**Nicht erfolgt (offen):** Die **kompilierten** Objekte (`crtbegin.o`, `crti.o`, `crtn.o` im Paket) wurden **nicht** aus dieser Quelle neu gebaut und nicht mit den installierten verglichen. Dass die installierten Objekte aus genau diesen Quellen stammen, ist `[PLAUSIBEL]` (Paketzuordnung, Quellarchiv, gleiche Versionsnummer), nicht per Binärvergleich belegt. Binärobjekte tragen keinen Lizenzkopf.

**Inhalt der GCC Runtime Library Exception 3.1**, soweit hier erheblich:

- Sie ist eine zusätzliche Erlaubnis nach Abschnitt 7 der GPLv3 und gilt für Dateien, die einen Vermerk des Rechteinhabers tragen, dass sie unter GPLv3 mit dieser Ausnahme stehen. Das ist bei den drei Quelldateien der Fall.
- Abschnitt 1: Man darf ein Werk aus **Target Code** verbreiten, das die Laufzeitbibliothek mit **Independent Modules** verbindet, auch wenn das sonst gegen die GPLv3 verstieße, **sofern aller Target Code durch zulässige Übersetzungsvorgänge (Eligible Compilation Process) entstanden ist**. Man darf diese Verbindung dann **„under terms of your choice, consistent with the licensing of the Independent Modules“** weitergeben.
- Ein Übersetzungsvorgang ist zulässig, wenn er mit GCC allein oder zusammen mit GPL-kompatibler Software erfolgt.

**Anwendung auf dieses Projekt:**

| Voraussetzung | Stand |
|---|---|
| Der eigene Code ist ein „Independent Module“ (benötigt die Laufzeitbibliothek, ist nicht auf ihr aufgebaut) | ja, nach Definition `[BEWIESEN]` am Text |
| Übersetzung nur mit GCC und GPL-kompatibler Software | Aufrufe in `commands.txt` (DI-01): `arm-none-eabi-gcc`, GNU Binutils; **kein** `-flto`, **kein** Plugin, keine fremde Optimierung `[BEWIESEN]` (Treffer für `flto|fplugin|linker-plugin`: 0) |
| Verbindung der Startobjekte mit dem Programm durch den GNU-Linker | ja |

**Ergebnis:** Der eigene Code unter MIT kann mit `crtbegin.o`, `crti.o` und `crtn.o` verbunden und als Abbild unter den Bedingungen von MIT (zusammen mit den Hinweisen aus `THIRD-PARTY-NOTICES`) weitergegeben werden. Es entsteht nach dem Text **kein ungewolltes Copyleft** auf den eigenen Code. Das ist die Auslegung des Ausnahmetextes durch das Projekt, **keine Rechtsberatung** und keine Freigabe durch einen Rechteinhaber.

## 5a. Zusammenfassung: belegt und offen

| Punkt | Stand |
|---|---|
| Quelltextköpfe der 9 `newlib`-Objekte (Originalquelle 3.3.0, Debian-Patches berühren sie nicht) | **belegt** |
| Quelldatei von `memcpy`, `strcmp`, `strlen`, `__libc_init_array`, `_ctype_` | aus dem ELF belegt (`nm -l`) bzw. eindeutig |
| Quelldatei von `memchr`, `memcmp`, `memmove`, `memset` | **abgeleitet** (Größe und Auswahllogik), nicht aus dem ELF belegt |
| Lizenz von `memcmp`, `memset`, `memmove` | **kein Dateikopf**; nur Sammelhinweis `COPYING.NEWLIB`. Autor `[UNBEKANNT]` |
| Werbeklausel in `_ctype_` | Wortlaut belegt, Rücknahme 1999 öffentlich belegt (FSF), Berkeley-Schreiben nicht gelesen, rechtliche Wirkung offen |
| Quellen der Startobjekte | **belegt** (Arm-Quelle 10.3.1, bytegleich zu 10.3.0) |
| **Kompilierte** Objekte gegen Quelle verglichen | **nein, nicht erfolgt** (kein Neubau, kein Binärvergleich) |
| Rechtliche Bewertung (Werbeklausel, Ausnahmeanwendung) | nicht erfolgt, Aufgabe einer fachkundigen Prüfung |

## 6. Folgen für die Auslieferung

1. `LICENSE` und `THIRD-PARTY-NOTICES` beilegen (enthält die Texte aus Abschnitt 2 und 4).
2. Quellangebot für GPL ist für **das Abbild** nicht nötig (die Ausnahme erlaubt die Weitergabe unter eigenen Bedingungen). Werden **Werkzeuge** weitergegeben (z. B. ein fertiges Bau-Image), gelten deren eigene Pflichten.
3. Ändert sich das Abbild (andere Funktionen aus `libc_nano`, andere Optimierung), ist die Tabelle in Abschnitt 2 neu aus der Map zu erstellen.

## 7. Heutiger Bau: GCC 14.2.1 und newlib 4.5.0 (Prüfung 2026-12-31)

**Baurechner:** Ubuntu 25.04, `gcc-arm-none-eabi` `15:14.2.rel1-1`, `libnewlib-arm-none-eabi` `4.5.0.20241231-1`, `binutils-arm-none-eabi` `2.42-1ubuntu1+23`.

**Methode:** Netz-Abbild mit Linker-Map neu gelinkt und die Beiträge aus `libc_nano.a` gezählt. Quelldateien aus den Pfaden im ELF (`nm -l`). Dateiköpfe aus dem Originalarchiv `newlib-4.5.0.20241231.tar.gz` gelesen (SHA-256 `33f12605e0054965996c25c1382b3e463b0af91799001f5bb8c0630f2ec8c852`, von `sourceware.org`).

| Funktion | Byte | Quelldatei (`newlib/libc/…`) | Lizenz im Kopf |
|---|---|---|---|
| `memcpy` | 308 | `machine/arm/memcpy-armv7m.S` `[BEWIESEN]` | BSD-3-Clause-artig, ARM Ltd 2013 |
| `strcmp` | 744 | `machine/arm/strcmp-armv7.S` `[BEWIESEN]` | wie oben, ARM Ltd 2012-2014 |
| `strcpy` | 188 | `machine/arm/strcpy.c` `[PLAUSIBEL]` | wie oben, ARM Ltd 2008 |
| `strlen` | 216 | `machine/arm/strlen-armv7.S` `[BEWIESEN]` | BSD-3-Clause, Linaro 2010-2011, 2013 und ARM Ltd 2015 |
| `memchr` | 160 | `machine/arm/memchr.S` `[BEWIESEN]` | BSD-3-Clause, Linaro 2010-2011 und ARM Ltd 2015 |
| `memcmp`, `memmove`, `memset`, `stpcpy`, `strcat` | 92, 256, 164, 72, 64 | `string/*.c` `[PLAUSIBEL]` | kein Kopf, Sammellizenz Red Hat (`COPYING.NEWLIB`) |
| `_ctype_` | 257 | `ctype/ctype_.c` `[PLAUSIBEL]` | BSD-3-Clause, University of California 1989 |
| `__libc_init_array` | 80 | `misc/init.c` `[BEWIESEN]` | freizügig, CodeSourcery 2004 |
| **Summe** | **2 601** | 12 Objekte | |

- **Abbilder 0.13.0 und 0.14.0:** `stpcpy` ist nicht mehr enthalten, es bleiben jeweils 11 Objekte mit 2 529 Byte (Laufzeit-SBOM). Alle übrigen Größen sind gleich.
- **Kein Objekt unter GPL oder LGPL.** `libgcc.a`, `libm.a` und `libstdc++` tragen 0 Byte bei.
- **Die Werbeklausel ist entfallen:** `ctype_.c` hat in newlib 4.5.0 nur noch drei Bedingungen. Abschnitt 4 gilt nur für die alten Abbilder.
- **Startobjekte:** `crtbegin.o`, `crti.o`, `crtn.o` mit 168 Byte Flash und 28 Byte RAM, wie bisher.
- **Lizenz der Startobjekte:** `crtstuff.c`, `crti.S` und `crtn.S` im GCC-Tag `releases/gcc-14.2.0` stehen unter GPLv3 oder neuer mit GCC Runtime Library Exception 3.1 `[BEWIESEN]`. Die Arm-Quelle 14.2.rel1 des Pakets selbst wurde nicht gelesen `[PLAUSIBEL]`.
- **Offen:** Die fertigen Objekte wurden nicht aus den Quellen nachgebaut und verglichen. Debian-Patches am Paket 4.5.0 wurden nicht geprüft.
