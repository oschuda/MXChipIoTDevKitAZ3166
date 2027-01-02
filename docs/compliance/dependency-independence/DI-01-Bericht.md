# DI-01: Abhängigkeitsanalyse und SBOM

> **Nachtrag 2027-01-02:** Die SBOMs in `sbom/` sind für Firmware 0.14.0 neu erzeugt, siehe [sbom/README.md](sbom/README.md). Der Bericht unten beschreibt weiter den Stand `f9e450c`.

Projekt HomeSphere.EdgeNode (MXChip AZ3166, STM32F412RG, BCM43362) · Grundlage: Arbeitspaket DI, korrigierte Fassung, Abschnitte 2, 3 und 6

**Fortschreibung 2026-12-17 auf Stand `f9e450c`.** Die Analyse entstand am Stand `34512e4`. Seitdem gilt der eigene Code unter **MIT** (Copyright (c) 2026 Erik Denzler, Evolved Digital, ADR-08 E1), und `f9e450c` hat Lizenz-, Compliance- und Entkopplungsdateien ergänzt. Dieser Bericht ist darauf nachgezogen. Ältere Fassungen der SBOMs liegen in `sbom/archiv-34512e4/`. Das Verzeichnis der Rechtsbewertung steht in `DI-02-*.md` und `OFFENE-PUNKTE.md` im selben Ordner.

**Alter der Messnachweise:** Die Linker-Maps, `readelf`- und `nm`-Auszüge (Ordner `nachweise` beim Projektinhaber, nicht im Repository) stammen aus dem Bau von `34512e4`. Seit dem Bau sind die Abbilder **bitgleich** geblieben (`phase2.bin` Netz-Port `76c63bae…`, Board-Stand `5b1c0705…`, Release `736c657a…`; Gegenprobe beim Bau von `f9e450c`, 18 Dateien gleich, 0 ungleich). Die Messwerte bleiben daher gültig. Neu gemessen wurde nichts.

## 1. Kurzfassung

- **Das Netzabbild hat drei Arten von Fremdanteilen:** lwIP (mit MQTT-Client) 55 595 Byte, vier Sensor- und Anzeigetreiber 3 456 Byte, Teile der Compiler-Laufzeit 2 429 Byte. Zusammen mit dem eigenen Code (47 190 Byte) und Füllbytes ergibt das genau die 108 996 Byte von `phase2.bin`.
- **STM32-HAL und CMSIS sind nicht enthalten.** Weder eine Datei noch eine Kopfdatei davon wird übersetzt. Das Arbeitspaket (DI-02, DI-05) führt die STM32-HAL als Komponente; dafür gibt es im jetzigen Stand keinen Gegenstand.
- **`libm` und `libgcc` werden gelinkt, tragen aber 0 Byte bei.** `--gc-sections` entfernt sie.
- **Die beiden Dateien für den WLAN-Chip fehlen** (Firmware, NVRAM). Ohne sie startet das Netz nicht. Ihre Nutzungsrechte sind ungeklärt.
- **Lizenzlücken (Stand `f9e450c`):** Beide Herstellerdateien bleiben offen. Die `newlib`-Objekte und die Start-Objekte sind seit DI-02 an den Quelltextköpfen belegt (`docs/compliance/laufzeit-lizenzen.md`); offen bleibt dort ein Vergleich der kompilierten Objekte mit der Quelle.
- **Die Analyse hat das Repository nicht verändert.** Nachweis in Abschnitt 2.

## 2. Stand des Repositorys und Methode

| Punkt | Wert |
|---|---|
| Branch, HEAD | `main`, `f9e450c0e14c…` (volle Kennung in den SBOMs). Analysiert wurde `34512e4c98596cfa626904a87e7ec793399c1f66` |
| Abstand zu `origin/main` | bei der Analyse 31 Commits voraus (`origin/main` = `cb1c0f3`). Seit dem Push vom 2026-12-17 sind `main` und `origin/main` gleich (`f9e450c`) |
| `git status` | keine Änderungen, keine unbekannten Dateien |
| Letzte Commits | `f9e450c` Lizenz MIT, THIRD-PARTY-NOTICES, Compliance-Doku, Entkopplung · `34512e4` ABBRUCH E…: Netz beenden · `2f2ce13` Prüfung der Geräteseite · `d2a0c67` Netzbetrieb in `phase2.elf` · `61ee41e` Umbenennung Abschlussdokument |
| Ignorierte lokale Dateien | 11 Herstellerdatenblätter und Schaltpläne unter `docs/quellen/pdf/`, eine Zugangsdatei, eine vertrauliche PDF. Der Lizenztext `st-mems/LICENSE-ST-lis2mdl-pid.txt` ist seit `f9e450c` **nicht** mehr ignoriert, sondern im Repository |

