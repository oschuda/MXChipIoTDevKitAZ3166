# Fremder Treiber: SSD1306 (OLED 128×64), angepasst für Bare-Metal

**Stand:** 2026-12-17 (Status aktualisiert; Herkunft, Änderungen und Messungen vom 2026-12-15) · **Status:** in den Build von `phase2.elf` eingebunden (`firmware/cmake/phase2.cmake`, Port `firmware/platform/stm32f412rg/ssd1306_port_i2c1.c`). Lizenz MIT, Hinweise für die Weitergabe in `THIRD-PARTY-NOTICES`.

## Herkunft

- Repository: `afiskon/stm32-ssd1306` (GitHub), Commit `5499db3a7d6b0101bf8dd096347e6bd541c2ae5d` (Stand des Abrufs 2026-12-15), Ordner `ssd1306/`.
- Ursprung laut Kopf der Datei: 4ilo (Olivier Van den Eede), 2016. SPI-Unterstützung und Refactoring: Aleksander Alekseev (afiskon), 2018.
- **Kette der Herkunft (geschlossen, 2026-12-15):**
  1. **Ursprung:** `4ilo/ssd1306-stm32HAL`, MIT License, Copyright (c) 2016 Olivier Van den Eede (ovde.be). Volltext `LICENSE.md` vom GitHub-Stand 2026-12-15, in diesem Ordner als `LICENSE-4ilo.md` beigelegt (SHA-256 `c2d241de…`).
  2. **Fassung in diesem Projekt:** `afiskon/stm32-ssd1306` (Commit `5499db3a…`), MIT License, Copyright (c) 2018 Aleksander Alekseev. Datei `LICENSE`, vollständig gelesen. Ihr SHA-256 `11bc96d0…` stimmt mit der Datei auf GitHub überein.
  3. **Eigene Anpassungen des Projekts:** HAL-Anbindung entfernt, Port-Schnittstelle `ssd1306_port.h` eingeführt, Schriftsatz auf `Font_6x8` reduziert, ungenutzte I²C-/SPI-/Pin-Makros entfernt. Details in der Änderungstabelle unten.
- Beide Copyright-Vermerke sind mitgeführt, weil die MIT-Lizenz sie in jeder Kopie verlangt. Die Kopfzeile in `ssd1306.h` nennt beide Ursprünge. Die frühere Unklarheit zum 4ilo-Copyright ist damit beseitigt.

## Änderungen gegenüber dem Upstream

Die HAL-Anbindung ist entfernt. Alles, was Hardware berührt, läuft jetzt über die Schnittstelle `ssd1306_port.h`:

| Datei | Änderung |
|---|---|
| `ssd1306.h` | HAL-Familienblock (`#include "stm32…_hal.h"`) entfernt, durch `#include "ssd1306_port.h"` ersetzt. Externe Deklarationen der HAL-Handles (`I2C_HandleTypeDef`, `SPI_HandleTypeDef`) entfernt. **Änderungen 2026-12-15:** (1) Ungenutzter I²C-Konfigurationsblock (`SSD1306_I2C_PORT`, `SSD1306_I2C_ADDR 0x3C`) entfernt, weil er der 4-Draht-Spur widersprach. (2) Ungenutzter SPI-/Pin-Block entfernt (`SSD1306_SPI_PORT hspi2`, `SSD1306_CS_*` PB12, `SSD1306_DC_*` PB14, `SSD1306_Reset_*` PA8). Die Pin-Werte stammen aus dem Upstream-Beispiel und sind durch das Board nicht belegt. Nachweis für beides: `grep` über `firmware/third_party/ssd1306/` ohne Verwendung, nach der Entfernung ohne Treffer. |
| `ssd1306.c` | Block mit `HAL_I2C_Mem_Write` und `HAL_SPI_Transmit` (I2C- und SPI-Zweig) ersetzt durch `ssd1306_port_reset`, `ssd1306_port_write_command`, `ssd1306_port_write_data`. `HAL_Delay(10)` und `HAL_Delay(100)` werden zu `ssd1306_port_delay_ms`. |
| `ssd1306_port.h` | **Neu, Projektdatei.** Schnittstelle, die das Projekt implementiert. |
| `ssd1306_conf.h` | **Neu, Projektdatei.** Nur Schrift `6x8` aktiv (21 Zeichen je Zeile bei 128 Pixeln, 8 Zeilen bei 64 Pixeln). |
| `ssd1306_fonts.c`/`.h` | **2026-12-31:** Alle Schriften außer `Font_6x8` entfernt, darunter `Font_16x15` (Roboto, Apache 2.0). Das Abbild ändert sich dadurch nicht. |

Nach der Änderung gibt es **keine** `HAL_*`-Symbole mehr im Link (geprüft). Die Bus-Art (I²C oder SPI) und die Pins sind **nicht** festgelegt. Sie gehören in die Port-Implementierung, die noch nicht existiert.

## Prüfung und Messung (2026-12-15, Pi, Toolchain 10.3.1)

