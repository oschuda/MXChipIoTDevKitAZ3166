# Externe Abhängigkeiten

Stand: 2026-12-17. Jede externe Komponente bekommt einen Eintrag. Ohne geprüfte Lizenz wird keine Komponente eingesetzt (ADR-08). Die Hinweistexte für eine Weitergabe stehen in `THIRD-PARTY-NOTICES`, die Laufzeitbibliotheken in `docs/compliance/laufzeit-lizenzen.md`. Der eigene Code steht unter MIT (`LICENSE`, ADR-08 E1).

Lizenzangaben aus GitHub-Metadaten sind `[BEWIESEN]` nur für die Repository-Lizenz. Inhaltliche Prüfung der Lizenzdateien ist separat zu dokumentieren.

## 1. Referenz-Repositories (nur Lesezugriff, kein Code übernommen)

| Komponente | Zweck | Version | Lizenz | Status |
|---|---|---|---|---|
| `zephyrproject-rtos/zephyr` (Board-Dateien AZ3166) | Referenz Pins, Takt | Stand 2026-12-14 | Apache-2.0 (GitHub-Metadaten) | [BEWIESEN] |
| `apache/nuttx` (`drivers/wireless/ieee80211/bcm43xxx`) | Referenz WLAN-Treiber, Differenztest (nicht im Repository) | Commit `baa5099495546c2a960ce028f02ab3277ed99ca7`, 23 Dateien mit SHA-256 in `tests/host/nuttx_ref/nuttx.sha256` | Apache-2.0 (SPDX im Kopf) | [BEWIESEN] |
| Linux `brcmfmac` | Referenz WLAN-Treiber (nur gelesen) | Textvergleich mit Tag `v6.6`; früher gelesene Fassung `[UNBEKANNT]` | ISC (SPDX im Kopf) | [BEWIESEN] für `v6.6` |
| Infineon `wifi-host-driver` | Referenz WLAN-Treiber (nur gelesen, kein Code übernommen) | Commit `bd99da7b…` | **gemischt:** Apache-2.0 in den Quelldateien, Permissive Binary License 1.0 für Ressourcen, Infineon-EULA als `LICENSE.txt` im Wurzelverzeichnis (`docs/compliance/bcm43362-clean-room.md`, Abschnitt 7) | [BEWIESEN] (Texte), Geltung [UNBEKANNT] |
| `eclipse-threadx/iot-devkit` | Referenz WLAN-Stack, Sensoren | Stand 2026-12-14 | MIT (GitHub-Metadaten) | [BEWIESEN] |
| `microsoft/devkit-sdk` | Referenz Audio, NAU88C10 | Stand 2026-12-14 | MIT (GitHub-Metadaten) | [BEWIESEN] |
| `microsoft/ELL` | Referenz Keyword Spotting | Stand 2026-12-14 | MIT (Lizenzdatei vollständig gelesen) | [BEWIESEN] |
| `eclipse-threadx/threadx` | Referenz RTOS (ADR-01) | Stand 2026-12-14 | MIT (Lizenzdatei gelesen) | [BEWIESEN] |
| `eclipse-threadx/netxduo` | Referenz TCP/IP und MQTT (ADR-01, ADR-03) | Stand 2026-12-14 | MIT (Lizenzdatei gelesen) | [BEWIESEN] |
| `eclipse-threadx/samplex` | Referenz Anwendungsstruktur | Stand 2026-12-14 | MIT (Lizenzdatei gelesen) | [BEWIESEN] |

## 2. Drittkomponenten im Referenz-Repository (`eclipse-threadx/iot-devkit`)