**Methode**

- Git nur lesend, ohne optionale Sperren. Vorher und nachher verglichen: HEAD, Prüfsumme des Index, alle Referenzen, `git status`. Ergebnis in `nachweise/git-vorher-nachher.txt`.
- Es gab kein vorhandenes `phase2.elf`. Deshalb wurde ein Export von HEAD (`git archive`) auf dem Baurechner in einem Temp-Ordner übersetzt, ausgewertet und wieder gelöscht. Vorhandene ältere Artefakte dort wurden nur gelesen.
- Für die Anmeldung am Baurechner wurde die lokale Zugangsdatei verwendet, wie bisher im Projekt. Ihr Inhalt steht in keinem Ergebnis.
- Kein Zugriff auf das Zielgerät: kein ST-LINK, kein SWD, kein Flash. `openocd` wurde nur nach seiner Version gefragt.
- Die vertrauliche PDF wurde nicht gelesen.
- Keine Tests ausgeführt und nichts daran geändert.

**Ergebnisdateien** (alle außerhalb des Repositorys, in diesem Ordner)

| Datei | Inhalt |
|---|---|
| `sbom/edgenode-source.cdx.json` | alle 354 Dateien aus `f9e450c` mit SHA-256, gruppiert nach Modulen und Bibliotheken (Stand `34512e4`: 339 Dateien, in `sbom/archiv-34512e4/`) |
| `sbom/edgenode-build.cdx.json` | Werkzeuge, Pakete, Linker-Eingaben mit SHA-256, Bauoptionen |
| `sbom/edgenode-runtime.cdx.json` | Anteile in `phase2.bin` mit Byte-Zahlen und seit DI-02 mit der Lizenz je `libc_nano`-Objekt; getrennt davon die externen Abhängigkeiten |
| `nachweise/` (nicht im Repository) | Map-Dateien, `readelf`, `nm`, Objektliste, Kopfdateien, Befehlszeilen, Paket- und Lizenzauszüge. Stand `34512e4` |
| `skripte/di01_sbom.py` (nicht im Repository) | erzeugt die SBOMs aus Repository und Nachweisen erneut; nur Standardbibliothek |

Alle drei SBOMs sind gegen das CycloneDX-Schema 1.5 ohne Fehler geprüft, ohne doppelte oder ins Leere zeigende Verweise. Ein CycloneDX-Werkzeug ist nicht installiert, die Dateien erzeugt das eigene Skript.

## 3. Inventar

### 3.1 Verzeichnisse (354 Dateien, 3,9 MB, Stand `f9e450c`; bei der Analyse 339 Dateien, 3,6 MB)

| Verzeichnis | Dateien | Byte | Inhalt |
|---|---|---|---|
| `firmware/app` | 20 | 94 410 | Anwendung, Konfiguration |
| `firmware/platform` | 21 | 77 906 | Register, Startcode, Linkerskript |
| `firmware/drivers` | 4 | 63 008 | WLAN-Treiber |
| `firmware/sys` | 17 | 46 561 | Geräteseite des Netzbetriebs |
| `firmware/net` | 7 | 22 175 | lwIP-Anbindung |
| `firmware/third_party` | 116 | 2 066 252 | lwIP, ST-Treiber, SSD1306 |
| `firmware` (übrige), `cmake` | 8 | 19 831 | CMake, Logging, Datensatz-Werkzeug |
| `tests/host` | 81 | 616 272 | Host-Tests, Simulatoren |
| `tests/board` | 33 | 248 204 | RAM-Programme für das Board |
| `tests` (übrige) | 10 | 27 139 | Messstubs, Versuchsprogramme |
| `tools` | 8 | 31 845 | Bau-, Flash-, Restore-Skripte |
| `docs`, Wurzel | 29 | 561 947 | Dokumentation |

