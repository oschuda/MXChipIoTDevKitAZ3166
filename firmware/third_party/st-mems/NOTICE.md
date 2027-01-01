# Fremde Treiberquellen: STMicroelectronics MEMS (HTS221, LSM6DSL, LIS2MDL)

**Stand:** 2027-01-01, im Betrieb am Board seit Dezember 2026. Display und Luftdruck laufen seit 0.10.0 und 0.12.0 mit eigenen Treibern, nicht mit den unten geprüften Quellen. Übriger Text vom 2026-12-17 (Status aktualisiert; Herkunft und Messungen vom 2026-12-15) · **Status:** HTS221, LSM6DSL und LIS2MDL sind übernommen und in den Build von `phase2.elf` eingebunden (`firmware/cmake/phase2.cmake`). LPS22HB ist geprüft, aber nicht übernommen. Lizenz BSD-3-Clause, Hinweise für die Weitergabe in `THIRD-PARTY-NOTICES`.

## Herkunft

- Repository: `microsoft/devkit-sdk` (GitHub), Commit `a02676631eb7ca70a71cdd182d47aac0843b069a` (Stand des Abrufs 2026-12-15).
- Quellpfade im Repo:
  - `AZ3166/src/libraries/Sensors/src/utility/HTS221_driver.c` und `.h`
  - `AZ3166/src/libraries/Sensors/src/utility/LSM6DSL_acc_gyro_driver.c` und `.h`
- Unverändert übernommen. Keine Änderungen am Inhalt. **Ausnahme:** Die Anpassung für den Kandidaten „Variante B“ (siehe Abschnitt „Anpassung Variante B“ unten) ist nur in einer Scratch-Kopie vorhanden. Der Repo-Pfad ist nicht verändert.

## Lizenz

Die Dateien tragen den Lizenzkopf von STMicroelectronics mit der BSD-3-Clause-Klausel (drei Bedingungen, inkl. „Neither the name of STMicroelectronics …“). Der Kopf ist in jeder Datei vollständig enthalten. Lizenz laut ADR-08, Regel 2: permissiv, erlaubt. Pflicht bei Weitergabe: Copyright-Hinweis und Lizenztext beibehalten.

| Datei | SHA-256 | Lizenz (Kopf) |
|---|---|---|
| `HTS221_driver.c` | `bfacef808c36bdb22ad3ecafdbb28a676cee735402679bf913549adbaa33374c` | BSD-3-Clause, STMicroelectronics 2016 |
| `HTS221_driver.h` | `ec5cee97349d31f072fbaf4dd4d5cc3726da889ebe9adc0d07089bd55450090e` (geändert, Variante B, Originalhash `dbf08e37…`) | BSD-3-Clause, STMicroelectronics 2016 |
| `LSM6DSL_acc_gyro_driver.c` | `63aa48612cf9be87a3ff80e9a7d9184a2b33182b94a987adea13a87a6e6c88c2` | BSD-3-Clause, STMicroelectronics 2016 |
| `LSM6DSL_acc_gyro_driver.h` | `e28bfc097a374aedb7ecbb2ff2bfc793ba9e6e2e1162f9f86624b1e52750a6f4` | BSD-3-Clause, STMicroelectronics 2016 |

## Prüfung und Messung (2026-12-15)

- Kompilierung auf dem Pi mit `arm-none-eabi-gcc` 10.3.1, `-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -Os -ffunction-sections -fdata-sections -Wall -Wextra`: rc=0, keine Warnungen.
- Größe der Objekte (`arm-none-eabi-size`, nicht gelinkt, Gesamtgröße ohne GC):

| Objekt | text (Flash) | data | bss (statisches RAM) |
|---|---|---|---|
| `HTS221_driver.o` | 2645 B | 0 | 0 |
| `LSM6DSL_acc_gyro_driver.o` | 13302 B | 0 | 0 |

- Statischer RAM-Bedarf der beiden Treiber: 0 B. Stack-Bedarf zur Laufzeit ungemessen.
- Flash-Bedarf vor dem Linken: ca. 16 KB. Nach dem Linken mit `--gc-sections` kleiner, weil nur benutzte Funktionen bleiben. Die Grenze Sektor 0 (16 KB, G5) ist damit relevant, sobald beide Treiber eingebunden werden.

