# Build-Optimierung und Werkzeug-Bestandsaufnahme

> **Stand 2027-01-01:** Maßgeblich für Werkzeuge und Versionen ist [abhaengigkeiten.md](../abhaengigkeiten.md), Abschnitt 3. Seit 0.13.0 gilt `-Os` für alles außer den Rechenteilen für Anmeldung und Prüfsummen (`firmware/cmake/phase2.cmake`), siehe [speicherbudget.md](../speicherbudget.md), M-14. Die Messungen unten sind der Verlauf vom Dezember 2026.

**Stand:** 2026-12-17, Basis `8b43398` · Bezug: Entscheidung D10 in `docs/adr/gate-entscheidungen.md`, DI-01 Befund 7 · Alle Aussagen stammen aus Versionsabfragen, Paketdatenbank und Probebauten im temporären Ordner. **Kein Hardwarezugriff** (kein ST-LINK, SWD, OpenOCD mit Konfiguration, `st-info`, `dfu-util -l`), keine Quelländerung.

## 1. Optimierungsstufe bei Größenmessungen

### 1.1 Befund

- Das Release-Ziel baut mit `-O3 -DNDEBUG`. Die Stufe stammt aus dem **CMake-Standard** für `CMAKE_BUILD_TYPE=Release` bei GCC; `CMakeLists.txt`, `cmake/arm-none-eabi.cmake` und `firmware/cmake/phase2.cmake` setzen **keine** eigene Optimierungsstufe (Suche nach `-O3`, `-Os`, `-O2`, `FLAGS_RELEASE`: kein Treffer) `BEWIESEN`.
- Die Größenmessung M-3 in `docs/speicherbudget.md` und die SSD1306-Messung vom 2026-12-15 (`ssd1306/NOTICE.md`) nutzten `-Os`. Die Messungen von DI-01 (Anteile in `phase2.bin`) nutzen `-O3`. Die Zahlen sind **nicht vergleichbar**.

### 1.2 Messung am gleichen Quellstand (`f9e450c`, nur Größe)

Probebauten im temporären Ordner auf dem Rechner am Board, mit `-DCMAKE_C_FLAGS_RELEASE` und `-DCMAKE_CXX_FLAGS_RELEASE` überschrieben, alle übrigen Optionen gleich. Das Linkerskript brach bei keinem Lauf ab (`ASSERT` bei `0x08040000`), die Symbolprüfung bestand.

| Ziel | Stufe | `phase2.bin` (Byte) | `.text` + Konstanten (Byte) | `.bss` (Byte) | SHA-256 (Anfang) |
|---|---|---|---|---|---|
| Netz-Port (`EDGE_NET_PORT=ON`) | **`-O3`** (Standard) | **108 996** | 108 936 | 28 092 | `76c63bae…` (= Referenz) |
| Netz-Port | `-O2` | 85 864 (−21,2 %) | 85 804 | 28 092 | `bc94f330…` |
| Netz-Port | `-Os` | 73 512 (−32,6 %) | 73 452 | 28 080 | `527ab2fa…` |
| Board-Stand (IWDG, ohne Netz) | **`-O3`** (Standard) | **14 836** | 14 836 | 1 436 | `5b1c0705…` (= Referenz) |
| Board-Stand | `-O2` | 12 252 (−17,4 %) | 12 252 | 1 436 | `25dc0a39…` |
| Board-Stand | `-Os` | 10 344 (−30,3 %) | 10 344 | 1 436 | `2e5e41e9…` |

(`arm-none-eabi-size` ohne Aufteilung; `.data` liegt im Ladeabbild und steckt in der Binärgröße. Es wurde **je Stufe nur einmal** gebaut, die Reproduzierbarkeit der `-O2`- und `-Os`-Abbilder ist nicht geprüft. Die `-O3`-Abbilder sind die bekannten Referenzen und bitgleich.)

### 1.3 Regeln für Größenangaben

1. **Jede Zahl nennt die Stufe** (z. B. „108 996 Byte bei `-O3`“).
2. **Vergleiche nur bei gleicher Stufe.** Zahlen aus M-3, SSD1306 und DI-01 nicht mischen.
3. **Das Release-Ziel bleibt `-O3`**, bis eine Entscheidung zur Stufe getroffen wird. Diese Notiz ändert den Bau nicht.
4. **Verhalten und Zeitverhalten der `-O2`- und `-Os`-Abbilder sind nicht geprüft** (weder am Board noch in den ARM-Tests). Die Host-Tests laufen auf dem Host-Compiler und sagen darüber nichts. Eine Umstellung braucht eine eigene Prüfung (Stack-Verbrauch, Watchdog-Zeiten, Flash-Zeiten).
5. **Größenentscheidungen** (Abbild in Sektoren, Blob-Bereich bei `0x08040000`) mit der Stufe begründen: Auch bei `-Os` passt das Netz-Abbild (73 512 Byte, Ende bei `0x08011F28`) **nicht** in Sektor 0 (16 KB) und nicht in die Sektoren 0 bis 3 (64 KB). Es bräuchte weiter Sektor 4. Das Board-Stand-Abbild passt in allen Stufen in Sektor 0.
6. Die Stufe steht im Bericht oder SBOM-Eintrag (`edgenode-build.cdx.json`, Eigenschaft der Bauoptionen).