### 3.2 Build-System

| Punkt | Wert |
|---|---|
| Konfigurationen | `firmware/CMakeLists.txt`, `firmware/cmake/phase2.cmake`, `cmake/arm-none-eabi.cmake`. **Keine Makefiles** |
| Generator | Ninja 1.10.1, CMake 3.22.1 |
| Schalter | `EDGE_IWDG_ENABLE`, `EDGE_IWDG_TEST_HANG_MS`, `EDGE_PHASE2`, `EDGE_WLAN_ENABLE` (ON bricht ab), `EDGE_NET_ENABLE`, `EDGE_NET_PORT`; alle Standard OFF |
| Optimierung | **`-O3 -DNDEBUG`** (Release). Die Größenmessung M-3 in `speicherbudget.md` nutzte `-Os` |
| CPU | `-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -ffunction-sections -fdata-sections` |
| Link | `--gc-sections`, `--specs=nano.specs`, `--specs=nosys.specs` |
| `EDGE_NET_PORT=ON` statt OFF | zusätzlich `sys/`, `net/`, `config/`, Treiber, lwIP, fünf Hardwaredateien |
| RAM-Testprogramme | eigenes Skript `tests/board/common/build.sh`, ohne CMake |
| Host-Tests | `tests/host/build.sh`: gcc/g++ 11.4.0, je mit ASan/UBSan (`-O1`) und `-O2`. Kein Test-Framework, eigene Prüfmakros |
| Weitere Testskripte | `gegenprobe_sys.py`, `test_layout.py`, `test_config_record.sh`, `nuttx_ref/build_{sim,diff,bench}.sh` |

### 3.3 Toolchain (Pfade unter `/usr/bin`)

| Werkzeug | Version | Lizenznachweis |
|---|---|---|
| `arm-none-eabi-gcc`, `-g++` | 10.3.1 20210621, Paket `15:10.3-2021.07-4` | Paketdatei deckt nur die Paketierung: **UNBEKANNT** |
| Binutils (`ld as ar nm objdump objcopy readelf size`) | 2.38, Paket `2.38-3ubuntu1+15build1` | GPL-3.0+ |
| `newlib` | 3.3.0-1.3 | Sammlung mehrerer Lizenzen |
| `libstdc++` für ARM | `15:10.3-2021.07-4+17` | **UNBEKANNT** (wie oben) |
| `gcc`, `g++` (Host) | 11.4.0 | GPL-3.0+ mit Laufzeit-Ausnahme |
| CMake, Ninja, Make | 3.22.1, 1.10.1, 4.3 | BSD-3-Clause u. a., Apache-2.0, GPL-3.0+ |
| Python (Baurechner, Arbeitsplatz) | 3.10.12, 3.12.10 | PSF, nicht erhoben. Die neuen Werkzeuge (`tools/nvram_b.py`, `blob_area.py`, `clean_room_check.py`) brauchen nur die Standardbibliothek |
| OpenOCD | 0.11.0 | GPL |
| `stlink-tools`, `dfu-util` | in der Doku gelistet | Installation nicht erhoben: **UNBEKANNT** |
| CycloneDX-Werkzeuge | nicht vorhanden | – |

Von den Skripten außerdem benutzt: `sh`/`bash`, `awk`, `sed`, `sha256sum`, `cmp`, `mktemp`, `timeout`, `git`, `lsusb`, `fuser`, `systemctl`, `stty`. Python-Skripte verwenden nur die Standardbibliothek. Die Systembibliotheken, von denen die Werkzeuge selbst abhängen, sind **nicht** erfasst.

## 4. Binäranalyse

### 4.1 Abbilder und Referenzstände