| Komponente | Ort | Lizenz | Entscheidung | Status |
|---|---|---|---|---|
| NetX Duo (TCP/IP) | `lib/netxduo/` | MIT (Lizenzdatei `eclipse-threadx/netxduo` gelesen) | Kandidat für ADR-01/02/03 | [BEWIESEN] |
| WICED SDK (WLAN-Treiber) | `lib/wiced_sdk/inc/`, `CMakeLists.txt` | **Keine LICENSE-Datei** im Verzeichnis | Nur mit Herstellerlizenz | [UNBEKANNT] |
| WLAN-Firmware 5.90.230.24 (Binär, in `libwiced_drivers.a`) | `firmware/third_party/mbed-wiced/`, Quelle Mbed OS 6.17.0 | Permissive Binary License 1.0 | **Beigelegt**, unverändert, nicht MIT, nicht gelinkt (2026-12-31, ADR-08 E3). Offene Fragen: `NOTICE.md` dort | [BEWIESEN] (Lizenztext, Git-Kennungen) |
| WLAN-Firmware 5.90.230.38 (Binär, 213 732 Byte) | `lib/wiced_sdk/binary_build/src/43362A2_bin.c` | **Kein Lizenzhinweis** im Blob | **Nicht übernehmen** ohne Einzelfreigabe (ADR-08, Regel 5) | [UNBEKANNT] |
| Vorkompilierte WICED-Bibliothek (492 828 Byte) | `lib/wiced_sdk/lib/libwiced_sdk_bin.a` | Keine Lizenzdatei | **Nicht übernehmen** ohne Einzelfreigabe (ADR-08, Regel 5) | [UNBEKANNT] |
| CMSIS Core (GCC) | `lib/stm32cubef4/Drivers/CMSIS/Include/cmsis_gcc.h` | Apache-2.0 (SPDX im Header) | Nutzbar mit Lizenzhinweis | [BEWIESEN] |
| STM32 HAL und Board-Header | `lib/stm32cubef4/`, `devkit-sdk` | BSD-3-Clause-artig (Header „Neither the name of STMicroelectronics …“) | Nutzbar mit Lizenzhinweis. Für jede Datei vor Übernahme prüfen. | [PLAUSIBEL] (Header gesehen, nicht pro Datei) |
| ST-Sensortreiber | `lib/mxchip_bsp/stm_sensor/` | vermutlich BSD-3-Clause (aus Kenntnis) | Nur Referenz | [UNBEKANNT] |
| HTS221-Treiber (`HTS221_driver.c/.h`) | `firmware/third_party/st-mems/` (Quelle: `microsoft/devkit-sdk`, Commit `a026766…`, Pfad `AZ3166/src/libraries/Sensors/src/utility/`) | BSD-3-Clause, STMicroelectronics 2016, vollständiger Kopf | **Übernommen** (2026-12-15), in den Build von `phase2.elf` eingebunden (`firmware/cmake/phase2.cmake`). Details `NOTICE.md` | [BEWIESEN] (Kopf und Hashes) |
| LSM6DSL-Treiber (`LSM6DSL_acc_gyro_driver.c/.h`) | `firmware/third_party/st-mems/` (gleiche Quelle) | BSD-3-Clause, STMicroelectronics 2016, vollständiger Kopf | **Übernommen** (2026-12-15), in den Build von `phase2.elf` eingebunden (`firmware/cmake/phase2.cmake`). Details `NOTICE.md` | [BEWIESEN] (Kopf und Hashes) |
| LPS22HB-Treiber (`LPS22HB_driver.c/.h`) | Quelle `microsoft/devkit-sdk`, `AZ3166/src/libraries/Sensors/src/utility/` | Apache-2.0 (MXCHIP, Kopf mit Lizenzverweis) | **Geprüft, nicht übernommen** (Druckpfad vorerst nicht eingebunden). Bindet `mico.h` (MXCHIP-SDK) ein: `MicoI2cInitialize`, `MicoI2cFinalize`, `MicoI2cProbeDevice`, Typ `mico_i2c_device_t`, Konstante `MICO_I2C_NONE`, Logmakros `custom_log`/`custom_log_trace`, Include `mico_common.h`. Der Treiberkern nutzt nur `LPS22HB_io_write`/`LPS22HB_io_read`. Alternative: ST-Quelle `STMicroelectronics/lps22hb-pid` (GitHub-Metadaten BSD-3-Clause, `lps22hb_reg.c`/`.h` vorhanden, LICENSE-Volltext gelesen, Hashes in `st-mems/NOTICE.md`) | [BEWIESEN] (Lizenz, Symbole), Entscheidung offen |
| LIS2MDL-Treiber | Repo `microsoft/devkit-sdk`: nur `utility/lis2mdl_driver.h`, `.c` fehlt. **Quelle gefunden:** `STMicroelectronics/lis2mdl-pid` (Repo-Wurzel `LICENSE`, `lis2mdl_reg.c` 1482 Zeilen, `lis2mdl_reg.h` 556 Zeilen, Kopf „Copyright (c) 2021 STMicroelectronics“) | BSD-3-Clause (ST), Lizenz-Volltext gelesen (Copyright 2019 STMicroelectronics) | **Übernommen** (2026-12-15) nach `firmware/third_party/st-mems/`, in den Build von `phase2.elf` eingebunden (`firmware/cmake/phase2.cmake`). Register-API ohne MXCHIP-Abhängigkeit. Die Anbindung an die Phase-2-Logik ist erfolgt. Hashes (`lis2mdl_reg.c` `704e3da4…`, `lis2mdl_reg.h` `30eed2bd…`, `LICENSE-ST-lis2mdl-pid.txt` `b54f36a4…`) in `NOTICE.md` | [BEWIESEN] (Lizenz, Hashes) |
| OLED-Treiber (VGM128064) | Repo `microsoft/devkit-sdk`: `oled.h`, `oledfont.h`, `.c` fehlt | Apache-2.0 (MXCHIP, Kopf) | **Nicht übernommen**, unvollständig. Der Code ruft `ssd1306_Init` auf, dafür keine Quelle | [UNBEKANNT] |
| Microsoft-Repo-Lizenz (`LICENSE.txt`) | `microsoft/devkit-sdk` | MIT | Gilt für Microsoft-Dateien (`OledDisplay.cpp/.h`, nicht übernommen) | [BEWIESEN] |
| SSD1306-Treiber | `afiskon/stm32-ssd1306` (Commit 5499db3a7d6b0101bf8dd096347e6bd541c2ae5d, Ursprung 4ilo 2016), übernommen nach `firmware/third_party/ssd1306/` | MIT. Ursprung 4ilo: Copyright (c) 2016 Olivier Van den Eede (`LICENSE-4ilo.md`, Hash `c2d241de…`). Fassung afiskon: Copyright (c) 2018 Aleksander Alekseev (`LICENSE`, Hash `11bc96d0…`). Kette in `NOTICE.md` geschlossen | **Übernommen (ohne HAL), in den Build von `phase2.elf` eingebunden.** Patch: HAL-Aufrufe durch `ssd1306_port_reset`, `ssd1306_port_write_command`, `ssd1306_port_write_data`, `ssd1306_port_delay_ms` ersetzt. Schrift auf `Font_6x8` reduziert. Messung mit `--gc-sections`: 2506 B Flash, 1034 B RAM (`-Os`, Neumessung; erster Lauf 2508 B / 1032 B). Ohne gc: 8820 B. Port für das Board: `firmware/platform/stm32f412rg/ssd1306_port_i2c1.c`, in den Build von `phase2.elf` eingebunden (2 308 B Flash im Abbild, Messung DI-01, `-O3`). Details in `firmware/third_party/ssd1306/NOTICE.md` | [BEWIESEN] (Lizenz, Hashes), [BEWIESEN] (Link-Größe, Stub) |
| SSD1306-Ursprung | `4ilo/ssd1306-stm32HAL` | MIT, Copyright (c) 2016 Olivier Van den Eede (`LICENSE.md` vollständig gelesen, Volltext in `firmware/third_party/ssd1306/LICENSE-4ilo.md`) | Ursprung der Fassung, keine eigene Abhängigkeit | [BEWIESEN] |
| Arduino-C++-Wrapper (ST `*Sensor.cpp`, Microsoft `OledDisplay.cpp`) | `microsoft/devkit-sdk` | ST-BSD bzw. MS-MIT | **Verbindlich ausgeschlossen** für den Bare-Metal-Pfad: keine Übernahme, keine Abhängigkeit, kein Aufruf aus `firmware/`. Begründung: Der Pfad hat keine Arduino-Laufzeit, die Wrapper hängen an der Arduino-/SDK-Schicht. Festlegung 2026-12-15, die Dateien wurden nicht im Einzelnen gelesen | [BEWIESEN] (Festlegung) |