## Anpassung Variante B (im Repo-Pfad übernommen, Freigabe Bündel Abschnitt 2.33)

- **Datei:** `HTS221_driver.h`, Zeile 49.
- **Änderung:** `#define USE_FULL_ASSERT_HTS221` ist auskommentiert (`// Variante B (Kandidat): deaktiviert, siehe NOTICE.md. #define USE_FULL_ASSERT_HTS221`). Sonst ist die Datei identisch zur Herkunft.
- **Grund:** Mit aktivem Schalter ruft jeder `HTS221_assert_param`-Aufruf `HTS221_assert_failed` auf. Diese Funktion ruft `printf` auf und läuft bei einem Fehler in einer Endlosschleife. Die `printf`/stdio/malloc-Kette wiegt im Abbild 5 390 B (`docs/phase2-vorbereitung.md`, Abschnitt 2.19).
- **Status:** im Repo-Pfad `firmware/third_party/st-mems/HTS221_driver.h` übernommen. Der Schalter ist dort deaktiviert.
- **Hashes:** Original `dbf08e37…`, geändert `ec5cee97…` (Tabelle oben). `HTS221_driver.c` ist unverändert (`bfacef80…`).
- **Lizenz:** Die BSD-3-Clause-Pflichten (Copyright-Hinweis und Lizenztext) bleiben erhalten; der Lizenzkopf ist unverändert.

## Hinweise zur BSD-3-Clause-Pflicht (Abschnitt 2.33)

- Die Lizenzköpfe von `HTS221_driver.c/.h` und `LSM6DSL_acc_gyro_driver.c/.h` enthalten jeweils die drei BSD-Klauseln und den Haftungsausschluss. Sie sind im Quelltext belassen.
- `lis2mdl_reg.c/.h` enthalten im Quelltext keinen Lizenztext, sondern nur den Verweis auf `LICENSE-ST-lis2mdl-pid.txt`. Diese Datei liegt im selben Verzeichnis und ist mitzuliefern.
- Bei Weitergabe des Abbilds bleiben Copyright-Hinweis und Lizenztext erhalten. Eine Namensnennung von STMicroelectronics zur Werbung wird nicht abgeleitet (BSD-3, dritte Klausel).

## Nicht übernommen (Lizenz oder Portierung)

- `LPS22HB_driver.c`/`.h`: MXCHIP, Apache-2.0 (Kopf mit Verweis auf die Lizenz). Lizenz geklärt, aber der Quelltext bindet `mico.h` aus dem MXCHIP-SDK ein. Ohne Portierung nicht übernehmbar.
- `lis2mdl_driver.h` (Microsoft-Repo): nur Header, `.c` fehlt. Ersetzt durch die ST-Quelle unten.
- `oled.h`, `oledfont.h` (VGM128064, MXCHIP, Apache-2.0): die Treiber-`.c` fehlt im Repo. Der Code ruft `ssd1306_Init` auf, eine SSD1306-Quelle ist im Repo nicht enthalten. Klärung nötig.
- Arduino-C++-Wrapper (`HTS221Sensor.cpp` u. a., ST-BSD, und `OledDisplay.cpp`, Microsoft-MIT): an die Arduino-Schnittstelle gebunden, für den Bare-Metal-Pfad nicht geeignet.
- Microsoft-Lizenz des Repos: `LICENSE.txt`, MIT (Microsoft Corporation).

## LIS2MDL (Magnetometer), übernommen 2026-12-15