| Artefakt | Byte | SHA-256 | Nachweis in DI-01 |
|---|---|---|---|
| `phase2.bin`, Netz-Port | 108 996 | `76c63bae9165fd9625298c3fce5fd8fa77c26949096c046485883d9ff219db73` | zweimal gebaut, gleich |
| `phase2.elf`, Netz-Port | 247 376 | `6711a450296941d7…` | zweimal gebaut, gleich |
| `phase2.bin`, Board-Stand | 14 836 | `5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4` | neu gebaut, gleich; Kopie auf dem Baurechner gleich. Board nicht gelesen |
| `phase2.bin`, ohne IWDG / mit `NET_ENABLE` | 14 700 / 17 204 | `db4d4e93…` / `f567c4ab…` | neu gebaut |
| `edgenode.elf`, Release | 79 936 | `5f1697337bc46a74…` | **vorhandene Datei** auf dem Baurechner ist bytegleich |
| `schritt_e.bin`, `schritt_f.bin` | 19 608 / 23 284 | `93d1f4b3…` / `3975b07e…` | neu gebaut, gleich |
| Restore-Sicherung | 1 048 576 | `495b6cf9…` | Datei auf dem Baurechner, Prüfsumme stimmt |

**Vorhandene ältere Artefakte** (`nachweise/existing/`): drei Ziele `edgenode.elf` (Release, Debug, Watchdog-Test) mit Map, je ein ELF der Versuche „whoami“, „OLED-Sensor“, „OLED-B“, drei `phase2`-Kandidaten als `.bin` und vier Flash-Sicherungen. Nur beim Release-Ziel ist die Übereinstimmung mit HEAD belegt. Debug-Ziel und Versuche wurden nicht nachgebaut: Zuordnung zu einem Stand **UNBEKANNT**.

### 4.2 Sektionen und Speicher von `phase2.elf` (Netz-Port)

| Sektion | Adresse | Byte |
|---|---|---|
| `.isr_vector` | `0x08000000` | 452 (danach 60 Byte Lücke) |
| `.text` | `0x08000200` | 95 688 |
| `.rodata` | `0x080177C8` | 12 216 |
| `.init_array`, `.fini_array` | | 8 |
| `.data` (Ladeabbild im Flash, mit den Flash-Routinen) | RAM `0x20000000` | 572 |
| `.bss` | RAM `0x2000023C` | 28 092 |

| Flash-Bereich | Sektoren | Belegung |
|---|---|---|
| `0x08000000`–`0x0803FFFF` | 0–5 | Abbild bis `0x0801A9C4`, frei 153 148 Byte |
| `0x08040000`–`0x0807FFFF` | 6, 7 | vorgesehen für Chip-Firmware und NVRAM (214 816 Byte mit Kopf). Nicht im Abbild |
| `0x08080000`–`0x080BFFFF` | 8, 9 | ungenutzt |
| `0x080C0000`, `0x080E0000` | 10, 11 | Konfiguration, zwei Kopien |

Statisches RAM 28 664 Byte von 128 KiB. Der Stack ist nicht gemessen.

### 4.3 Wer wie viel beiträgt

Aus den Linker-Maps (`nachweise/port/anteile.json`). RAM = `.data` + `.bss`.

| Anteil | Herkunft | Flash, Netzabbild | RAM | Flash, Board-Stand |
|---|---|---|---|---|
| lwIP 2.2.1 mit MQTT | fremd | 55 595 | 14 356 | – |
| Sensorik, Anzeige, Automaten | eigen | 12 090 | 9 438 | 6 226 |
| WLAN-Treiber | eigen | 10 042 | 0 | – |
| Geräteseite `sys/` | eigen | 8 827 | 12 | – |
| Register und Startcode | eigen | 7 820 | 596 | 3 552 |
| Konfiguration, Konsole | eigen | 4 939 | 0 | – |
| lwIP-Anbindung | eigen | 2 595 | 3 152 | – |
| SSD1306 | fremd | 2 308 | 1 030 | 2 308 |
| Logging | eigen | 877 | 8 | 877 |
| HTS221, LSM6DSL, LIS2MDL | fremd | 1 148 | 0 | 1 148 |
| `libc_nano.a` (9 Objekte) | Laufzeit | 2 261 | 0 | 544 |
| `crtbegin.o`, `crti.o`, `crtn.o` | Laufzeit | 168 | 28 | 168 |
| Füllbytes | Linker | 266 | 44 | 13 |
| **Summe** | | **108 936** (+60 Lücke = 108 996) | **28 664** | **14 836** |