## 2a. Übernommen für den Netzbetrieb

| Komponente | Ort | Lizenz | Entscheidung | Status |
|---|---|---|---|---|
| lwIP 2.2.1 (IP, TCP, DHCP, DNS, MQTT-Client) | `firmware/third_party/lwip/`, Commit `77dcd25a…` | BSD-3-Clause | **Übernommen** (2026-12-16, ADR-03 Nachtrag). Zwei eigene Korrekturen in `mqtt.c`. Im Netz-Port von `phase2.elf` (`EDGE_NET_PORT=ON`), nicht im Standardabbild. Prüfsummen und Änderung: `NOTICE.md` | [BEWIESEN] (Lizenz, Hashes), auf dem Board ungetestet |

## 3. Build-Werkzeuge (Ubuntu-Pakete, installiert und geprüft, Stand DI-01/DI-02 2026-12-17)

Binutils 2.38 (GPL-3.0-or-later), CMake 3.22.1, Ninja 1.10.1, Make 4.3 und OpenOCD 0.11.0 sind am Paket belegt. Die Lizenz des Compilers und der Laufzeitobjekte ist in `docs/compliance/laufzeit-lizenzen.md` beschrieben. Offen bleiben `stlink-tools` und `dfu-util` (Installation nicht erhoben).