## 2. Bestandsaufnahme der Werkzeuge

Nur Versions- und Paketabfragen. Nicht ausgeführt: `st-info --probe`, `st-flash` mit Gerät, `dfu-util -l`, `openocd` mit Konfigurationsdatei (alle würden das Board oder den USB-Bus ansprechen).

### 2.1 Arbeitsplatz (Windows 11, Git Bash)

| Werkzeug | Befund |
|---|---|
| Python | `python` meldet **3.12.10** (der Ordner im Pfad heißt `python3.6`, das ist irreführend); `py` meldet 3.12.10; `python3` ist der **Platzhalter des Microsoft Store** (nicht benutzbar) |
| Git | 2.55.0 (Windows) |
| Shell | GNU bash 5.3.15 (Cygwin/MSYS) |
| PuTTY `plink` | 0.83; `pscp` vorhanden |
| Node.js | v24.16.0 (nicht Teil des Projektbaus) |
| `arm-none-eabi-*`, `cmake`, `ninja`, `make`, `gcc`, `g++`, `clang` | **nicht gefunden** (der Bau läuft auf dem Rechner am Board) |
| `openocd`, `st-flash`, `st-info`, `st-util`, `dfu-util`, `arm-none-eabi-gdb` | **nicht gefunden** |

### 2.2 Rechner am Board (Ubuntu 22.04.5 LTS, armv7l)

| Werkzeug | Version | Paket und Lizenz laut Paketdatei |
|---|---|---|
| `arm-none-eabi-gcc`, `-g++` | 10.3.1 20210621 (release) | `gcc-arm-none-eabi 15:10.3-2021.07-4`; Compiler GPL, Startobjekte mit GCC Runtime Library Exception 3.1 (`docs/compliance/laufzeit-lizenzen.md`) |
| `arm-none-eabi-size`, `-objcopy`, `-ld` | 2.38 | `binutils-arm-none-eabi 2.38-3ubuntu1+15build1`, GPL-3.0-oder-neuer |
| `arm-none-eabi-gdb` | **nicht installiert** | – |
| `gcc`, `g++` (Host-Tests) | 11.4.0 | GPL-3.0-oder-neuer mit Laufzeit-Ausnahme |
| `cmake` | 3.22.1 | `3.22.1-1ubuntu1.22.04.2`, BSD-3-Clause u. a. |
| `ninja` | 1.10.1 | `ninja-build 1.10.1-1`, Apache-2.0 |
| `make` | 4.3 | GPL-3.0-oder-neuer |
| `python3` | 3.10.12 (Metapaket 3.10.6-1), `python3-jsonschema 3.2.0` | PSF; `jsonschema` nur zur Prüfung der SBOMs, nicht im Bau |
| `openocd` | 0.11.0 | `0.11.0-1`, GPL |
| `st-flash` | v1.7.0 | **`stlink-tools 1.7.0+ds-1`**, Lizenz laut Debian-Lizenzblatt (SHA-256 `52e58834…`): **BSD-3-clause** `BEWIESEN` |
| `dfu-util` | 0.9 | **`dfu-util 0.9-1`**, Lizenzblatt (SHA-256 `9b663d27…`): **GPL-2.0+** (11 Einträge) und **LGPL-3** (2 Einträge) `BEWIESEN` |
| `git` | 2.34.1 | – |
| `sh` | dash | – |

Die in DI-01 offene Angabe zu `stlink-tools` und `dfu-util` (Installation und Lizenz nicht erhoben) ist damit geschlossen. **Nicht erhoben** bleiben die Systembibliotheken, von denen diese Werkzeuge abhängen, und die Lizenz von `st-flash` im Einzelnen über das Debian-Lizenzblatt hinaus.

Keines dieser Werkzeuge gelangt in das Firmware-Abbild (ADR-08 Regel 3). `stlink-tools` und `dfu-util` werden im Projekt **nicht benutzt** (`tools/flash.sh` und `tools/restore-backup.sh` nutzen OpenOCD); sie sind installiert und als Fallback in `docs/abhaengigkeiten.md` genannt.

## 3. Folgen