Aus `libc_nano.a` stammen `strcmp`, `memcpy`, `memmove`, `memset`, `memcmp`, `memchr`, `strlen`, die `ctype`-Tabelle und `__libc_init_array`. Weitere Objekte sowie `libm`, `libgcc`, `libnosys`, `libstdc++_nano` und `crt0.o` werden geladen, bleiben aber nicht im Abbild.

## 5. Externe Laufzeitabhängigkeiten

| Abhängigkeit | Größe, SHA-256 | Präsenz | Herkunft | Nutzbarkeit technisch | Rechtlich |
|---|---|---|---|---|---|
| Chip-Firmware 5.90.230.38 (`43362A2_bin.c`) | 213 732 B, `bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f` | **nicht vorhanden**; nie im Repository oder in der Historie | `eclipse-threadx/iot-devkit`, WICED-Ordner | Start und drei Abfragen auf dem Board; Funk **UNBEKANNT** | **UNKLAR**: kein Lizenztext (Gate G-B). Seit ADR-08 E3 **nicht unter MIT**, Einbindung nur von außen (`docs/compliance/wlan-entkopplung.md`) |
| NVRAM, Fassung M (`wifi_nvram_image.h`) | 1 066 B, `e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4` | **nicht vorhanden** | `MXCHIP/mico-os`, `board/AZ3166`; bitgleich in `microsoft/devkit-sdk` | Chipstart damit; Funkeignung **UNBEKANNT** | **UNKLAR**: Apache-2.0 im Kopf, widersprüchlicher Vermerk zu denselben Werten. Ersatz **Variante B** (ADR-08 E4): Vorlage mit 27 Schlüsseln, **alle Werte offen**, noch kein verwendbarer Stand |
| Konfigurationsdatensatz `EDGC` | 300 B, bewusst nicht gehasht (Zugangsdaten) | **UNBEKANNT** | Konsole oder `config_record.py` | nur auf dem Host geprüft | eigen |
| ROM-Code des BCM43362 | **UNBEKANNT** | im Chip | Hersteller | – | **UNBEKANNT** |
| WLAN mit WPA2, DHCP, DNS, MQTT-Broker | – | Netz des Betreibers | – | nur gegen Simulatoren | – |

Vor dem Speicherort im Flash liegen Größen- und Prüfsummenkontrolle (`sys_blob.c`). Ein Werkzeug, das die Dateien dorthin schreibt, gibt es nicht.

**Nur für Tests, nicht im Repository:** Apache NuttX, Commit `baa5099495546c2a960ce028f02ab3277ed99ca7` (Vergleich des Treibers). **Nur gelesen, kein Code übernommen** (laut Projektregeln): NuttX, `iot-devkit` (Vektorreihenfolge, Speicherkarte, Pins), ST-HAL (Reihenfolge der Watchdog-Zugriffe), Zephyr, Linux-Treiber. Diese Aussage beruht auf den Vermerken im Repository; ein Textvergleich wurde nicht durchgeführt.

## 6. Herkunft und Lizenzen