| Komponente | Version (Candidate) | Lizenz | Entscheidung | Status |
|---|---|---|---|---|
| gcc-arm-none-eabi | heute 15:14.2.rel1-1, geprüft an 15:10.3-2021.07-4 | Compiler: GPL-3.0-oder-neuer; Startobjekte `crtbegin.o`, `crti.o`, `crtn.o` mit GCC Runtime Library Exception 3.1 (Quelle der Arm-Version 10.3.1 gelesen, bytegleich zu GCC 10.3.0). Das Paket-Lizenzblatt deckt nur die Paketierung | Werkzeug, nicht im Firmware-Binary, ausgenommen die Startobjekte (168 B). Einzelnachweis: `docs/compliance/laufzeit-lizenzen.md` | [BEWIESEN] für die Quellen, [PLAUSIBEL] für die kompilierten Objekte (nicht verglichen) |
| libnewlib-arm-none-eabi | heute 4.5.0.20241231-1 (12 Objekte, 2 601 B, siehe `docs/compliance/laufzeit-lizenzen.md`, Abschnitt 7), davor 3.3.0-1.3 | BSD-artig (9 Objekte im Abbild geprüft); `_ctype_` mit vier Bedingungen (Werbeklausel, vorsorglich erfüllt) | 9 Objekte im Abbild (2 261 B), Texte in `THIRD-PARTY-NOTICES`. Quellpaket `newlib` 3.3.0-1.3: zwei Debian-Patches, keiner berührt die 9 Quelldateien. Kompilierte Objekte nicht verglichen | [BEWIESEN] für Quelltextköpfe, [UNBEKANNT] für den Binärvergleich |
| cmake | 3.22.1-1ubuntu1.22.04.2 | BSD-3-Clause (aus Kenntnis) | Werkzeug | [PLAUSIBEL] |
| ninja-build | 1.10.1-1 | Apache-2.0 (aus Kenntnis) | Werkzeug | [PLAUSIBEL] |
| openocd | 0.11.0-1 | GPL-2.0-or-later (aus Kenntnis) | Werkzeug, nicht im Firmware-Binary | [PLAUSIBEL] |
| stlink-tools | 1.7.0+ds-1 | BSD-3-clause laut Debian-Lizenzblatt (Stand 2026-12-17, `docs/compliance/werkzeuge-und-build.md`) | Werkzeug, installiert, im Projekt nicht benutzt, nicht im Firmware-Binary | [BEWIESEN] (Lizenzblatt) |
| dfu-util | 0.9-1 | GPL-2.0+ (11 Einträge) und LGPL-3 (2 Einträge) laut Debian-Lizenzblatt | Werkzeug, Fallback, installiert, im Projekt nicht benutzt, nicht im Firmware-Binary | [BEWIESEN] (Lizenzblatt) |

## 4. Test-Werkzeuge

| Komponente | Lizenz | Entscheidung | Status |
|---|---|---|---|
| Mosquitto (nur Testbroker in Phase 4, nicht installiert) | EPL-2.0 / EDL-1.0 (aus Kenntnis) | nur nach separater Freigabe | [PLAUSIBEL] |

## 5. Daten

| Komponente | Lizenz | Entscheidung | Status |
|---|---|---|---|
| Common Voice (deutsch), optional für Negativdaten | CC0 laut Projektangabe, nicht geprüft | Vor Nutzung Lizenz am Datensatz selbst prüfen | [UNBEKANNT] |
| Eigene Keyword-Aufnahmen | eigen | Einwilligung der Sprecher dokumentieren | [BEWIESEN] (Vorgabe) |

## 6. Regeln

- Lizenz vor Einsatz prüfen und hier eintragen.
- Versionen fixieren, Paketversion oder Hash festhalten.
- Keine Azure- oder Cloud-Abhängigkeit.
- Binärdateien (Firmware, vorkompilierte Libs) nur nach ausdrücklicher Lizenzfreigabe.