- Quelle: `STMicroelectronics/lis2mdl-pid` (GitHub, offizielles ST-Repo, BSD-3-Clause). Im Repo `STMicroelectronics/STMems_Standard_C_drivers` ist es als Submodul eingebunden (`lis2mdl_STdC/driver`).
- Dateien: `lis2mdl_reg.c` (1482 Zeilen), `lis2mdl_reg.h` (556 Zeilen), Lizenz als `LICENSE-ST-lis2mdl-pid.txt`.
- Kopf: „Copyright (c) 2021 STMicroelectronics“, Verweis auf die Lizenzdatei im Wurzelverzeichnis. Die Lizenzdatei wurde vollständig gelesen: BSD-3-Clause, Copyright (c) 2019 STMicroelectronics.
- Unverändert übernommen. Die Register-API hat keine MXCHIP-Abhängigkeit (Includes nur `stdint.h`, `stddef.h`, `math.h`).

| Datei | SHA-256 |
|---|---|
| `lis2mdl_reg.c` | `704e3da485277cd554e88e67b3b0f92e6acc7cda8c671ccb50732e6dce19d0bb` |
| `lis2mdl_reg.h` | `30eed2bd94f28f0749c0207aaa6c8fc68cd783388e9047f1236d03f1110c4d3f` |
| `LICENSE-ST-lis2mdl-pid.txt` | `b54f36a43cf9b8f6292c8f0f3b4c267ebd59859587e0152c94305bc81dda68bc` |

- Einbindung: seit der Übernahme in `phase2.cmake` eingetragen und in die Phase-2-Logik eingebunden (Anteil im Abbild: HTS221, LSM6DSL, LIS2MDL zusammen 1 148 Byte Flash, Messung DI-01).
- Kompilierung im Gesamtlink (siehe `docs/phase2-vorbereitung.md`, Abschnitt 2.6): rc=0, 0 Warnungen bei `-O3`.

## LPS22HB (Druck), geprüft, **nicht** übernommen

- Quelle: `STMicroelectronics/lps22hb-pid` (GitHub, BSD-3-Clause). Dateien: `lps22hb_reg.c` (2293 Zeilen, SHA-256 `8b2de13befaef22f12ccee6cd2ea7c019aa5457f555ca02fb8545efaef52ba63`), `lps22hb_reg.h` (684 Zeilen, SHA-256 `f172df27161034aadd58a9290268340586490367bd22bc117f91ce0255c1565a`).
- Lizenztext `LICENSE` vollständig gelesen: BSD-3-Clause, Copyright (c) 2019 STMicroelectronics. Der Text ist byte-identisch mit der LIS2MDL-Lizenz (SHA-256 `b54f36a4…`).
- Kopf: „Copyright (c) 2021 STMicroelectronics“, Verweis auf die Lizenzdatei. Keine MICO-Abhängigkeit.
- **Nachtrag:** Seit Firmware 0.12.0 liest ein eigener Treiber den Sensor (`firmware/app/phase2/lps22.c`, nach dem Datenblatt). Die ST-Quelle bleibt ungenutzt.
- **Entscheidung für den Start von Phase 2 (überholt):** Der Druckpfad bleibt vorerst **nicht aktiv eingebunden**. Die Übernahme ist ein eigener Schritt nach Freigabe. Die MXCHIP-Variante (Apache-2.0, `mico.h`) wird nicht verwendet.

## Vollständiger Lizenztext für `lis2mdl_reg.c/.h` (BSD-3-Clause)

Dieser Text steht hier zusätzlich vollständig, damit er auch ohne die Datei `LICENSE-ST-lis2mdl-pid.txt` zur Hand ist. Die Datei `LICENSE-ST-lis2mdl-pid.txt` liegt seit 2026-12-17 im Repository (Ausnahmeregel in `.gitignore`). Wortlaut unverändert aus dem Herkunftsrepository `STMicroelectronics/lis2mdl-pid`, SHA-256 `b54f36a43cf9b8f6292c8f0f3b4c267ebd59859587e0152c94305bc81dda68bc`.

```text
BSD 3-Clause License

Copyright (c) 2019, STMicroelectronics
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

* Redistributions of source code must retain the above copyright notice, this
  list of conditions and the following disclaimer.

* Redistributions in binary form must reproduce the above copyright notice,
  this list of conditions and the following disclaimer in the documentation
  and/or other materials provided with the distribution.

* Neither the name of the copyright holder nor the names of its
  contributors may be used to endorse or promote products derived from
  this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```