- `docs/abhaengigkeiten.md`: Zeilen zu `stlink-tools` und `dfu-util` mit Lizenz ergänzt.
- DI-01 Befund 7 (`-O3` gegen `-Os`) bleibt als Hinweis bestehen; die Messung dazu steht in 1.2.
- Offen: Entscheidung über die Optimierungsstufe des Release-Ziels und die dazugehörige Prüfung am Board (nicht begonnen).

## 4. Stand neuer Rechner (Entwicklungsrechner CM4, 2026-12-23)

Reine Host-Arbeit, **kein Board-, SWD-, ST-LINK-, OpenOCD-, USB- oder Flash-Zugriff und kein Funkbetrieb**.

| Punkt | Stand |
|---|---|
| Rechner | Raspberry Pi Compute Module 4 Rev 1.0, aarch64, Ubuntu 25.04, Kernel 6.14.0-1019-raspi, 7,8 GB RAM (kein Swap), 29 GB Platte; Dienste anderer Projekte laufen weiter und wurden nicht angefasst |
| Werkzeuge | `arm-none-eabi-gcc` **14.2.1** (Paket `15:14.2.rel1-1`), newlib 4.5.0, cmake 3.31.6, ninja 1.12.1, Host-gcc 14.2.0, Python 3.13.3, Mosquitto 2.0.21. Installiert mit Zustimmung: `gcc-arm-none-eabi`, `libnewlib-arm-none-eabi`, `libstdc++-arm-none-eabi-newlib`, `cmake`, `ninja-build` |
| Host-Prüfung | `sh tests/host/build.sh` Exit 0 (ASan/UBSan und `-O2`), `tests/host/test_blob_local.sh` Exit 0, `tests/host/gegenprobe_sys.py` 74 von 74 Fehlern erkannt |
| Netz-Port-Abbild (`-DEDGE_PHASE2=ON -DEDGE_NET_ENABLE=ON -DEDGE_NET_PORT=ON -DEDGE_IWDG_ENABLE=ON`, Release) | Basisstand `86d6c91`: 103 656 Byte, SHA-256 `6aa276e22db1447f6355a1d1a82cf749d5949bcf2f759f4af60bbf9e42dbd973`. Nach Fassung 2 und Schema-Wechsel (`f1d9448`): **105 268 Byte, `6ec952cb72cba01435cdf2c4ad24b7f2ffac95fdddd201f91e19d96570d065f9`**, zweimal frisch gebaut, gleiche Prüfsumme |
| Abweichung zur früheren Freigabe | Frühere Messung: 108 996 Byte, `76c63bae9165fd9625298c3fce5fd8fa77c26949096c046485883d9ff219db73` (Toolchain Arm 10.3.1). Der Unterschied kommt `[PLAUSIBEL]` von GCC 14 statt 10.3.1; GCC 10.3.1 ist nicht beschafft. Bitgleiche Abbilder sind nur mit derselben Toolchain zu erwarten. Frühere Freigaben gelten wegen der Codeänderung ohnehin nicht mehr |
| GCC-14-Ausgaben (frischer Bau, 17 Zeilen `warning:`) | **9 Compiler-Warnungen:** 1× `-Wmaybe-uninitialized` in `firmware/platform/stm32f412rg/sys_flash_stm32.c:153` (schon vor Fassung 2 vorhanden) und 8× `-Wstringop-overflow=` in `firmware/third_party/lwip/src/core/ipv4/dhcp.c:1453` (eine Zeile, 8 Inlining-Stellen). **4 Linker-Hinweise** (`_close`, `_lseek`, `_read`, `_write` nicht implementiert, newlib-nano), je einmal für `edgenode.elf` und `phase2.elf`, also 8 Zeilen. Ursachen der Compiler-Warnungen nicht untersucht `[UNBEKANNT]`, nichts geändert. `check_phase2_symbols`: keine verbotenen Libc-Symbole |
| Stromversorgung dieses Rechners (CM4) | `get_throttled`: 30-Minuten-Messung alle 5 s, **360 von 360 Messungen `0x0`** (bis 13:36 Uhr), erneute Abfrage um 14:51 Uhr `0x0`, jeweils bei geringer Last. **Nicht** der Rechner am Board: dessen letzter Wert war `0x50005` (Unterspannung) und ist **ungeprüft** auf Stand heute; er wurde nicht abgefragt |
| Testbroker | Mosquitto-Kopie in `~/mqtt-test` auf Port 18883 des Entwicklungsrechners, nicht anonym; Systembroker auf Port 1883 unberührt, siehe `docs/mqtt-homeassistant.md` |
| Git | lokale Commits auf dem CM4-Klon (`722e798`, `f1d9448`, `1ad1a4e`, `de0c1d7` und folgende), kein Push, keine Mitautorenzeile. Die Windows-Arbeitskopie ist nicht nachgezogen |