- Übersetzung mit `-Os -ffunction-sections -fdata-sections -Wall -Wextra`: `ssd1306.c`, `ssd1306_fonts.c` ohne Warnungen.
- Testprogramm: `Init`, `Fill`, `SetCursor`, `WriteString` (4 Zeilen mit `Font_6x8`), `UpdateScreen`. Port-Stubs (ohne Hardware), nur für die Größenmessung.

| Messung | text (Flash) | bss (RAM) |
|---|---|---|
| Objekt `ssd1306.o` | 2358 B | 1030 B |
| Objekt `ssd1306_fonts.o` (nur 6x8) | 1532 B | 0 B |
| Link mit `--gc-sections`, Lauf vom 2026-12-15 (ursprünglich) | 2508 B | 1032 B |
| Link mit `--gc-sections`, Neumessung nach Entfernen des I²C-Blocks, `-Os` | **2506 B** | **1034 B** |
| Link mit `--gc-sections`, Neumessung, `-O2` | 2585 B | 1035 B |
| Vergleich: Upstream, alle Schriften, Objekte ohne gc | 21781 B (2424 + 19357) | 1030 B |

Die Neumessung weicht vom ursprünglichen Lauf um 2 B Text und +2 B bss ab. Die entfernten Makros werden nirgends verwendet und erzeugen keinen Code. Die Ursache der Abweichung ist nicht geklärt (vermutlich anderer Testaufbau beim ersten Lauf). Maßgeblich ist die Neumessung mit `-Os`. Beide Werte fließen in die Doku ein, bis der echte Link mit dem Board-Port vorliegt.

- Mit `--gc-sections` bleibt im Binary nur die Schrift `Font_6x8`. Die Arc-Funktionen (`sin`, `cos`) werden entfernt, ein Link ohne gc zieht sie und die Mathe-Bibliothek mit (8820 B), deshalb ist `--gc-sections` für diese Konfiguration Pflicht.

## Prüfsummen (SHA-256, Stand 2026-12-15, nach allen Änderungen)

| Datei | SHA-256 |
|---|---|
| `LICENSE` | `11bc96d007fc60c60997a1f79e680647d6f29d5cee583d241e4e72b114658c57` |
| `LICENSE-4ilo.md` | `c2d241de784326ad14e64fbe233b16248178152ddaab76cc1cd139e8e9adc6ec` |
| `ssd1306.c` | `cd41a8a869d025bc50c2349f248f4ea14f3779d07d114c7bef894b118c727bd1` |
| `ssd1306.h` | `cef67090667a61e2c72870719f473123d9b71ee63cd0024fa5ed65a42447b950` |
| `ssd1306_fonts.c` | `19c8f659700ccadfd427c6ec8491e67c4dd2a23a6b44cbba1323b0092973a1d0` |
| `ssd1306_fonts.h` | `3ebe1d0e617b1153c79d73cf310a46f392607f087eea9833efa1409776cb71b9` |
| `ssd1306_conf.h` | `05b7edf714a14e572fc4d33d8c3c6853465afab8ce9963923a907e023956a100` |
| `ssd1306_port.h` | `89795b4d307d3d99632c10c3a793b5f92cbd7a5276f14e6554e000e417689fb0` |

Der Hash von `ssd1306.h` hat sich durch die Entfernung des I²C- und des SPI-/Pin-Blocks geändert (ursprünglich `6b2adebc…`, nach dem I²C-Schritt `e4daf68c…`). `ssd1306_fonts.c` und `ssd1306_fonts.h` haben seit dem Entfernen der ungenutzten Schriften neue Hashes. Die übrigen sind gegenüber der Übernahme unverändert.

## Stand der Einbindung (aktualisiert 2026-12-17)

Die früheren Punkte „nicht in den Build eingebunden“ und „Port-Implementierung fehlt“ gelten nicht mehr:

- **Im Build:** `ssd1306.c` und `ssd1306_fonts.c` (nur `Font_6x8`) werden in `phase2.elf` übersetzt und gelinkt. Anteil im Netzabbild und im Board-Stand je 2 308 Byte Flash (Messung DI-01, `--gc-sections`, `-O3`). Die Zahlen oben (`-Os`, 2 506 B) stammen von der Erstmessung und sind nicht vergleichbar.
- **Port:** `ssd1306_port_i2c1.c` implementiert die vier Funktionen aus `ssd1306_port.h` über I²C1.
- **Nicht in diesem Schritt geprüft:** Verhalten am Display und Stack-Watermark auf dem Board. Maßgeblich sind die Messberichte in `docs/phase2-vorbereitung.md`.
- **Herkunft der Schrift:** Die Datei `ssd1306_fonts.c` trägt keinen eigenen Herkunftsvermerk. Die Zeichenformen von `Font_6x8` sind in dieser Untersuchung nicht auf eine ältere Quelle zurückgeführt (offen, DI-02 F11). Die Lizenz der Lieferung ist MIT.
- Das Release-Abbild und die Hintergrunddienste sind von dieser Aktualisierung nicht berührt (reine Textänderung).