| Komponente | Version | Lizenz | Lizenztext im Repo | Herkunft belegt | Status |
|---|---|---|---|---|---|
| Eigener Code | `f9e450c` | **MIT**, Copyright (c) 2026 Erik Denzler, Evolved Digital (ADR-08 E1); früher „proprietär/intern“ | `LICENSE` | Rechteinhaber vom Projektinhaber festgelegt; Rechtekette bei KI-Beteiligung offen (`ki-beteiligung.md`) | MIT; rechtliche Bewertung offen (DI-02 F13 bis F16) |
| lwIP (+2 eigene Korrekturen) | 2.2.1, `77dcd25a` | BSD-3-Clause | `COPYING` | ja, 95 Prüfsummen stimmen mit `SHA256SUMS` überein | belegt |
| `ppp_impl.h` in lwIP | – | eigener freizügiger Text | im Dateikopf | ja | erzeugt keinen Code |
| HTS221-Treiber | 1.1 | BSD-3-Clause (ST) | im Dateikopf | `microsoft/devkit-sdk` | belegt |
| LSM6DSL-Treiber | **UNBEKANNT** | BSD-3-Clause (ST) | im Dateikopf | `microsoft/devkit-sdk` | Version offen |
| `lis2mdl_reg` | **UNBEKANNT** (Commit nicht vermerkt) | BSD-3-Clause (ST) | `LICENSE-ST-lis2mdl-pid.txt` (seit `f9e450c` im Repository, byte-gleich zum Original) und `NOTICE.md` | `STMicroelectronics/lis2mdl-pid` | Stand offen |
| SSD1306 | `5499db3a` | MIT | `LICENSE`, `LICENSE-4ilo.md` | `afiskon/stm32-ssd1306`, Ursprung 4ilo | belegt |
| `newlib`-Objekte (9) | 3.3.0 | BSD-artig (ARM Ltd, Linaro, CodeSourcery, Red Hat-Sammelhinweis), `_ctype_` mit vier Bedingungen (UC Berkeley) | Texte in `THIRD-PARTY-NOTICES` | Originalquelle `newlib` 3.3.0 gelesen (`docs/compliance/laufzeit-lizenzen.md`) | an den Quelltextköpfen **belegt**; Objektvergleich mit der Quelle nicht erfolgt, Quelldatei von 4 Objekten abgeleitet |
| Start-Objekte `crt*.o` | GCC 10.3.1 | GPL-3.0-oder-neuer mit GCC Runtime Library Exception 3.1 | Text im Quelltextkopf (`crtstuff.c`, `crti.S`, `crtn.S`) | Arm-Quellarchiv 10.3.1 gelesen, bytegleich zu GCC 10.3.0 | Quelle belegt; kompilierte Objekte nicht verglichen |

Für eine Auslieferung sind die Texte von lwIP, ST (drei Treiber), SSD1306 (beide) und der Laufzeitteile beizulegen. Die Zusammenstellung steht seit `f9e450c` in `THIRD-PARTY-NOTICES` im Wurzelverzeichnis.

## 7. Offene Punkte und Widersprüche

| Nr. | Befund | Folge |
|---|---|---|
| 1 | Der Auftrag nennt `a1a7b66a…` / 108 360 Byte als `phase2.elf` und `0x0801A748` als Ende. Das ist das **frühere `phase2.bin`** (`d2a0c67`, `2f2ce13`). Heute: `phase2.bin` `76c63bae…`, ELF `6711a450…`, Ende `0x0801A9C4` | Referenzliste anpassen |
| 2 | Arbeitspaket nennt STM32-HAL; im Bau ist keine | DI-02 und DI-05 entsprechend kürzen |
| 3 | **Entschieden 2026-12-17 (D9): eigene Umsetzung bleibt.** DI-05 sieht für Kryptografie eine etablierte Bibliothek vor. `sys_sha256.c` ist eine eigene SHA-256-Umsetzung (ebenso im Testprogramm `fw_ram.h`) | Entscheidung in DI-05 |
| 4 | ~~Lizenz des eigenen Codes: Kopf von ADR-08 sagt proprietär/intern, Regel 1 sagt „noch nicht festgelegt“~~ **Erledigt in `f9e450c`:** MIT, ADR-08 vereinheitlicht (E1 bis E5). Offen: Folgen der KI-Beteiligung für Schutzfähigkeit und Rechtekette (DI-02 F16, `ki-beteiligung.md`) | Rechtliche Würdigung außerhalb der technischen Doku |
| 5 | ~~`docs/abhaengigkeiten.md` und `ssd1306/NOTICE.md` überholt~~ **Erledigt in `f9e450c`** (Build-Status, Werkzeuge, LIS2MDL-Datei aktualisiert) | – |
| 6 | ~~`lis2mdl_reg.c` verweist auf eine LICENSE-Datei, die nicht im Repository liegt~~ **Erledigt in `f9e450c`:** Datei `st-mems/LICENSE-ST-lis2mdl-pid.txt` im Repository (SHA-256 `b54f36a4…`, byte-gleich zum Original), `.gitignore`-Ausnahme | – |
| 7 | Release baut mit `-O3` (CMake-Standard, nicht vom Projekt gesetzt), die Größenmessung M-3 nutzte `-Os` | Zahlen nicht vergleichbar. Messung bei `-O3`, `-O2`, `-Os` und Regeln in `../werkzeuge-und-build.md` (D10) |
| 8 | Zwei Korrekturen in lwIP sind nicht an das Projekt gemeldet | Pflege bei Updates |
| 9 | Herstellerdateien nicht vorhanden | Schritt E und jeder Netzbetrieb blockiert |
| 10 | Flash-Layout des Boards: Frei sind nur Sektor 2 und Sektor 9 (zusammen 144 KB, nicht zusammenhängend). Das Netz-Abbild (108 996 B, bis `0x0801A9C4`) braucht Sektoren 0 bis 4, der Blob-Bereich 6 und 7, die Konfiguration 10 und 11. Auf dem Board liegen dort Herstellerdaten | Option A (Überschreiben) braucht vorher zweite Backup-Kopie, gesicherte Optionsbytes und OTP, stabile Stromversorgung und ein Teil-Restore-Skript. `--full` ist nie ausgeführt. Keine Hardware wurde angefasst (Analyse `P3`, nicht im Repository; Voraussetzungen in `OFFENE-PUNKTE.md`) |
| 11 | `.rodata` stand im ersten Entwurf dieses Berichts mit falscher Adresse (`0x08017AC8`). Richtig ist `0x080177C8` (`readelf`). Summe und Ende des Abbilds waren richtig | in Abschnitt 4.2 korrigiert |
| 12 | `wifi-host-driver` (Infineon): Quelldateien Apache-2.0, aber die `LICENSE.txt` im Wurzelverzeichnis ist ein Infineon-EULA; die Firmware- und NVRAM-Ressourcen darin stehen unter einer dritten Lizenz (Permissive Binary License 1.0) | nur gelesen, nichts übernommen; Vergleich in `bcm43362-clean-room.md`, Abschnitt 7 |

## 8. Eigenentwicklung und Austausch (Vorbereitung für DI-02 bis DI-06, ohne Entscheidung)

| Komponente | Heute | Kopplung im Code | Was noch zu prüfen ist |
|---|---|---|---|
| WLAN-Hosttreiber, Firmware-Lader | eigen | hinter `bcm_bus_t` | Verhalten am echten Chip (DI-07) |
| Konsolenparser, Konfiguration | eigen | hinter `cfg_flash_t` | – |
| Registerschicht STM32 | eigen, ohne HAL | hinter Funktionstabellen in `sys/`; `app/phase2` und `board.h` direkter | Abstraktionsgrenze (DI-06) |
| lwIP | fremd, angepasst | über `net/ip_port.c` | laut Plan beibehalten |
| MQTT-Client | Teil von lwIP | über `mqtt_port_t` | Alternativen (DI-05) |
| ST-Sensortreiber, SSD1306 | fremd | über Portschichten | gering, permissiv |
| SHA-256 | eigen | eine Datei | siehe Befund 3 |
| Compiler-Laufzeit (`libc_nano`, `crt*`) | fremd | neun Funktionen und drei Startobjekte | Lizenz an den Quelltextköpfen belegt (DI-02); Ersatz durch eigene Funktionen wäre DI-05 |
| NVRAM | Herstellerdatei | zur Laufzeit geladen, mit Prüfsumme | DI-03 |
| Chip-Firmware | Herstellerdatei | zur Laufzeit geladen, mit Prüfsumme | DI-02, DI-04 |

## 9. Grenzen dieser Analyse

- Die Runtime-SBOM beschreibt `phase2.bin` mit Netz-Port. Für die anderen Varianten liegen Map-Dateien beim Projektinhaber, aber keine eigene SBOM; der Board-Stand steht in 4.3.
- Lizenzen sind erfasst; die Bewertung steht in den `DI-02-*.md`-Dateien. Sie ist ein Projektstatus, keine Rechtsberatung.
- Versionen und Lizenzen externer Quellen stammen aus den Vermerken im Repository. Sie wurden in DI-01 nicht erneut bei den Anbietern geprüft.
- Die Abhängigkeiten der Werkzeuge selbst (Betriebssystempakete) sind nicht erfasst.
- Kein Verhalten auf dem Board wurde gemessen.
