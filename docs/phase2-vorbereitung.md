# Phase 2: Vorbereitung (freigegeben)

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Arbeitsprotokoll vom Dezember 2026. Überholt sind vor allem: ThreadX ab Messstufe S3 (es blieb bei Bare Metal), der fremde Displaytreiber (seit 0.10.0 ein eigener), die Sperre des WLAN-Pfads und alle Größenangaben. Heutiger Stand: [README](../README.md) und [Evidenzregister](evidenz.md), [Speicherbudget](speicherbudget.md). Der Text bleibt als Nachweis unverändert.

**Stand:** 2026-12-15
**Status:** **Freigegeben durch Nutzerentscheidung 2026-12-15.** E-071 gilt nach dem geänderten Kriterium als bestanden, Phase-1-Abnahme erfolgt. E-065 (Passwortrotation) ist bis Projektabschluss zurückgestellt, das trägt die Freigabe. Vor jeder Firmware-Änderung am Board: D8 (ST-Treiber-Lizenzen) prüfen. Gate-Bedingungen: `docs/adr/gate-entscheidungen.md`, Abschnitt 3.

Dieses Dokument ist eine reine Vorbereitung. Es enthält keinen Code, keinen Build und keinen Schreibzugriff aufs Board. `<dienst-A>` (<PID-A>) und `<dienst-B>` (<PID-B>) bleiben unberührt.

## 0. Grundlagen (entschieden)

| Punkt | Festlegung | Quelle |
|---|---|---|
| Laufzeitmodell | Phase 1 bare-metal, ThreadX ab Messstufe S3 (unter Vorbehalt) | D4, ADR-01 |
| SRAM-Budget | 128 KB Linker-Budget (131 072 B), Reserve 10 % = 12,8 KB (13 107 B) | D2, Linker `RAM` |
| Stack-Reserve | 8 KB, im Linker per `_stack_reserve` und `ASSERT` erzwungen | `firmware/platform/stm32f412rg/` Linker |
| Nutzbares Budget | 128 KB − 12,8 KB = **115,2 KB** (117 965 B) | Rechnung |
| Lizenz eigener Code | MIT, öffentlich (seit 2026-12-17; früher proprietär, intern) | D6, ADR-08 E1 |
| WLAN-Pfad | gesperrt, bis die Lizenz der Binärdateien geklärt ist (D7, ADR-08 Regel 5) | D7 |
| Lizenzprüfung ST-Treiber | vor Übernahme ins Repo | D8 |

## 1. Ruhige Sensor-Rotation und Edge-Node-Grundgerüst (Vorschlag)

**Bestätigt durch den Nutzer (2026-12-14):** Die Sensoren werden nacheinander in festen, ruhigen Zeitfenstern abgefragt, z. B. im 3-Sekunden-Takt, ohne hektisches Polling. Kein einzelner Lesevorgang darf den Gesamtablauf unbegrenzt blockieren. Bei Ausfall oder Verzögerung läuft das System mit Timeout weiter.

**Grundgerüst (Phase 2, Messstufe S2):**
- Superloop mit festem Zeitraster, getrieben vom SysTick (1 kHz, siehe `firmware/platform/stm32f412rg/system_clock.cpp`).
- Jeder Sensor ist ein Slot mit eigenem Intervall, eigener Diagnose und einem Fehlerzähler.
- Ein Slot hat ein festes Zeitbudget (Timeout). Überschreitet ein Lesevorgang es, wird er abgebrochen, als Fehler gezählt, und der Ablauf läuft mit dem nächsten Slot weiter. Das passiert nicht im Interrupt. Ein hängender Sensor darf die Rotation nicht anhalten.
- Ereignisse gehen in einen Dispatcher. Sensorik ruft das Netzwerk nicht direkt auf (PROJEKTPLAN Abschnitt 6, „Keine direkten Aufrufe zwischen Sensorik und Netzwerk“).
- Netzwerk und MQTT laufen in einem eigenen Slot. Sie dürfen den Sensorpfad nicht blockieren (PROJEKTPLAN, Qualitätsziel „Keine Blockierung von Sensor- oder Audiopfad durch Netzwerk“).

**Rotation im 3-Sekunden-Rahmen (Startwerte zur Prüfung, keine Messung):**

| Reihenfolge | Sensor | Messgröße | Zeitfenster im Rahmen (Start) | Timeout je Lesevorgang (Start) | Bus |
|---|---|---|---|---|---|
| 1 | HTS221 | Temperatur, Feuchte | 0,00 s | 200 ms | I²C |
| 2 | LPS22HB | Luftdruck | 0,75 s | 200 ms | I²C |
| 3 | LSM6DSL | Beschleunigung, Gyro | 1,50 s | 200 ms | I²C |
| 4 | LIS2MDL | Magnetometer | 2,25 s | 200 ms | I²C |

Der Rahmen ist 3 s lang. Jeder Sensor erhält einen festen Platz darin. Die Zeitfenster und Timeouts sind Startwerte. Der Nutzer legt sie nach der ersten Messung fest. Die I²C-Adressen und Kalibrierwerte sind bei Phase 2 Arbeitspaket 1 und 2 zu prüfen [UNBEKANNT].

**Arbeitspakete (aus PROJEKTPLAN Phase 2, Reihenfolge übernommen):**
1. HTS221, LPS22HB
2. LSM6DSL, LIS2MDL
3. OLED (Init, Framebuffer, Zeichen)
4. LEDs, Tasten (Entprellung)
5. NAU88C10 (Codec, Mikrofonpfad)
6. IR-Sender, Motor-Ausgang (nur Grundfunktion)

**Abnahme Phase 2:** Alle Komponenten sind am echten Board ansprechbar, jeder Treiber liefert Diagnosewerte (PROJEKTPLAN).

## 2. SRAM-Reserve und Messstufen

### 2.1 Rechnung mit den vorhandenen Werten

Werte aus `docs/speicherbudget.md` (Netzwerk, Audio und Diagnose sind Schätzungen, siehe dort).

| Verbraucher | Wert | Status |
|---|---|---|
| Netzwerkpfad (NetX-Pakete, IP, ARP) | ≈ 47 KB | [PLAUSIBEL] |
| Audio-Ringpuffer, 16 kHz, 1 s | 32 KB | [PLAUSIBEL] |
| Audio-Frames, Doppelpuffer | 1,3 KB | [PLAUSIBEL] |
| OLED-Framebuffer | 1 KB | [BEWIESEN] (Rechnung) |
| MQTT-Puffer | 2 KB | [PLAUSIBEL] |
| Sensor-Historie | < 2 KB | [PLAUSIBEL] |
| Diagnose-Ringpuffer | 4 KB | [UNBEKANNT] |
| **Summe der bekannten Werte** | **≈ 89,3 KB** | |
| Stack (Reserve, Linker) | 8 KB | [BEWIESEN] (Linker) |
| **Summe mit Stack** | **≈ 97,3 KB** | |
| Noch frei bis 115,2 KB (nutzbares Budget) | **≈ 17,9 KB** | Rechnung |

**Offen und nicht in der Summe:** KWS-Arbeitspuffer (modellabhängig, [UNBEKANNT]) und WICED-Laufzeitpuffer (nicht gelesen, [UNBEKANNT]). Wenn beide zusammen mehr als etwa 17,9 KB brauchen, wird die Reserve angegriffen.

### 2.2 Zwei Grenzen, getrennt geführt (Nutzerentscheidung 2026-12-14)

| Grenze | Wert | Herkunft | Rolle |
|---|---|---|---|
| Planungsbudget (10 % Reserve) | 115,2 KB | D2 | **Reguläres Planungsbudget** für alle Messungen in Phase 2 |
| Revisionsschwelle „Summe überschreitet 128 KB − 8 KB“ | 120 KB | ADR-01, Kriterium 2 | **Eigenständiges Kriterium** für die Revision von ADR-01 |

Die beiden Werte werden nicht vermischt. Das Planungsbudget steuert die Arbeit. Die 120-KB-Schwelle prüft ausschließlich, ob ADR-01 revidiert werden muss. Eine Überschreitung von 115,2 KB ohne Erreichen von 120 KB ist also kein Revisionsfall, muss aber als Planungsverletzung behandelt werden.

### 2.3 Revisionskriterium 1 (WLAN-Stack)

ADR-01 Kriterium 1: ThreadX, NetX Duo und WICED zusammen über 64 KB ohne Audio und KWS.

- Netzwerkpfad allein: ≈ 47 KB.
- Verbleibende Luft für den WICED-Laufzeitpuffer bis 64 KB: ≈ 17 KB.
- WICED-Laufzeitpuffer ist nicht gemessen. Liegt er über etwa 17 KB, löst Kriterium 1 die Revision aus.

Das ist eine Schätzung auf Basis unbelegter Werte [PLAUSIBEL]. Die Messung in S4 entscheidet.

### 2.4 Messung der Reserve

| Messung | Methode | Stufe | Nachweis |
|---|---|---|---|
| Statischer Speicher (.data + .bss) | `arm-none-eabi-size -B` nach jedem Build, `tools/build.sh` | S1 (erledigt: 40 B) | `build/<typ>/speicher-*.map.txt` |
| Verbrauch der Abschnitte | `.map`-Datei gegen `RAM 128K` | S2 | Map-Auszug in `docs/evidenz.md` |
| Stack-Watermark | Stack beim Start mit Muster `0xA5A5A5A5` füllen, Verbrauch nach Lauf an der Grenze ablesen. Die Funktion existiert noch nicht. | S2 | Eintrag in `docs/evidenz.md` |
| Stack-Watermark je Thread | wie oben, je Thread (ThreadX) | S3 | nach Freigabe |
| WICED-Laufzeitpuffer | nach Einbindung der Binärdateien | S4 | nur nach ADR-08 Einzelfreigabe |

**Prüfregel für jede Messung:** Die Summe aus statischem RAM, Stack-Watermark und den gemessenen Puffern muss unter dem Planungsbudget von 115,2 KB bleiben. Die Stack-Reserve von 8 KB ist darin enthalten. Zusätzlich wird Kriterium 2 (120 KB) separat geprüft, wie in 2.2 beschrieben. Ein Messwert ohne Nachweis (Befehl und Ausgabe) bleibt [PLAUSIBEL] oder [UNBEKANNT].

### 2.5 Messstufen S1 bis S4 (D1, übernommen)

| Stufe | Inhalt | Messung | Voraussetzung | Status |
|---|---|---|---|---|
| S1 | Grundgerüst bare-metal | statisch 40 B | keine | erledigt |
| S2 | Phase-2-Treiber | statisch und Stack-Watermark | Phase-2-Freigabe | teilweise: statische Stack-Analyse erledigt (Abschnitt 2.5), Watermark auf dem Board offen |
| S3 | ThreadX + NetX Duo ohne WICED | Teilwert zu Kriterium 1 und 3 | Freigabe, MIT-Quellen | offen |
| S4 | mit WICED | Kriterien 1 und 2 vollständig | ADR-08 Einzelfreigabe | offen, gesperrt |

## 3. Weitere Punkte vor Phase 2

- **Sektor-0-Grenze (G5):** `tools/flash.sh` schreibt nur Sektor 0 (16 KB). Die Treiber aus Phase 2 überschreiten das voraussichtlich. Das Schreibverfahren für größere Abbilder ist vor Phase 2 zu klären. Dafür ist eine eigene Freigabe nötig.
- **Passwort `<host-user>` (E-065):** bewusst bis Projektabschluss zurückgestellt (Nutzerentscheidung 2026-12-14). Das Kennwort bleibt unverändert, siehe G-8 in `gate-entscheidungen.md`.
- **Watchdog:** Der IWDG ist im Phase-1-Stand getestet (E-067). In Phase 2 darf er nur mit einer Fütterung aus der Hauptschleife aktiv bleiben. Die Fütterung darf nicht aus einem Sensorslot kommen, der hängen kann.
- **Fault-Ausgabe:** gebaut, nie ausgelöst (E-063). Vor Phase 2 einmal auslösen, damit die Ausgabe belegt ist.

## 4. Gate-Stand

| Bedingung | Stand |
|---|---|
| D1 bis D6 | entschieden (Gate-Datei) |
| D7, D8 | kein Gate |
| E-071: Kaltstart vor Ort | **nach geändertem Kriterium bestanden** (Nutzer 2026-12-15, Option b) |
| E-065: Passwortrotation `<host-user>` | **zurückgestellt bis Projektabschluss** (Nutzerentscheidung 2026-12-14). Gate-Wirkung für Phase 2 **bestätigt** (Nutzer 2026-12-15) |
| Phase-1-Abnahme | **erfolgt** (Nutzer 2026-12-15) |
| Grenzen 115,2 KB (Planung) / 120 KB (ADR-01, Kriterium 2) (2.2) | **entschieden**: getrennt geführt |
| Sensor-Rotation im 3-s-Rahmen mit Timeouts (1) | **bestätigt** (Startwerte zu messen) |

Phase 2 ist freigegeben (Nutzer 2026-12-15). Die Zurückstellung von E-065 trägt die Freigabe. Offen bleiben die Messungen S2 (Stack-Watermark) und die D8-Prüfung vor der ersten Änderung.

**D8-Befund (2026-12-15, Quellen aus `microsoft/devkit-sdk` abgerufen):**
- **Übernommen:** HTS221 und LSM6DSL (STMicroelectronics, BSD-3-Clause) nach `firmware/third_party/st-mems/`. Herkunft, Hashes und Lizenz in `NOTICE.md`. Nicht in den Build eingebunden.
- **SSD1306 (OLED), übernommen:** `afiskon/stm32-ssd1306`, MIT (LICENSE gelesen, Copyright 2018 Aleksander Alekseev, Ursprung 4ilo 2016). Lage: `firmware/third_party/ssd1306/`. Der Treiber ist ohne HAL: Reset, `WriteCommand`, `WriteData` und Delay laufen über `ssd1306_port.h`. Schrift reduziert auf `Font_6x8`. Messung mit `--gc-sections` (Link auf dem Pi, Stub-Port): 2506 B Flash, 1034 B RAM (`-Os`, Neumessung; erster Lauf 2508 B / 1032 B), keine `HAL_`-Symbole. Ohne gc: 8820 B. Offen: Port-Implementierung für das Board (Bus und Pins nicht bestätigt) und Stack-Messung.
- **Druckpfad (LPS22HB), vorerst nicht aktiv eingebunden:** MXCHIP-Variante (Apache-2.0) nicht verwendet, sie bindet `mico.h` ein. Geprüft wurde die ST-Quelle `lps22hb-pid` (BSD-3-Clause, Lizenztext vollständig gelesen, Hashes in `st-mems/NOTICE.md`). Übernahme ist ein eigener Schritt nach Freigabe. Ohne Druckwert ist der Phase-2-Umfang eingeschränkt.
- **LIS2MDL, übernommen (2026-12-15):** ST-Quelle `lis2mdl-pid`, BSD-3-Clause. Hashes und Lizenz in `st-mems/NOTICE.md`. Anbindung an die Phase-2-Logik ist ein eigener Schritt.
- **Ausgeschlossen:** Arduino-C++-Wrapper, verbindlich für den Bare-Metal-Pfad (Festlegung 2026-12-15).
- **Audio:** NAU88C10-Dateien (BSD-3) und Microsoft-Audioklasse (MIT) mit Lizenzkopf belegt, Übernahme noch nicht erfolgt.

**Speicher (2026-12-15):** Gemessen am Objekt, nicht gelinkt: HTS221 2645 B Flash, LSM6DSL 13302 B Flash, RAM (data und bss) je 0 B. Der Stack ist ungemessen. Die Rechnung aus Abschnitt 2 bleibt der Stand: bekannte Werte ca. 89,3 KB, mit Stack ca. 97,3 KB, Restbudget ca. 17,9 KB bis 115,2 KB. KWS und WICED-Puffer sind weiterhin ungemessen. Die beiden Treiber belegen kein statisches RAM, aber rund 16 KB Flash vor dem Linken. Damit wird die Sektor-0-Grenze (G5) relevant, sobald sie eingebunden werden.

**Zusammenfassung 2026-12-15 (Objektgrößen, nicht gelinkt):**

| Komponente | Flash (text inkl. Schriften) | RAM (bss) | Status |
|---|---|---|---|
| HTS221 | 2645 B | 0 B | übernommen, nicht im Build |
| LSM6DSL | 13302 B | 0 B | übernommen, nicht im Build |
| SSD1306 (Kandidat, Stub-Build, alle Schriften) | 21781 B (2424 + 19357) | 1030 B | nicht übernommen, HAL-Portierung nötig |
| **Summe Treiber** | **37728 B ≈ 36,8 KB** | **≈ 1,0 KB** | |

- **Sektor-0-Grenze (G5):** 16 384 B. Die Summe der Treiber liegt vor dem Linken rund 21 KB darüber. Ein Linker mit `--gc-sections` entfernt ungenutzte Funktionen, und ein reduzierter Schriftsatz verkleinert die Schriftdaten deutlich. Beides ist nicht gemessen. Das Schreibverfahren mit nur Sektor 0 (`tools/flash.sh`) reicht für dieses Abbild nicht mehr aus.
- **RAM:** Die 1 KB für den OLED-Puffer ist im Speicherbudget schon enthalten (1 KB Framebuffer). Die gemessenen 1030 B ändern das Restbudget daher praktisch nicht: ca. 17,9 KB bis 115,2 KB, ohne Stack-Messung, KWS und WICED.
- **Nicht gemessen:** echter Link mit HAL, Stack-Watermark auf dem Board, KWS, WICED, LPS22HB (geprüft, nicht übernommen). Die Stub-Messung gilt als Richtwert.

### 2.5 Stack-Messung (statisch, Stand 2026-12-15)

Methode: `arm-none-eabi-gcc` 10.3.1 auf dem Pi mit `-mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -O2 -fstack-usage`. Alle Frames sind statisch (keine dynamischen Allokationen). Die längste Aufrufkette wurde aus dem Disassembly (`objdump -d`) der gelinkten Objekte berechnet (`--gc-sections`). Die Port-Callbacks sind Stubs mit 0 B Frame. Die Werte sind Untergrenzen für die Treiberketten, nicht für das Board.

| Pfad | Längste Kette | Bemerkung |
|---|---|---|
| Sensor-Rotation (HTS221 Messung, LSM6DSL Beschleunigung/Gyro) | 96 B inkl. Test-`main` | Kette über `HTS221_Get_Temperature` |
| OLED-Anzeige (`WriteString` → `WriteChar` → `DrawPixel`) | 148 B inkl. Test-`main` | `ssd1306_UpdateScreen` 16 B |
| Gesamt, sequentiell gemäß Schleife | höchstens 148 B | keine Verschachtelung der beiden Pfade angenommen |

Vergleich mit der Reserve: 8 KB Stack-Reserve (`_stack_reserve`) gegenüber 148 B gemessen. Der Watermark-Wert auf dem Board fehlt weiterhin (S2). Hinzu kommen noch nicht gemessene Anteile: echte I²C/SPI-Callbacks (Frame unbekannt), die Interrupt-Rahmen (Richtwert ca. 104 B mit FPU-Stacking, nicht gemessen), LPS22HB und LIS2MDL, KWS und WICED. Die 8 KB bleiben daher im Planungsbudget (D2). Die Messung zeigt, dass sie für die gemessenen Pfade weit überdimensioniert ist.

Belegt durch: Compile-Ausgabe mit 0 Warnungen (7 Objekte, rc=0), `.su`-Dateien im Pi-Ordner `~/edgenode/scratch-stack/O2` (nach Sicherung der Werte am 2026-12-15 gelöscht), Analyse-Skript mit der Ausgabe oben. Die Tabellenwerte sind das Protokoll der Messung.

### 2.6 Gesamtlink, Option A (Stand 2026-12-15)

Zweck: die Rechnung aus 2.4 gegen echte Linkwerte prüfen. Es wurde nichts geflasht. Alles lief in einem Scratch-Ordner auf dem Pi (`~/edgenode-gesamt`, nach der Messung gelöscht).

| Messung | text (Flash) | data | bss (RAM) | Binärabbild |
|---|---|---|---|---|
| Basis: Release-Quellen, CMake/Ninja, `-O3`, `--gc-sections` | 3160 B | 0 | 40 B | 3160 B, SHA-256 `736c657a…` (identisch mit dem Board-Abbild) |
| Gesamt: Release + HTS221, LSM6DSL, LIS2MDL, SSD1306 mit `Font_6x8`, Port-Stub, Referenzobjekt (`-u drivers_reference`) | 7984 B | 0 | 1072 B | **7988 B** |

- **Sektor 0 (G5):** 7988 B von 16 384 B belegt, 8396 B frei (rund 51 %). Option A bleibt haltbar. Die Rechnung aus 2.4 (ca. 8 KB) ist durch den echten Link bestätigt.
- **RAM:** statisch 1072 B (bss, davon 1032 B OLED-Puffer) plus Stack-Reserve 8192 B = 9264 B. Das liegt bei rund 7,9 % des Planungsbudgets 115,2 KB. Die Revisionsschwelle 120 KB (ADR-01, Kriterium 2) wird separat geprüft und ist ebenfalls eingehalten. Der Link selbst prüft `_ebss + _stack_reserve <= _estack` und war erfolgreich.
- **Bewertung für das Gesamtbudget:** Die übrigen Blöcke (Netz ca. 47 KB, Audio-Ring 32 KB, Rahmen, MQTT, Diagnose) sind nicht in diesem Link enthalten und bleiben Schätzungen. Die Summe aus 2.4 (ca. 97 KB mit Stack) ändert sich durch die gemessenen Werte praktisch nicht.
- **HAL-Symbole im Link:** 0. Treiber-Symbole im Link: 23.
- **Grenzen der Messung:**
  - Das Referenzobjekt ruft die Treiber mit Stub-Callbacks auf (0 B). Die echten Bus-Callbacks sind noch nicht implementiert und können Flash und Stack nachträglich erhöhen.
  - `ssd1306_port.h` ist ein Stub. Die Implementierung wartet auf den Schaltplan.
  - Netz, MQTT, Audio, KWS und WICED sind nicht enthalten. Der Wert ist eine untere Grenze für die Gesamt-Firmware, nicht deren Endgröße.
  - Die Basis wurde zusätzlich mit einem eigenen Link (`g++`, eigene Map) neu gelinkt. Das Ergebnis war gleich groß (3160 B), aber mit anderem Hash. Maßgeblich ist der CMake-Build, der das Board-Abbild reproduziert.
- **Einbindung der LIS2MDL-Quelle:** Der Gesamtlink kompiliert die Datei mit rc=0 und 0 Warnungen. Die Einbindung in die Phase-2-Logik ist ein eigener Schritt.

### 2.7 Bus-Callbacks als Mess-Stub (Stand 2026-12-15)

Freigegeben als klar markierter Stub im Mess- und Testpfad. Ordner `tests/measure/` (nicht in CMake, nicht im Release-Build). Es gibt darin keine Pins, Bus-Adressen oder Board-Annahmen. Die Produktions-Port-Schicht (`ssd1306_port.h`, Sensor-Port) bleibt offen, bis der Schaltplan vorliegt.

- Callbacks mit den echten Signaturen: `HTS221_io_write/read`, `LSM6DSL_io_write/read`, LIS2MDL über `stmdev_ctx_t.write_reg/read_reg`. Alle leiten an `sensor_mstub_xfer` weiter. Diese Funktion ist eine leere Schleife ohne Hardware.
- Der Gesamtlink wurde mit denselben Quellen neu gebaut, auf dem Pi in einem Scratch-Ordner (danach gelöscht).

| Messung | text (Flash) | bss (RAM) | Binärabbild | Sektor 0 frei |
|---|---|---|---|---|
| Gesamt ohne Bus-Callbacks (2.6) | 7984 B | 1072 B | 7988 B | 8396 B |
| Gesamt mit Mess-Stub-Callbacks (2.7) | 8280 B | 1072 B | **8284 B** | **8100 B** (rund 49 %) |

- **HAL-Symbole:** 0. Mess-Stub-Symbole im Link: 2 (`mstub_lis_read`, `mstub_lis_write`). `sensor_mstub_xfer` ist bei `-O3` in die HTS221- und LSM6DSL-Callbacks eingeschmolzen (gleiche Übersetzungseinheit). Die Stack-Ketten unten sind deshalb die kombinierten Frames.
- **Stack-Ketten** (statisch, aus `-fstack-usage` und Disassembly, `-O3`):

| Pfad | Längste Kette | Bemerkung |
|---|---|---|
| OLED-Anzeige (`WriteString` → `WriteChar`) | 104 B | höchster echter Treiberpfad |
| HTS221 Messung (`Get_Measurement` → `Get_Humidity` → `io_read`) | 80 B | |
| LSM6DSL Beschleunigung/Gyro (→ `io_read`) | 56 B je Aufruf | |
| LIS2MDL (`magnetic_raw_get` → `read_reg`, Callback über Funktionszeiger) | 20 B + 16 B Callback = 36 B | Funktionszeiger sind im Graph nicht sichtbar, daher konservativ addiert |
| Referenzaufruf `drivers_reference` (nur Messharness, kein Produktionscode) | 184 B | enthält 80 B eigene Locals des Harness |

- **Bewertung:** Die höchste echte Kette liegt bei 104 B. Mit der Stub-Callback-Ebene bleibt sie unter 200 B. Gegenüber der 8-KB-Reserve ist das vernachlässigbar. Die Planung (D2, 115,2 KB) und die Schwelle (120 KB, ADR-01 Kriterium 2) bleiben unverändert.
- **Nicht gemessen:** der Stack einer echten Bus-Funktion (HAL-Aufruf oder eigene Transfer-Routine, je nach Schaltplan) und Interrupt-Rahmen (Richtwert ca. 104 B mit FPU-Stacking). Beides gehört zur Produktions-Port-Schicht, sobald der Schaltplan vorliegt.

### 2.8 Pin- und Bus-Lage nach Quellenprüfung (Stand 2026-12-15)

Die Prüfung nutzt die Quellen des MXCHIP-SDK (`microsoft/devkit-sdk`, Commit `a026766…`) und die Repo-Doku. Ein Schaltplan liegt nicht vor. Jede Zuordnung unten ist deshalb als Quellenaussage gekennzeichnet.

| Teil | Stand | Beleg | Offen |
|---|---|---|---|
| Sensorbus I²C1 | PB8 (SCL), PB9 (SDA) | [BEWIESEN] als SDK-Quellenaussage: `PinNames.h` (`I2C_SCL`, `I2C_SDA`), `BoardInit.ino` (`DevI2C(D14, D15)`) | Schaltplan-Abgleich. Welche Sensoren am Board auf diesem Bus liegen. |
| Sensor LPS22HB (I²C 0x5C) | Adresse aus dem ST-Treiber/SDK-Konfiguration | [BEWIESEN] als Quellenaussage | Start-Phase ohne Druckpfad (siehe 2.7). |
| Sensoren HTS221 (0x5F), LSM6DSL (0x6A), LIS2MDL (0x1E) | Adressen aus [PLAUSIBEL], Herkunft Datenblatt | [PLAUSIBEL] | Adresse hängt vom Strap-Pin am Sensor ab. Am Board nicht belegt. |
| OLED: Bus-Typ, `DC`, `CS`, `SCLK`, `SDIN`, `RST` | nicht festgelegt | [UNBEKANNT]. `oled.h` nennt nur Makronamen, Vorgabe `MICO_GPIO_NONE`. Im SDK-Ausschnitt ist keine Zuordnung zu finden. | Alle Pins und die Board-Zuordnung. `RST` ist in `oled.h` nicht beschaltet (leere Makros). |
| Arduino-Vorgaben (`D4`, `D5`, `CS`) | `D4 = PB_10`, `D5 = PC_13` | [BEWIESEN] als Quellenaussage. `PC_13` ist laut `PinNames.h` die Benutzer-LED (`LED3`). | Nicht als OLED- oder Sensorpin übernehmen. Nur Hinweis für Konflikte. |

**Konsequenz für `ssd1306_port.h`:** bleibt offen. Die Pins können nicht festgeschrieben werden, ohne den Schaltplan zu haben (Vorgabe aus `docs/hardware.md`).

**Konsequenz für die Sensor-Port-Schicht:** Der Bus I²C1 auf PB8/PB9 ist als SDK-Quellenaussage gut belegt. Eine Port-Schicht auf dieser Basis wäre trotzdem eine Pin-Festlegung ohne Schaltplan-Abgleich. Für die Entscheidung siehe 2.9.

### 2.9 Phase-2-Display-Demo, Skizze (ohne Flash)

Ziel: Standalone-Betrieb an einem 5-V-Netzteil ohne Host- oder Debug-Anbindung. Der Ablauf ist reines C, ohne HAL-Zwang, mit den bestehenden Treiberschnittstellen.

1. **Start:** Takt und UART-Konsole (wie Phase 1), Reset-Ursache loggen, Sensoren initialisieren (HTS221, LSM6DSL, LIS2MDL), SSD1306 initialisieren und Font `6x8` setzen. Fehler werden auf dem Display angezeigt, nicht still geschluckt.
2. **Zyklus (3-s-Rahmen, feste Slots, Timeout 200 ms je Leseaufruf):**
   - HTS221 bei 0,00 s (Temperatur, Feuchte)
   - LSM6DSL bei 1,50 s (Beschleunigung, Gyro)
   - LIS2MDL bei 2,25 s (Magnetfeld)
   - Der frühere Slot des LPS22HB bei 0,75 s bleibt frei, weil der Druckpfad vorerst nicht eingebunden ist.
3. **Anzeige:** 4 Zeilen mit `Font_6x8` (das Display hat 8 Zeilen, es werden die Zeilen 0, 2, 4, 6 belegt), zum Beispiel: Status, T/H, Magnetfeld/Lage, `NET: OFF (USB/Local)`. Die Anzeige wird nur bei Änderung neu gezeichnet.
4. **Watchdog:** Die IWDG-Logik aus Phase 1 bleibt unverändert. Ein blockierender Lesevorgang darf den Zyklus nicht anhalten (Timeout).
5. **Standalone:** keine Konsolenabhängigkeit für den Ablauf. Die Konsole gibt nur Diagnosezeilen aus.

**Freigaben, die vor einem realen Flash nötig sind:**
- Ausdrückliche Freigabe für den Flash-Befehl (`tools/flash.sh`, mit `EDGE_FLASH_EXECUTE=1`, je Aufruf).
- Sektor-0-Prüfung auf dem Abbild (aktuell 8284 B von 16 384 B, Option A).
- Schaltplan-Abgleich für `ssd1306_port.h` und die Sensor-Port-Schicht. Ohne ihn kein Flash mit echten Bus-Callbacks.
- Standalone-Test am 5-V-Netzteil: nur mit ausdrücklicher Freigabe und mit Abbruchkriterium (Reset-Schleife, Watchdog-Auslösung, Anzeige ausgefallen).

### 2.10 I²C1-Mess-Port in reinem C, Registerebene (Stand 2026-12-15)

**Status: MESS-PORT. Nicht schaltplanbestätigt. Nicht im Release- oder Produktionspfad.**

- Pins PB8 (SCL) und PB9 (SDA) stammen aus einer SDK-Quellenaussage ([BEWIESEN] als Quelle, Schaltplan offen). D5 / PC13 (Benutzer-LED) ist ausgeschlossen.
- Adressen (7 Bit): HTS221 `0x5F`, LSM6DSL `0x6A`, LIS2MDL `0x1E` ([PLAUSIBEL], aus Datenblatt-Angaben, am Board nicht geprüft). LPS22HB `0x5C` bleibt offen und ist nicht gebunden.
- Umfang: `tests/measure/i2c1_reg_meas.h/.c` (Polling-Master, Register direkt, kein HAL) und `tests/measure/sensor_bus_i2c1_meas.c` (dieselben Callback-Namen wie der Stub in 2.7). Jede Warteschleife ist auf 20 000 Durchläufe begrenzt. Fehlercodes: OK, ARG, TOUT, NACK, BUS.
- Takt: Standard-Mode 100 kHz bei PCLK1 16 MHz (`CCR` = 80, `TRISE` = 17, `CR2.FREQ` = 16). **Abweichung:** Die Zeile I²C1 in `docs/hardware.md` nennt Fast-Mode. Der Mess-Port nutzt 100 kHz. Das ist vor einem Produktionsport zu klären.
- Nicht gemessen: Bus-Timing am Draht, Pull-up-Verhalten, Verhalten bei Sensor-NACK am echten Board. Kein Hardwaretest, kein Flash.

**Statische Messung auf dem Pi** (Quellen aus dem Repo, `-fstack-usage`, `--gc-sections`, `-u drivers_reference`, ohne `sensor_bus_stub.o`; Release-Abbild nicht Teil dieses Laufs):

| Messgröße | -O2 | -Os |
|---|---|---|
| Binärabbild (bin) | 8792 B | 7772 B |
| bss (RAM) | 1072 B | 1072 B |
| Sektor 0 frei (16 384 B minus bin) | 7592 B (46 %) | 8612 B (53 %) |
| Abstand zum Stub-Abbild 8284 B (2.7) | +508 B | −512 B |
| HAL-Symbole | 0 | 0 |
| Warnungen beim Compile (`-Wall -Wextra`) | 0 | 0 |

Stack-Ketten (Byte, Summe aus Frames entlang des größten Pfads):

| Pfad | -O2 | -Os |
|---|---|---|
| OLED `WriteString → WriteChar → DrawPixel` | 108 | 124 |
| HTS221 `io_read` | 44 | 48 |
| HTS221 `io_write` | 16 | 48 |
| LSM6DSL `io_read` | 44 | 48 |
| LSM6DSL `io_write` | 8 | 8 |
| LIS2MDL `read` (Stub-Callback) | 36 | 40 |
| LIS2MDL `write` (Stub-Callback) | 8 | 40 |
| Harness `drivers_reference` (nur Messung, nicht Produktion) | 188 | 204 |

Einzelframes des Ports (Byte):

| Funktion | -O2 | -Os |
|---|---|---|
| `i2c1m_init` | 4 | 0 |
| `i2c1m_write_reg` | 8 | 24 |
| `i2c1m_read_reg` | 32 | 24 |
| `send_addr` | 4 | 8 |
| `wait_sr1`, `start_cond` | inline | 8 / 0 |

**Einordnung:**
- Der größte Produktionspfad ist der OLED-Pfad mit 124 B (-Os). Der Port selbst kommt auf höchstens 48 B je Sensor-Callback. Gegen die 8 KB Stack-Reserve ist das unkritisch. Der Harness-Wert (204 B) enthält 80 B eigene Locals und fließt nicht in die Produktionsrechnung ein.
- Interrupt-Schätzung aus 2.5 (ca. 104 B mit FPU-Stacking) bleibt eine Schätzung. Der Port nutzt keine I²C-Interrupts, die Messung dazu steht aus.
- RAM-Rechnung gegen das Planungsbudget 115,2 KB: bss 1072 B plus 8 KB Stack-Reserve = 9264 B, also rund 7,9 %. Der Port ändert die bss nicht. Das 120-KB-Kriterium (ADR-01, Kriterium 2) wird gesondert geführt und wird durch diese Messung nicht berührt.
- Das Binärabbild wächst gegenüber dem Stub um 508 B (-O2). Option A bleibt mit weitem Abstand zu Sektor 0 erfüllt.

**Offen vor einem realen Flash mit diesem Port:** Schaltplanabgleich (PB8/PB9, Adressen, Bus-Typ), Hardwaretest am Bus, Sektor-0-Prüfung am finalen Abbild, ausdrückliche Freigabe des Flash-Befehls.

### 2.11 Randnotizen und Stand der offenen Punkte (Stand 2026-12-15)

**Dienste auf dem Pi (rein lesend geprüft, kein Eingriff):**
- `<dienst-B>` (PID <PID-B>): systemd-Unit, `active (running)` seit 2026-12-14 17:51 CET, Benutzer `<dienst-B>`. Auffälligkeit: keine.
- `<dienst-A>` (PID <PID-A>): **keine systemd-Unit**. Der Prozess läuft als `<dienst-A-user>` (`/usr/bin/python3 /home/<dienst-A-user>/<dienst-A>/app.py`) mit PPID 1, ohne Unit-Verwaltung, ca. 15 h 28 min. Ein früherer Befund „inactive“ war falsch: `systemctl` kannte den Namen `<dienst-A>` gar nicht. Laut `/proc` hält der Prozess keinen TTY-Handle. Für `/dev/ttyACM0` (ST-LINK) gilt weiter: nicht anfassen, bis die Freigabe der Klärung zu `<dienst-A>` vorliegt. Die Einordnung als erwartet oder auffällig braucht die Herkunft des Starts (wer hat den Prozess ohne Unit gestartet). Diese Information liegt nicht im Repo.

**Randnotiz E-071 (Wiedererscheinen des Ports nach Neustart):**
- Nach einem Neustart können bis zum Wiedererscheinen des Ports rund 25 s vergehen. Das ist der bekannte Timing-Befund E-071 und kein Blocker für Phase 2 oder die 5-V-OLED-Demo.
- Für spätere Diagnosephasen kommen alternative Kanäle in Betracht: SWO, ein zweiter UART oder ein gepufferter Start-Log im RAM. Die Wahl hängt von der Pin- und Board-Lage ab, die erst der Schaltplan klärt.

**Offen (unverändert):**
- `docs/hardware.md`: Abweichung I²C1 „Fast-Mode“ gegenüber dem Mess-Port mit 100 kHz. Die Zeile bleibt bis zum Schaltplanabgleich unverändert. Die Abweichung ist in 2.10 als unbestätigt geführt.
- `ssd1306_port.h` und die Produktions-Port-Schicht: offen, bis der Schaltplan Bus-Typ, DC, CS, SCLK, SDIN, RST, Board-Zuordnung und Sensorbus-Adressen liefert.
- Vier getrennte Freigaben vor einem realen Flash: Schaltplanabgleich, Sektor-0-Prüfung am finalen Abbild, konkreter Flash-Befehl, 5-V-Standalone-Test mit Abbruchkriterium.

**Schutzregeln (unverändert):** kein Flash auf das Board. Release-Abbild `736c657a…` und das Restore-Abbild bleiben unverändert. `<dienst-A>` und `<dienst-B>` werden nicht angefasst und nicht neu gestartet. D7 (WLAN) bleibt gesperrt. E-065 bleibt bis Projektende zurückgestellt. Scratch-Ordner auf dem Pi sind aufgeräumt.

### 2.12 SSD1306-Port über I²C1, reines C (Stand 2026-12-15)

**Status: Umsetzung, NICHT im Release-Pfad, NICHT hardwaregeprüft.** Nicht in `firmware/CMakeLists.txt` eingebunden. Die Schnittstelle `ssd1306_port.h` ist unverändert.

**Dateien (neu, nicht in CMake):**
- `firmware/platform/stm32f412rg/i2c1_poll.h/.c`: I²C1-Polling-Master, nur Schreiben, reines C auf Registerebene, ohne Interrupts, Warteschleifen begrenzt.
- `firmware/platform/stm32f412rg/ssd1306_port_i2c1.c`: Implementierung der Port-Funktionen (`ssd1306_port_reset`, `write_command`, `write_data`, `delay_ms`).

**Belegte Festlegungen:**
- Bus: PB8 (SCL) und PB9 (SDA), AF4, Open-Drain, Pull-up. Schaltplan EVK3166MS Blatt 2, Netzname und Bildprüfung.
- Adresse 0x3C (7 Bit). Datenblatt SSD1306 Rev 1.1, Abschnitt 8.1.5, und SA0 = D/C# an GND (Schaltplan).
- I²C-Modus: BS0=0, BS1=1, BS2=0 (Datenblatt Tabelle 7-1, Schaltplan BS0/BS2 an GND, BS1 an VDD).
- Reset: kein eigener GPIO. RES# liegt am MCU-Reset. `ssd1306_port_reset()` bringt nur den Bus in Betrieb.
- Takt: 100 kHz bei PCLK1 16 MHz (HSI). Die Taktrate auf dem Schaltplan ist nicht genannt, siehe 6.

**Protokoll:** Jede Übertragung beginnt mit einem Steuerbyte. 0x00 für Kommando, 0x40 für Daten. `i2c1_poll_write` sendet Kopf und Körper hintereinander, ohne Kopie des Framebuffers.

**Verzögerung:** `ssd1306_port_delay_ms` liest das COUNTFLAG-Bit von SysTick. Voraussetzung: `clock_init()` ist vorher gelaufen. Ohne SysTick endet jede Warteschleife nach begrenzten Durchläufen, damit nichts hängt. Die Release-Funktion `millis()` wird nicht genutzt, weil sie C++ ist.

**Messung (Pi, statisch, ohne Flash).** Quellen aus dem Repo, `-Wall -Wextra`, `-fstack-usage`, `--gc-sections`, Link mit `-u ssd1306_Init -u ssd1306_UpdateScreen -u ssd1306_WriteString`. Die Sensor-Stubs sind **nicht** im Link. Der Release-Startcode und die Release-Quellen sind enthalten. Das Abbild ist daher nur ein OLED-Teilabbild und nicht mit 8 792 B (2.10) vergleichbar.

| Messgröße | -O2 | -Os |
|---|---|---|
| Warnungen | 0 | 0 |
| Binärabbild (OLED-Teilabbild) | 4 280 B | 3 648 B |
| bss | 1 080 B | 1 080 B |
| HAL-Symbole | 0 | 0 |

| Stack-Kette | -O2 | -Os |
|---|---|---|
| `ssd1306_WriteString → WriteChar → DrawPixel` | 108 B | 124 B |
| `ssd1306_Init` (über Kommandopfad) | 60 B | 96 B |
| `ssd1306_UpdateScreen` (über Kommandopfad) | 60 B | 88 B |

Einzelframes (Byte): `i2c1_poll_write` 12 (O2) / 32 (Os), `wait_sr1` 8 (Os), `ssd1306_port_write_command` 32 (Os), `ssd1306_port_write_data` 24 (Os).

**Einordnung:**
- Der größte OLED-Pfad bleibt 124 B (-Os). Der neue Port fügt keinen Pfad hinzu, der die 8-KB-Stack-Reserve berührt.
- Das OLED-Teilabbild liegt mit 4 280 B (-O2) weit unter Sektor 0 (16 384 B). Die Gesamtgröße mit Sensoren und Port ist noch nicht gemessen. Die Sektor-0-Prüfung am vollständigen Abbild steht aus.

**Offen, bevor der Port in den Release-Pfad kommt:**
- Hardwaretest am Board. Erst dort lässt sich das ACK-Verhalten des Displays prüfen.
- Freigabe des Einbaus in den Release-Pfad (CMake). Das ist eine eigene Entscheidung.
- Sektor-0-Prüfung am finalen Abbild.
- Schaltplanabgleich bleibt Voraussetzung für einen Flash, siehe 2.9.

**Schutzregeln (unverändert):** Kein Flash auf das Board. Release-Abbild (`736c657a…`) und Restore-Abbild bleiben unverändert. `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) werden nicht angefasst oder neu gestartet. D7 (WLAN) bleibt gesperrt. E-065 bleibt bis Projektende zurückgestellt. Der Scratch-Ordner `~/edgenode-ssd` und die Hilfsdateien auf dem Pi sind entfernt.

### 2.13 Sensor-Port über I²C1 und Lesezugriffe im Bus (Stand 2026-12-15)

**Status: Umsetzung, NICHT im Release-Pfad, NICHT hardwaregeprüft.** Nicht in `firmware/CMakeLists.txt`. `ssd1306_port.h` und `tests/measure/` sind unverändert.

**Dateien (neu bzw. erweitert, nicht in CMake):**
- `firmware/platform/stm32f412rg/i2c1_poll.h/.c`: Erweitert um `i2c1_poll_read_reg()` (Registerlesen, RM0402-Sequenz für 1, 2 und n ≥ 3 Bytes). `i2c1_poll_init()` nimmt jetzt die Taktrate als Parameter (`I2C1_POLL_SPEED_100K` oder `I2C1_POLL_SPEED_400K`).
- `firmware/platform/stm32f412rg/sensor_port_i2c1.h/.c`: Callbacks für HTS221, LSM6DSL und LIS2MDL, WHO_AM_I-Prüfung, LIS2MDL-Kontext.
- `firmware/platform/stm32f412rg/ssd1306_port_i2c1.c`: nur die Init-Signatur angepasst, Verhalten unverändert.

**Adressen und IDs:**
- HTS221 `0x5F`, WHO_AM_I `0x0F` = `0xBC`.
- LSM6DSL `0x6A` (SA0 an GND), WHO_AM_I `0x0F` = `0x6A`.
- LIS2MDL `0x1E`, WHO_AM_I `0x4F` = `0x40` (Datenblatt DS12144 Rev. 6).
- LPS22HB (`0x5C`), NAU88C10 (`0x1A`) und STSAFE-A100 werden nicht angesprochen.

**Taktrate (konfigurierbar, `SENSOR_PORT_I2C1_SPEED`):**
- 100 kHz: CCR = 80, TRISE = 17 (Standard-Mode, Standardeinstellung).
- 400 kHz-Klasse: Fast-Mode, DUTY = 0, CCR = 14, TRISE = 6. Ergibt ca. 381 kHz, bleibt unter 400 kHz.
- Der Schaltplan nennt keine Taktrate. Die Auswahl bleibt offen, bis der Bus am Board geprüft ist.

**Adressierungsregeln (aus den Datenblättern):**
- HTS221: der Treiber setzt das Auto-Increment-Bit (0x80) bei Mehrbyte-Zugriffen selbst.
- LSM6DSL: `CTRL3_C.IF_INC` ist ab Werk 1 (Datenblatt, CTRL3_C). Kein Zusatzbit nötig.
- LIS2MDL: Mehrbyte-Zugriffe brauchen das oberste Bit der Registeradresse (Datenblatt DS12144, I²C-Abschnitt). Der Port setzt es bei `len > 1`. **Der ST-Treiber setzt es nicht.** Die Messvariante in `tests/measure/` setzt es ebenfalls nicht und ist daher für Mehrbyte-Werte nicht aussagekräftig.

**Messung auf dem Pi (statisch, ohne Flash).** Kombinierter Link aus Release-Startcode, OLED-Port und Sensor-Port, `-Wall -Wextra`, `-fstack-usage`, `--gc-sections`. Eingebunden über `-u` für `ssd1306_Init`, `ssd1306_UpdateScreen`, `ssd1306_WriteString`, `sensor_port_i2c1_whoami`, `sensor_port_i2c1_lis2mdl_ctx`, `HTS221_Get_Temperature`, `LSM6DSL_ACC_GYRO_R_WHO_AM_I`, `lis2mdl_magnetic_raw_get`.

| Messgröße | -O2 | -Os |
|---|---|---|
| Warnungen (alle Objekte) | 0 | 0 |
| HAL-Symbole | 0 | 0 |
| Binärabbild | 5 844 B | 4 888 B |
| Sektor 0 frei (16 384 B) | 10 540 B (64 %) | 11 496 B (70 %) |
| bss (RAM) | 1 080 B | 1 080 B |

**Stack-Ketten (Byte):**

| Pfad | -O2 | -Os |
|---|---|---|
| OLED `WriteString → WriteChar → DrawPixel` | 108 | 124 |
| OLED `Init` / `UpdateScreen` (über Kommandopfad) | 64 | 96 / 88 |
| Sensor `whoami` | 40 | 64 |
| HTS221 `Get_Temperature` | 64 | 96 |
| LSM6DSL WHO_AM_I | 32 | 64 |
| LIS2MDL `magnetic_raw_get` | 20 | 20 |

Der Interrupt-Richtwert von ca. 104 B (FPU-Rahmen, aus 2.5) ist **nicht gemessen**, sondern weiterhin ein Richtwert. Der Port nutzt keine I²C-Interrupts. Selbst mit dem Richtwert liegt der tiefste Pfad bei ca. 230 B (124 + 104) und damit weit unter der 8-KB-Stack-Reserve.

**Einordnung:**
- **Sektor 0:** Option A bleibt erfüllt. Das Abbild liegt bei 5 844 B (-O2), frei sind 10 540 B. Der Link enthält aber nur die eingebundenen Treiberpfade, noch nicht die Anwendung. Die endgültige Sektor-0-Prüfung am vollständigen Abbild steht aus.
- **RAM-Budget:** bss 1 080 B plus 8 KB Stack-Reserve = 9 272 B. Das sind rund 7,9 % der 115,2 KB Planungsbudget und rund 7,5 % der 120-KB-Schwelle (ADR-01, Kriterium 2). Beide Werte bleiben getrennt geführt.

**Offen, vor einem Hardwaretest:**
- Die Bus-Aufrufe sind nicht am Board geprüft. ACK-Verhalten, Lesesequenzen und Zeiten sind ungetestet.
- WHO_AM_I-Lesetest am Board für HTS221, LSM6DSL und LIS2MDL. Das LIS2MDL-Ergebnis (`0x40` gegen `0x3D`) klärt, ob der verbaute Baustein ein LIS2MDL ist.
- Fast-Mode oder 100 kHz. Festlegung erst nach dem Lesetest.
- Freigabe des Einbaus in den Release-Pfad (CMake). Das ist eine eigene Entscheidung.

**Schutzregeln (unverändert):** Kein Flash auf das Board. Release-Abbild (`736c657a…`) und Restore-Abbild bleiben unverändert. `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) werden nicht angefasst oder neu gestartet. D7 (WLAN) bleibt gesperrt. E-065 bleibt bis Projektende zurückgestellt. Die Scratch-Ordner `~/edgenode-ph2` und die Hilfsdateien auf dem Pi sind entfernt.

**Eckpunkte für Schritt 2 (Vorbereitung, ohne Flash):**
1. **Hardware-Lesetest (WHO_AM_I):** Nur lesend. Ergebnis je Sensor: ACK ja/nein, ID-Wert. Braucht eine eigene Freigabe, weil es das Board betrifft.
2. **ACK- und Timing-Test:** Am Bus messen (Logikanalysator oder Oszilloskop), Taktrate prüfen.
3. **Freigaben vor einem Flash:** Schaltplanabgleich (Bestätigung durch die Person mit Schaltplan-Zugriff), Sektor-0-Prüfung am finalen Abbild, konkreter Flash-Befehl, 5-V-Standalone-Test mit Abbruchkriterium.
4. **Blocker-Liste:** Taste A (PB0 oder PA4), Zielprozessor im Modul, Bus-Taktrate, OLED-Modulcontroller.

### 2.14 Klärungen vor dem Hardwaretest und Status des Tests (Stand 2026-12-15)

**Klärungen (offen markiert, nicht als Startvoraussetzung gesetzt):**
- **Bustaktrate:** Für den ersten Hardwaretest und den Phase-2-Start gilt **100 kHz**. Die 400-kHz-Klasse (ca. 381 kHz) bleibt zurückgestellt. Der Schaltplan nennt keine Taktrate.
- **OLED (SSD1306, 0x3C):** Plausibel aus Datenblatt (BS0=0, BS1=1, BS2=0 laut Tabelle 7-1; SA0 = D/C# an GND) und Schaltplan (D0/D1 an PB8/PB9). Der reale Beleg am verbauten Modul erfolgt erst über die ACK-Prüfung.
- **Zielprozessor im Modul gegen STM32F103 (DAP Link):** Der F103 ist laut Schaltplan der Debugger. Ob der Zielprozessor im EMW3166-Modul tatsächlich F412 ist, ist **offen und nur hardwareseitig belegbar**. Die Doku führt das gegenüber dem Schaltplan-Debugger als offenen Punkt.
- **Taste A (PB0/KEY2 gegen PA4):** Widerspruch bleibt **offen**. Taste A wird nicht als kritischer Eingang für den Start vorausgesetzt.

**Status des WHO_AM_I- und ACK-Tests (OLED 0x3C, HTS221 0x5F, LSM6DSL 0x6A, LIS2MDL 0x1E, Register 0x4F → 0x40): NICHT AUSGEFÜHRT.**

Gründe:
1. Der Test braucht Code auf dem Zielprozessor. Dafür müsste ein Testabbild geflasht werden. Das ist ohne ausdrückliche Freigabe je Aufruf nicht erlaubt.
2. Die Alternative wäre ein Bus-Zugriff per SWD über den ST-LINK (`/dev/ttyACM0`). Das ist laut Projektregeln bis zur Klärung des `<dienst-A>` gesperrt und braucht eine eigene Freigabe.
3. Der Pi ist nicht mit den I²C-Leitungen der Sensoren oder des OLEDs verbunden. Er hat nur USB zum ST-LINK und kann den Bus nicht direkt lesen.

**Ergebnis:** Keine Rückgabewerte, keine ACK-Ergebnisse. Die Hypothesen (Adressen, WHO_AM_I-Werte) bleiben unbelegt, bis der Test läuft.

**Nächste Schritte (nur mit ausdrücklicher Freigabe):**
- Freigabe für ein minimales Testabbild, das nur WHO_AM_I liest und per UART ausgibt. Umfang: ein Flash je Aufruf, Sektor-0-Prüfung, Restore-Abbild bereit.
- Alternativ: Freigabe für lesenden SWD-Zugriff, sobald die ST-LINK-Klärung mit dem `<dienst-A>` abgeschlossen ist.
- Klärung der Herkunft des `<dienst-A>`-Prozesses (ohne systemd-Unit, Benutzer `<dienst-A-user>`), bevor der ST-LINK genutzt wird.

**Schutzregeln (unverändert und eingehalten):** Kein Flash, kein SWD-Zugriff, kein Eingriff in den ST-LINK. Release-Abbild (`736c657a…`) und Restore-Abbild bleiben unverändert. `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst oder neu gestartet. `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. D7 (WLAN) gesperrt. E-065 bis Projektende zurückgestellt. Scratch-Ordner auf dem Pi sind entfernt.

### 2.15 Korrektur <dienst-A> / ST-LINK und Stand WHO_AM_I-Abbild (Stand 2026-12-15)

**Korrektur zu 2.11:** Der Prozess PID <PID-A> (`/usr/bin/python3 /home/<dienst-A-user>/<dienst-A>/app.py`) ist **nicht ohne Unit**. Er gehört zur systemd-Unit `<dienst-A>.service` (Status `active`, `enabled`). Die Unit läuft als `<dienst-A-user>`, mit `SupplementaryGroups=dialout i2c`, `Restart=on-failure` und `WorkingDirectory=/home/<dienst-A-user>/<dienst-A>`. Die frühere Aussage, der Prozess sei ohne Unit gestartet, war falsch. Mein Suchbegriff war der Prozessname, nicht der Unit-Name.

**Was die Unit nicht beantwortet:** Ob der Prozess `/dev/ttyACM0` (ST-LINK-VCP) geöffnet hat. Die `dialout`-Gruppe erlaubt den Zugriff, belegt die Nutzung aber nicht. Die Dateideskriptoren von PID <PID-A> sind für `<host-user>` nicht lesbar (Eigentümer `<dienst-A-user>`). Ein Test als `<host-user>` ergab deshalb keinen Befund und kein Ausschlusskriterium.

**Blockade ST-LINK / SWD:** Bleibt bestehen. Die Halter-Prüfung in `tools/flash.sh` (`check_holders`) braucht root, damit alle Dateideskriptoren lesbar sind. Ohne diese Prüfung ist nicht belegt, dass kein Prozess den ST-LINK hält. Der Flash über OpenOCD und SWD ist daher nicht freigegeben, bis eine der beiden Klärungen vorliegt:
- Bestätigung durch den Betreiber des `<dienst-A>`, dass `/dev/ttyACM0` nicht genutzt wird, oder
- eine einzelne Freigabe für `sudo ls -l /proc/<PID-A>/fd` (nur lesend).

**Nicht getan:** kein Start, kein Stopp, kein Restart der Unit, kein Eingriff in `<dienst-B>` (PID <PID-B>).

**Stand WHO_AM_I-Testabbild (gebaut, nicht geflasht):**
- Quelle: `tests/whoami/whoami_main.cpp` mit `i2c1_poll_probe` (neu, ACK-Probe ohne Datenbyte) und dem Sensor-Port. Nur lesende Zugriffe.
- Kandidat auf dem Pi: `~/edgenode-whoami-candidate/whoami-Os.bin`, 3 696 B, SHA-256 `6d769c27bc6693aae2e4b558d34999f12d1780b15aa06276da129d8e05e07a37`. ELF daneben.
- Vektorkopf: SP `0x20020000` (8-Byte-ausgerichtet, im SRAM), Reset `0x080008D5` (Thumb). Der Kopf besteht die Prüfung in `tools/flash.sh`.
- Sektor 0: 3 696 B von 16 384 B. Option A eingehalten.
- Keine HAL-Symbole. bss 44 B.
- **Nicht verifiziert in diesem Lauf:** Warnungen beim Compile. Die Ausgabe des Build-Laufs war abgeschnitten. Die Zahl ist vor einer Freigabe nachzuholen.
- Der Kandidat liegt bewusst unter `~/edgenode-whoami-candidate/` und nicht im Scratch-Ordner, damit das geprüfte Abbild für einen späteren Flash erhalten bleibt.

**Restore-Backup:** `/home/<host-user>/edgenode/backup/flash-0x08000000-1M.bin`, 1 048 576 B, SHA-256 `495b6cf9…` (unverändert, geprüft).

**Schutzregeln (eingehalten):** Kein Flash. Kein SWD-Zugriff. Release-Abbild (`736c657a…`) und Restore-Abbild unverändert. `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst oder neu gestartet. `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. D7 gesperrt. E-065 bis Projektende zurückgestellt.

### 2.16 Ungekürzte Warnungsprüfung des WHO_AM_I-Kandidaten (Stand 2026-12-15)

Vollständiger Neubau auf dem Pi, ohne Kürzung der Ausgabe. Alle Compiler-Aufrufe im Protokoll. Nur bauen und prüfen, kein Flash.

**Ergebnis:**
- **Compile-Warnungen: 0** (`-Wall -Wextra`, alle elf Übersetzungseinheiten, je `rc=0`).
- **Fehler: 0.**
- **Linker-Ausgabe: leer**, `rc=0`.
- **Binärgröße: 3 696 B**, `text 3696`, `data 0`, `bss 44`. Entspricht dem erwarteten Wert.
- **SHA-256 des neu gebauten Abbilds:** `6d769c27bc6693aae2e4b558d34999f12d1780b15aa06276da129d8e05e07a37`. Identisch mit dem Kandidaten `~/edgenode-whoami-candidate/whoami-Os.bin`. Der Build ist damit reproduzierbar.
- **Sektor 0:** 3 696 B von 16 384 B belegt, 12 688 B frei. Option A eingehalten.
- **HAL-Symbole: 0.**
- **Vektorkopf:** SP `0x20020000`, Reset `0x080008D5`.

**Geprüft wurde nur `-Os`.** Die frühere `-O2`-Variante ist in diesem Lauf nicht neu geprüft. Ihre Warnungszahl steht damit nicht unter dieser Prüfung.

**Hinweis zur Ausgabe 2.15:** Die dort genannten Warnungen waren nicht verifiziert, weil die Ausgabe abgeschnitten war. Mit diesem Lauf ist das geschlossen.

**Aufräumen:** Der Build-Ordner `~/edgenode-whoami-check`, das Quell-Tar und das Skript sind auf dem Pi entfernt. Der Kandidat `~/edgenode-whoami-candidate/` bleibt bewusst liegen, weil er das geprüfte Abbild für eine spätere Flash-Freigabe enthält. Er ist kein Scratch-Ordner.

**Schutzregeln (eingehalten):** Kein Flash. Kein SWD- oder ST-LINK-Zugriff. Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`) unverändert. `<dienst-A>.service` / `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst oder neu gestartet. `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. D7 gesperrt. E-065 bis Projektende zurückgestellt.

### 2.17 Testflash WHO_AM_I, Boot-Mitschnitt und Restore (Stand 2026-12-15)

Ablauf mit Freigabe des Nutzers: Testflash, Rücklesen, Boot-Mitschnitt, Restore. Alle Schritte über `tools/flash.sh` bzw. `tools/restore-backup.sh` oder einzelne OpenOCD-Aufrufe mit denselben Parametern.

**1. Testflash (`tools/flash.sh`, `EDGE_FLASH_EXECUTE=1`):**
- Abbild `~/edgenode-whoami-candidate/whoami-Os.bin`, 3 696 B, SHA-256 `6d769c27…`, SP `0x20020000`, Reset `0x080008D5`.
- Vorab: keine Belegung von `/dev/ttyACM0` oder des ST-LINK (`/dev/bus/usb/001/009`), Backup-Prüfsumme `495b6cf9…` korrekt.
- OpenOCD 0.11.0: Gerät `0x30006441`, Flash 1024 kB, `Programming Finished`, `Verified OK`, Reset.

**2. Rücklesen von Sektor 0 (OpenOCD `dump_image`, 16 384 B):**
- Gesamt-SHA-256 der 16 384 B: `8bd73982…`. Dieser Wert ist kein Vergleichswert für das Abbild, weil der Rest mit 0xFF aufgefüllt ist.
- Die ersten 3 696 B sind **byteidentisch** mit dem Kandidaten (SHA-256 `6d769c27…`).
- Die Bytes 3 697 bis 16 384 sind 0xFF. Der Flash enthält also das WHO_AM_I-Testabbild.

**3. Boot-Mitschnitt (115200 Bd, 8N1, 745 B in 45 s, Aufnahme vor dem Reset gestartet):**
- Der Reset erfolgte per OpenOCD (`init`, `reset run`). Der Mitschnitt zeigt den vollständigen Lauf nach dem Reset:
  - `WHOAMI-TEST start (nur lesen, I2C1 100 kHz, PB8/PB9)`
  - `INIT rc=0`
  - `ACK OLED addr=0x3C rc=0 (ACK)`
  - `ACK HTS221 addr=0x5F rc=0 (ACK)`
  - `ACK LSM6DSL addr=0x6A rc=0 (ACK)`
  - `ACK LIS2MDL addr=0x1E rc=0 (ACK)`
  - `WHO HTS221 addr=0x5F rc=0 id=0xBC erwartet=0xBC OK`
  - `WHO LSM6DSL addr=0x6A rc=0 id=0x6A erwartet=0x6A OK`
  - `WHO LIS2MDL addr=0x1E rc=0 id=0x40 erwartet=0x40 OK`
  - `SUMMARY whoami=0 (0 = alle drei IDs stimmen)`
  - `WHOAMI-TEST ende, Schleife`
- Der Lauf startet nach dem Reset einmal und wiederholt sich danach nicht. Die Schleife am Ende läuft ohne Ausgabe weiter.
- Im Mitschnitt steht vor dem `start`-Block ein früherer Durchlauf (Rest im USB-CDC-Puffer des ST-LINK), der identisch endet. Dazu gibt es ein 0xFF-Byte vor `WHOAMI-TEST start`. Beides ist kein Fehler des Tests.

**Ergebnis:** Alle drei Sensoren (HTS221 `0x5F`, LSM6DSL `0x6A`, LIS2MDL `0x1E`) antworten per ACK und liefern die erwartete WHO_AM_I-ID. Der OLED-Adresse `0x3C` antwortet ebenfalls mit ACK. Die OLED-Ausgabe selbst ist nicht geprüft (reine ACK-Prüfung). `SUMMARY whoami=0`.

**Offen aus dem Lauf:** Die früheren Konsolenmitschnitte vom Start vor diesem Lauf zeigten `alive ms=74000 … 78000 reset=0x04000000`. Das ist das Format von `firmware/app/main.cpp` (Release). Wie diese Zeilen in den Puffer kamen und warum danach keine Ausgabe mehr kam, ist nicht geklärt. Mit diesem Mitschnitt ist der Befund des WHO_AM_I-Laufs belegt, die alte Auffälligkeit aber nicht.

**4. Restore (`tools/restore-backup.sh`, Modus `sector0`, `EDGE_RESTORE_EXECUTE=1`):**
- Quelle: `~/edgenode/backup/flash-0x08000000-1M.bin`, Prüfsumme `495b6cf9…` korrekt.
- Abbild: die ersten 16 384 B des Backups, SHA-256 `ec647d4c…`.
- Vorab: keine Belegung von `ttyACM0` oder ST-LINK.
- OpenOCD: `flash write_image erase` (16 384 B geschrieben), `verify_image` (16 384 B verifiziert), `reset run`.
- Ein erneutes Rücklesen nach dem Restore ist nicht erfolgt. Die Prüfung liegt bei OpenOCD `verify_image`.

**5. Aufräumen auf dem Pi:** Scratch-Ordner `~/edgenode-readback/` (Rücklesedatei, Mitschnitt `boot.raw`, Skripte, OpenOCD-Log) wird entfernt. Der Kandidat `~/edgenode-whoami-candidate/` bleibt erhalten, weil er das geprüfte WHO_AM_I-Abbild ist.

**Schutzregeln (eingehalten):** `<dienst-A>.service` / `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst oder neu gestartet. Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`) unverändert. `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. D7 gesperrt. E-065 bis Projektende zurückgestellt.

### 2.18 OLED-Beobachtung und OLED-Sensorwert-Testabbild (Stand 2026-12-15)

**A. Beobachtung auf dem Display (Nutzermeldung, nicht von Claude gemessen)**

Auf dem OLED wurde die Folge `Wifi connection ...` → `Starting, please wait ...` beobachtet. Einordnung:

- Die Meldungen stammen **nicht** aus dem reinen C-WHO_AM_I-Testabbild (`tests/whoami/`). Dieses Abbild schreibt nicht auf das Display. Die Meldungen stammen aus der Firmware, die zum Beobachtungszeitpunkt auf dem Board lief (bestehende Firmware oder wiederhergestellter Stand aus 2.17). Der Zeitpunkt der Beobachtung ist nicht protokolliert, deshalb ist die genaue Quelle **[UNBEKANNT]**.
- Belegt ist: Das Display am Bus `0x3C` stellt Text dar. Damit ist die physische Funktions- und Darstellungsfähigkeit des OLED-Moduls belegt. Dass der Bus dabei PB8/PB9 nutzt, folgt aus Schaltplan und Quellenlage, ist aber auf dieser Stufe **[PLAUSIBEL]** und nicht selbst gemessen.
- **WLAN (`D7`) bleibt gesperrt.** Die Meldung zeigt, dass die bestehende Firmware einen WLAN-Verbindungsaufbau beginnt. Dieses Verhalten gehört nicht zur lokalen Phase-2-Firmware und nicht zur 5-V-OLED-Demo. Zugangsdaten sind nicht konfiguriert, und das WLAN wurde nicht freigeschaltet.

**B. Testabbild OLED-Sensorwerte (`tests/oled_sensor/oled_sensor_main.cpp`, nicht im CMake, nicht geflasht)**

Zweck: Sensorwerte von HTS221 (`0x5F`), LSM6DSL (`0x6A`) und LIS2MDL (`0x1E`) auf dem SSD1306 (`0x3C`) in 4 Zeilen (`Font_6x8`, 21 Zeichen je Zeile), rein lokal. Bus I²C1, 100 kHz, Polling, ohne HAL, ohne Interrupts.

Rahmen 3 000 ms, Zeiten ab Rahmenbeginn:

| Zeit | Aktion | Buszugriff |
|---|---|---|
| 0 ms | HTS221 lesen (Temperatur und Feuchte) | ja |
| 250 ms | LSM6DSL lesen (Beschleunigung) | ja |
| 500 ms | LIS2MDL lesen (Magnetfeld) | ja |
| 750 ms | **reservierter LPS22HB-Slot** | **nein** |
| 1 000 ms | OLED neu zeichnen (4 Zeilen) und UART-Zeile | ja (nur Schreiben) |
| bis 3 000 ms | Leerlauf | nein |

Anzeige (`Font_6x8`, Zeilen bei y = 0, 16, 32, 48):
- Zeile 1: `T` in 0,1 °C und `H` in 0,1 %RH (HTS221)
- Zeile 2: `ACC` in mg, x/y/z (LSM6DSL, ±2 g)
- Zeile 3: `MAG` in mG, x/y/z (LIS2MDL)
- Zeile 4: Status `H`, `A`, `M` (`0` = OK, `E` = Fehler) und Rahmenzähler

Bei Fehlern erscheint in der Datenzeile `---` statt der Werte. Pro Rahmen gibt die UART-Konsole eine Zeile `F <n> HTS rc=… LSM rc=… LIS rc=…` aus.

**Zugriffsart (wichtig):** Der WHO_AM_I-Test war rein lesend. Dieses Abbild **schreibt Konfigurationsregister** auf die drei Sensoren, weil ohne Konfiguration keine Messwerte entstehen:
- HTS221: Blockaktualisierung, Ausgabedatenrate 1 Hz, Einschalten
- LSM6DSL: Blockaktualisierung, Messbereich ±2 g, Ausgabedatenrate 104 Hz
- LIS2MDL: Blockaktualisierung, Ausgabedatenrate 10 Hz, Dauerbetrieb

Auf OLED wird nur geschrieben. LPS22HB, NAU88C10 und STSAFE-A100 werden **nicht** angesprochen. Die Konfigurationsschreibzugriffe brauchen eine ausdrückliche Freigabe vor dem Flash, weil sie die Sensoren verändern.

**Einheiten und Belege:**
- HTS221: Temperatur und Feuchte kommen aus `HTS221_Get_Temperature` und `HTS221_Get_Humidity` in Zehnteln. Der Treiberkommentar sagt „durch 10 teilen“. **[BEWIESEN als Treiberaussage]**, nicht am Board gemessen.
- LSM6DSL: 0,061 mg/LSB bei ±2 g. Im Datenblatt-Auszug (`scratchpad/lsm.txt`) steht „1LSb = 0.061 mg at ±2 g full scale“. **[BEWIESEN als Datenblattaussage]**, nicht gemessen.
- LIS2MDL: 1,5 mG/LSB. Die Empfindlichkeitszeile des Datenblatts (DS12144 Rev. 6, Parameter `So`, Sensitivity) lautet: −7 %, 1.5, +7 %, mgauss/LSB. Das hat der Nutzer aus dem Datenblatt abgelesen. **[BEWIESEN als Datenblattaussage]**, nicht am Board gemessen. Der maschinelle Textauszug in `scratchpad/lis2.txt` war für diese Zeile verstümmelt.

**C. Statische Prüfung auf dem Pi (kein Flash, Quellen aus dem Repo, `-Wall -Wextra`)**

| Variante | Abbild | Sektor 0 (16 384 B) | text | data | bss | Hauptpfad `main` (Stack) | SHA-256 |
|---|---|---|---|---|---|---|---|
| `-Os` | **14 880 B** | passt, frei **1 504 B** | 14 768 | 100 | 1 096 | 124 B | `400e9213…` |
| `-O2` | **16 972 B** | **passt nicht** (588 B über Sektor 0) | 16 860 | 100 | 1 096 | 108 B | `d61c283e…` |

Ergebnisse, die für beide Varianten gelten:
- Compile-Warnungen **0**, Compile-Fehler **0**, Linker-Ausgabe **leer**, HAL-Symbole **0**. Vektorkopf SP `0x20020000`, Reset in Thumb-Adresse.
- Statischer RAM (data + bss) **1 196 B**. Mit 8 KB Stack-Reserve ergibt sich ein Planungswert von ca. 9,2 KB. Das liegt weit unter dem Planungsbudget von 115,2 KB und der 120-KB-Schwelle (ADR-01, Kriterium 2). Die Schwellenwerte gelten für das Gesamtsystem, nicht für dieses Testabbild.
- Stack-Ketten (`-Os`, Berechnung ohne indirekte Aufrufe): `main` 124 B (über `ssd1306_WriteString` → `WriteChar` → `DrawPixel`), `ssd1306_UpdateScreen` 88 B, `HTS221_Get_Measurement` 112 B, `LSM6DSL_ACC_GYRO_GetRawAccData` 72 B, `lis2mdl_magnetic_raw_get` 20 B. Der Interrupt-Anteil (ca. 104 B) bleibt eine Schätzung, weil dieses Abbild keine Interrupts nutzt.

**D. Was vor einem späteren Test-Flash erforderlich ist**

1. **Ausdrückliche Freigabe für genau dieses Abbild** (`-Os`, SHA-256 `400e9213…`). `-O2` ist für Sektor 0 **nicht** zulässig, weil das Abbild größer als 16 384 B ist (Option A).
2. **Sektor-0-Prüfung am finalen Abbild** mit `tools/flash.sh` (Größe, SHA-256, Vektorfeld, Backup, ST-LINK-Belegung).
3. **Rücklesen von Sektor 0 vor dem Flash** (Vergleichswert für den Ausgangszustand) und Restore-Bereitschaft über `tools/restore-backup.sh`, mit eigener Freigabe.
4. **Eigene Freigabe für das Konsolen-Lesen** über `/dev/ttyACM0`.
5. **Sichtprüfung des Displays** durch den Nutzer (Lesbarkeit, Zeilenlage).
6. **Abbruchkriterien:** Setup-Bits ungleich 0; ein Gerät ohne ACK; Rahmenzähler bleibt stehen; UART-Ausgabe bleibt länger als 10 s aus; Anzeige zeigt nur Fehler; Temperatur- oder Feuchtewerte offensichtlich unplausibel. Bei einem Abbruch: Restore mit `tools/restore-backup.sh`, Ausgangszustand prüfen.

Vor der **5-V-Standalone-Demo** braucht es zusätzlich eine eigene Freigabe mit Abbruchkriterium für Stromaufnahme und Erwärmung, einen festgelegten Aufbau und ein Protokoll. Die Demo läuft ohne WLAN, D7 bleibt gesperrt.

**E. Offen aus diesem Schritt**

- Die Größe von `-Os` (14 880 B) ist gegenüber dem Stand 2.13 (`-Os` 4 888 B) um ca. 10 KB gewachsen. Die Ursache ist in 2.19 B aufgeschlüsselt: größtenteils die `printf`-Kette über den HTS221-Assert-Pfad.
- Der 1 504 B große Rest in Sektor 0 ist knapp. Jede Erweiterung des Testabbilds kann Option A verletzen.
- Die LIS2MDL-Empfindlichkeit ist durch das Datenblatt belegt (1,5 mG/LSB, ±7 %). Die ±7 % Toleranz ist in der Anzeige nicht berücksichtigt.
- Die Rahmenzeiten sind nicht gemessen, weil nicht geflasht wurde.
- Die Anzeige ist nicht geprüft, bis der Test auf dem Board läuft.

**F. Stand des Pi und Schutzregeln**

Scratch-Ordner `~/edgenode-oledsensor/`, das Quellarchiv, das Build-Skript und `stackpath.py` sind entfernt. Der Kandidat `~/edgenode-oled-sensor-candidate/oled-Os.bin` (14 880 B) und `oled-Os.elf` bleiben bewusst liegen. `~/edgenode-whoami-candidate/` ist unverändert. `<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert weiter. Kein Flash, kein SWD- oder ST-LINK-Zugriff. Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`) unverändert. `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. D7 gesperrt. E-065 bis Projektende zurückgestellt.

### 2.19 Konsequenzen der Messung, Modul-Aufschlüsselung, Flash-Vorbereitung und Abbruchkriterium (Stand 2026-12-15)

Alle Messungen in diesem Abschnitt sind statisch (Build auf dem Pi, Kopien im Scratch-Ordner). **Kein Flash. Kein ST-LINK-Zugriff.** Der Kandidat `~/edgenode-oled-sensor-candidate/oled-Os.bin` (SHA-256 `400e9213…`) wurde nicht verändert. Der Neubau ergab dieselbe SHA-256.

**A. LIS2MDL-Empfindlichkeit: Konsequenzen für Umrechnung und Anzeige**

- Datenblattzeile `So`: −7 %, 1.5, +7 % mGauss/LSB (vom Nutzer aus DS12144 Rev. 6 abgelesen). **[BEWIESEN als Datenblattaussage]**, nicht am Board gemessen.
- Umrechnung im Testkandidaten: `mG = (raw × 3) / 2`, ganzzahlig, Abrundung zur Null. Der Rundungsfehler beträgt höchstens 0,5 mG.
- Die ±7 % Toleranz ist die größere Unsicherheit. Bei 500 mG bedeutet sie ±35 mG, bei 50 mG ±3,5 mG. Die Rundung spielt dagegen keine Rolle.
- **Folgerung:** Die Anzeige bleibt in ganzen mG. Am Code ändert sich nichts, der Kandidat bleibt unverändert.
- Die Werte sind **Nennwerte**, keine kalibrierten Feldstärken. Für Absolutwerte braucht es eine Kalibrierung am Board. Das ist nicht Teil dieses Schritts. Die Sichtprüfung kann Relativänderungen beurteilen, Absolutwerte nur mit ±7 %.
- Für die Beschleunigung gilt sinngemäß: 0,061 mg/LSB bei ±2 g (Datenblatt, [BEWIESEN als Datenblattaussage]). Die Rundung `(raw × 61) / 1000` liegt unter 1 mg. Die Toleranz des LSM6DSL ist in diesem Schritt **nicht geprüft**.

**B. Modul-Aufschlüsselung des `-Os`-Kandidaten**

Gemessen aus dem Symbol-Layout des fertigen ELF (`nm -S`), dedupliziert nach Adresse und Größe, weil Aliase (z. B. `_vfprintf_r` und `_vfiprintf_r`) sonst doppelt zählen:

| Gruppe | Flash B | RAM B |
|---|---|---|
| Eigene Module (ssd1306, HTS221/LSM6DSL/LIS2MDL-Treiber, i2c1-Port, sensor_port, board, core, main) | 6 533 | 1 032 |
| printf/stdio/malloc-Kette (newlib-nano) | 5 390 | 0 |
| Rest (Startup, libc-Rest, libgcc, Vektortabelle) | 2 016 | 159 |
| Summe der Gruppen | 13 939 | 1 191 |

Die Summe liegt rund 0,8 kB unter dem Textsegment (14 768 B). Der Rest ist nicht zugeordnet und bleibt offen.

**Ursache der printf-Kette:** In `firmware/third_party/st-mems/HTS221_driver.h`, Zeile 49, ist `#define USE_FULL_ASSERT_HTS221` **aktiv**. Damit wird `HTS221_assert_param(…)` in den Treiberfunktionen zu einem Aufruf von `HTS221_assert_failed`. Diese Funktion ruft `printf` auf (`HTS221_driver.c`, Zeile 962) und läuft bei einem Fehler in einer Endlosschleife. Die Kette `printf` → `vfprintf` → `malloc` → stdio kommt dadurch in das Abbild.

**Messung der Variante ohne diesen Assert (nur Scratch-Kopie, Kandidat unberührt):**

| Variante | Abbild | Sektor-0-Rest | printf-Symbole |
|---|---|---|---|
| A: aktueller Kandidat | 14 880 B | 1 504 B | vorhanden |
| B: `USE_FULL_ASSERT_HTS221` auskommentiert (nur Kopie) | **8 440 B** | 7 944 B | **nicht vorhanden** |

Die Differenz beträgt 6 440 B. Die printf-Symbolgruppe zählt 5 390 B. Der Rest von etwa 1 050 B gehört zu weiteren Teilen, die nur durch den Assert-Pfad mitkamen. Das ist **[PLAUSIBEL]**, nicht zerlegt.

**Entscheidung für den Nutzer (nicht umgesetzt):** Variante B ist eine Änderung an Drittanbieter-Code. Dafür braucht es einen Eintrag im `NOTICE.md`, eine neue Hash-Prüfung und einen neuen Kandidaten mit eigener statischer Prüfung und Freigabe. Eine Alternative wäre eine eigene `HTS221_assert_failed` im Port ohne `printf`. Empfehlung: Variante B, weil sie den Abbildumfang halbiert und die Endlosschleife aus dem Pfad nimmt.

**C. Schreibende Sensor-Konfiguration beim Start (einmal vor dem Rahmen, I²C1 100 kHz, PB8/PB9)**

| Sensor (7-Bit-Adresse) | Register (Adresse) | Geschriebene Bits | Zweck |
|---|---|---|---|
| HTS221 (`0x5F`) | CTRL_REG1 (`0x20`) | BDU = 1 (Bit 2); ODR = 01 (1 Hz, Bits 0–1); PD = 1 (Bit 7) | Blockaktualisierung, 1 Hz, Einschalten |
| LSM6DSL (`0x6A`) | CTRL3_C (`0x12`) | BDU = 1 (Bit 6) | Blockaktualisierung |
| LSM6DSL (`0x6A`) | CTRL1_XL (`0x10`) | FS_XL = 00 (±2 g, Bits 2–3); ODR_XL = 0100 (104 Hz, Bits 4–7) | Messbereich, Datenrate |
| LIS2MDL (`0x1E`) | CFG_REG_C (`0x62`) | BDU = 1 (Bit 4) | Blockaktualisierung |
| LIS2MDL (`0x1E`) | CFG_REG_A (`0x60`) | MD = 00 (Dauerbetrieb, Bits 0–1); ODR = 00 (10 Hz, Bits 2–3) | Betriebsmodus, Datenrate |

- Alle Änderungen sind **Lese-Modifizieren-Schreiben**. Die Treiber lesen das Register, setzen nur die genannten Bits und schreiben zurück. Andere Bits behalten ihren Ausgangswert. Das ist für HTS221 (`HTS221_Set_BduMode`, `HTS221_Set_Odr`, `HTS221_Activate`), LSM6DSL (`W_BDU`, `W_FS_XL`, `W_ODR_XL`) und LIS2MDL (`CFG_REG_A`/`CFG_REG_C`-Helfer) im Quelltext belegt.
- Die Bitpositionen stammen aus Datenblatt und Treiberdefinitionen. Am Board ist kein Bit einzeln geprüft.
- **Skalierung HTS221:** Temperatur und Feuchte kommen aus `HTS221_Get_Temperature` und `HTS221_Get_Humidity`. Diese Funktionen werten die Kalibrierregister aus. Der Treiberkommentar sagt, dass der Rückgabewert durch 10 zu teilen ist, also in 0,1 °C bzw. 0,1 %RH. **[BEWIESEN als Treiberaussage]**, am Board ungemessen.
- Ohne diese Schreibzugriffe liefern die Sensoren keine Messwerte. Der WHO_AM_I-Test kam ohne sie aus.

**D. Flash-Vorbereitung (Prüfstand, ohne Flash)**

1. **Kandidat:** `~/edgenode-oled-sensor-candidate/oled-Os.bin`, 14 880 B, SHA-256 `400e9213…`, Vektorkopf SP `0x20020000`, Reset `0x08002945` (Thumb). `-O2` (16 972 B) passt **nicht** in Sektor 0 und ist nicht zulässig.
2. **Sektor-0-Rücklesen vor dem Flash:** OpenOCD `dump_image` für 16 384 B aus `0x08000000`. Erwarteter Zustand nach dem Restore aus 2.17: SHA-256 der ersten 16 384 B `ec647d4c…`. Weicht der Befund ab, wird nicht geflasht. Der Befund wird dokumentiert.
3. **Restore-Abbild:** `~/edgenode/backup/flash-0x08000000-1M.bin` (1 048 576 B, SHA-256 `495b6cf9…`). `tools/restore-backup.sh` (Modus `sector0`, 16 384 B) braucht `EDGE_RESTORE_EXECUTE=1` und eine eigene Freigabe.
4. **Flash-Rahmen:** `tools/flash.sh` zuerst ohne `EDGE_FLASH_EXECUTE` (Prüfung und Befehl), danach mit Freigabe. Die Belegungsprüfung von `ttyACM0` und ST-LINK läuft im Skript.
5. **Konsolenlesen:** eigene Freigabe. Der Mitschnitt läuft vor dem Reset, 60 s.
6. **Sichtprüfung des Displays** durch den Nutzer.
7. **Rahmenzeiten:** 3 000 ms, Slots 0 / 250 / 500 / 750 / 1 000 ms wie in 2.18. Die Renderzeit ist eine Abschätzung: 1 024 Datenbytes bei 100 kHz ≈ 0,1 s **[PLAUSIBEL]**, ungemessen.

**E. Abbruchkriterium für den 3-s-Testlauf (Sensoren, OLED, UART)**

Der Lauf wird abgebrochen, sobald eines der folgenden Kriterien zutrifft. Danach wird das Board nicht weiter betrieben. Der Restore braucht eine eigene Freigabe.

1. In der Startzeile steht `SETUP bits` ungleich 0 (eine Konfigurationsschreibung ist fehlgeschlagen).
2. In den Rahmenzeilen steht `HTS rc=1`, `LSM rc=1` oder `LIS rc=1` in drei aufeinanderfolgenden Rahmen (9 s).
3. Es kommt länger als 4 s keine neue `F`-Zeile (Rahmen ist 3 s lang, also Stillstand).
4. Nach dem Reset kommt länger als 10 s keine UART-Ausgabe, oder die Startzeile wiederholt sich (Neustartschleife).
5. Das Display zeigt nach 2 Rahmen (6 s) nicht die 4 Zeilen, oder die Anzeige ist leer oder fehlerhaft. **Hinweis:** Schreibfehler des OLED meldet der Kandidat nicht über die UART-Zeile, nur der interne Rückgabewert wird gespeichert. Deshalb ist die Sichtprüfung Pflicht.
6. HTS221-Temperatur außerhalb 0,0 bis 50,0 °C oder Feuchte außerhalb 5 bis 95 %RH über drei Rahmen. Das Plausibilitätsband ist ein **Vorschlag**, nicht belegt.
7. Alle drei Achsen von LSM6DSL **und** LIS2MDL zeigen über 10 Rahmen (30 s) denselben Wert. Das ist ein Hinweis auf einen festgefahrenen Datenkanal, weil dann keine Aktualisierung stattfindet.
8. Nur für die 5-V-Demo: eigene Grenzen für Stromaufnahme und Erwärmung, festzulegen vor der Demo.

Der Testlauf hat **keinen Watchdog**. Ein Hänger wird nicht automatisch zurückgesetzt. Das Abbruchkriterium Nr. 4 greift deshalb auch bei Stillstand.

**F. Offene Punkte und Stand**

- Entscheidung über die HTS221-Assert-Variante (B oder eigene `assert_failed`), siehe B. Ohne diese Entscheidung bleibt das Abbild bei 14 880 B.
- Restrest in Sektor 0 bei Variante A: 1 504 B. Jede Erweiterung kann die Option A verletzen.
- Nicht zugeordnete ca. 0,8 kB im Textsegment.
- LSM6DSL-Toleranz nicht geprüft.
- Die Bitpositionen der Konfiguration sind nicht einzeln am Board geprüft.
- Rahmen- und Renderzeiten sind ungemessen.

**G. Pi-Stand und Schutzregeln**

Alle Scratch-Ordner auf dem Pi (`~/edgenode-oledbreak`, `~/edgenode-oledmap`, `~/edgenode-varA`, `~/edgenode-varB`, `~/edgenode-dd`), die Quellarchive und die Hilfsskripte sind entfernt. Der Kandidat `~/edgenode-oled-sensor-candidate/` (`oled-Os.bin`, `oled-Os.elf`) ist unverändert. `~/edgenode-whoami-candidate/` ist unverändert. `<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert. Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`) sind unverändert. `LPS22HB`, `NAU88C10` und `STSAFE-A100` sind unberührt. D7 bleibt gesperrt. E-065 bleibt bis Projektende zurückgestellt.

### 2.20 Variante B des OLED-Sensor-Kandidaten (Assert aus, statisch geprüft, Stand 2026-12-15)

Variante B ist die Variante aus 2.19 B mit deaktiviertem HTS221-Assert. Sie wurde in einer **Scratch-Kopie** gebaut. Der Repo-Pfad ist unverändert. **Kein Flash. Kein ST-LINK- oder SWD-Zugriff.**

**A. Änderung**

- Nur in der Scratch-Kopie: `firmware/third_party/st-mems/HTS221_driver.h`, Zeile 49. `#define USE_FULL_ASSERT_HTS221` ist auskommentiert.
- Der Repo-Pfad hat den aktiven Schalter weiterhin. Das ist beabsichtigt, weil die Übernahme eine eigene Freigabe braucht.
- Hashes: Original `dbf08e37…`, Scratch-Kopie `ec5cee97…`. `HTS221_driver.c` (`bfacef80…`) ist unverändert.
- Der Hinweis steht im `firmware/third_party/st-mems/NOTICE.md`, Abschnitt „Anpassung Variante B“.

**B. Ergebnisse der statischen Prüfung (Pi, `-Wall -Wextra`)**

| Prüfpunkt | `-Os` | `-O2` |
|---|---|---|
| Compile-Warnungen | 0 | 0 |
| Compile-Fehler | 0 | 0 |
| Linker-Ausgabe | leer | leer |
| HAL-Symbole | 0 | 0 |
| `printf`/`malloc`/Assert-Symbole | 0 | 0 |
| Binärgröße (`.bin`) | **8 440 B** | 10 524 B |
| Sektor 0 (16 384 B), frei | **7 944 B** | 5 860 B |
| Passt in Sektor 0 (Option A) | ja | ja |
| SHA-256 | `1092494d…` | `992ca9b1…` |
| `text` / `data` / `bss` | 8 440 / 0 / 1 080 | 10 524 / 0 / 1 080 |
| Vektorkopf | SP `0x20020000`, Reset `0x08001179` | SP `0x20020000`, Reset `0x080014A5` |

**Entscheidung für den Kandidaten:** `-Os`. Die Größe ist kleiner und die Sektor-0-Reserve größer. `-O2` passt ebenfalls in Sektor 0, bleibt aber die zweite Option.

**C. Stack und RAM**

- Tiefster Stack-Pfad (`-Os`): `main` 124 B über `ssd1306_WriteString` → `ssd1306_WriteChar` → `ssd1306_DrawPixel`. Die größte Treiberkette ist `HTS221_Get_Measurement` mit 112 B. Der Interrupt-Anteil bleibt Schätzung (ca. 104 B), weil keine Interrupts genutzt werden.
- Statisches RAM: `data` 0 B + `bss` 1 080 B = **1 080 B**.
- Mit 8 KB Stack-Reserve ergibt sich **9 272 B**. Das entspricht ca. **7,9 %** des Planungsbudgets 115,2 KB (1024-Basis: 117 965 B) und ca. **7,5 %** der 120-KB-Schwelle (ADR-01, Kriterium 2; 122 880 B). Beide Werte werden getrennt geführt, wie in 2.2 vereinbart.

**D. Modul-Aufteilung (Symbolsumme, dedupliziert, nur `-Os`, Vergleich zu 2.19 B)**

| Gruppe | Variante A (2.19 B) | Variante B |
|---|---|---|
| Eigene Module (ssd1306, Sensor-Treiber, Ports, main) | 6 533 B | ca. 6 500 B (Symbolsumme, nicht erneut dedupliziert) |
| printf/stdio/malloc-Kette | 5 390 B | **0 B** |
| Rest (Startup, libc-Rest, libgcc) | 2 016 B | ca. 3 190 B (gemessen als Gesamtdifferenz, nicht erneut aufgeschlüsselt) |

Die Einsparung von 6 440 B (14 880 → 8 440) entspricht der printf-Gruppe plus dem Assert-Pfad. Die Feinaufteilung der Restgruppe ist nicht erneut gemessen.

**E. Scratch-Kopie und Kandidat**

- Kandidat: `~/edgenode-oled-b-candidate/oled-B-Os.bin` (8 440 B, SHA-256 `1092494d…`) und `oled-B-Os.elf`.
- Die früheren Kandidaten bleiben unverändert: `~/edgenode-oled-sensor-candidate/` (`400e9213…`, Variante A) und `~/edgenode-whoami-candidate/` (`6d769c27…`).
- Der Pi enthält keine temporären Scratch-Ordner, Archive oder Skripte mehr.

**F. Voraussetzungen für einen späteren Flash (noch nicht freigegeben)**

1. **Eigene Freigabe für Variante B.** Sie gilt für genau das Abbild `1092494d…`, nicht für die Variante A.
2. **Sektor-0-Rücklesen vor dem Flash** per OpenOCD `dump_image`. Erwarteter Zustand: SHA-256 der ersten 16 384 B `ec647d4c…` (Restore-Stand aus 2.17). Weicht der Befund ab, wird nicht geflasht.
3. **Prüfung der acht Abbruchkriterien aus 2.19 E** vor dem Lauf festlegen und dokumentieren: Setup-Bits, Sensor-rc in drei Rahmen, Stillstand über 4 s, UART-Ausgabe über 10 s, Sichtprüfung des OLED, Plausibilität HTS221, festgefahrene Datenkanäle, Stromaufnahme nur für die 5-V-Demo.
4. **Restore-Bereitschaft** über `tools/restore-backup.sh` (Modus `sector0`, `EDGE_RESTORE_EXECUTE=1`), eigene Freigabe.
5. **Konsolenlesen** über `/dev/ttyACM0` (115 200 Bd) mit eigener Freigabe, Mitschnitt vor dem Reset.
6. **Sichtprüfung** des Displays durch den Nutzer.
7. **Übernahme der Anpassung in den Repo-Pfad** nur mit eigener Freigabe, mit neuer Hash-Tabelle und neuer statischer Prüfung.

**G. Schutzregeln**

Kein Flash. Kein ST-LINK- oder SWD-Zugriff. Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`) unverändert. `<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst. `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. D7 gesperrt. E-065 bis Projektende zurückgestellt.

### 2.21 Hardware-Test Variante B: Rücklese, Flash, Mitschnitt (Zwischenstand, Stand 2026-12-15)

Der Lauf ist abgeschlossen: Rücklese, Flash, Mitschnitt, Sichtprüfung durch den Nutzer und Restore auf den Ausgangszustand. Das Ergebnis steht in G.

**A. Sektor-0-Rücklese vor dem Flash**

- OpenOCD `dump_image`, 16 384 B aus `0x08000000`. Vorab: keine Belegung von `ttyACM0` oder des ST-LINK.
- SHA-256 der 16 384 B: **`ec647d4c…`**, identisch mit dem Erwartungswert (Restore-Stand aus 2.17). Freigabe zum Flash erteilt.

**B. Flash über `tools/flash.sh`**

- Abbild `~/edgenode-oled-b-candidate/oled-B-Os.bin`, 8 440 B, SHA-256 `1092494d…`, SP `0x20020000`, Reset `0x08001179`.
- Probelauf ohne Schreibfreigabe: Prüfungen OK, Backup-Prüfsumme `495b6cf9…` OK, kein Prozess hält `ttyACM0` oder den ST-LINK.
- Schreibvorgang mit `EDGE_FLASH_EXECUTE=1`: `Programming Finished`, **`Verified OK`**, Reset.
- Gerät `0x30006441`, Flash 1 024 kB.

**C. Mitschnitt und Reset (115 200 Bd, 8N1, 1 177 B in 75 s, Aufnahme vor dem Reset gestartet)**

Die Ausgabe enthält zuerst Pufferreste vor dem Start: einen Vendor-Banner (`MXChip - Microsoft IoT Developer Kit`) und ein Bruchstück einer Zeile. Der Lauf von Variante B beginnt danach mit:

```
OLEDSENSOR-TEST start (lokal, I2C1 100 kHz, PB8/PB9, 3-s-Rahmen)
INIT bus rc=0
SETUP bits=0x00000000
F 1 HTS rc=0 LSM rc=0 LIS rc=0
F 2 … F 24 jeweils HTS rc=0 LSM rc=0 LIS rc=0
```

- 24 Rahmen in Folge, Zählerwerte lückenlos 1 bis 24 in rund 75 s. Das passt zum 3-s-Rahmen.
- Keine Fehlerzeile, keine Neustartschleife, keine Ausgabeunterbrechung im Mitschnitt.

**D. Bewertung der acht Abbruchkriterien aus 2.19 E**

| Nr. | Kriterium | Befund | Bewertung |
|---|---|---|---|
| 1 | `SETUP bits` ungleich 0 | `0x00000000` | nicht ausgelöst |
| 2 | `rc=1` bei HTS, LSM oder LIS in drei Rahmen in Folge | keine Fehlerzeile in 24 Rahmen | nicht ausgelöst |
| 3 | Keine neue `F`-Zeile über 4 s | Zähler lückenlos, rund 3 s je Rahmen | nicht ausgelöst **[PLAUSIBEL]**, Zeitstempel fehlen im Protokoll |
| 4 | Keine UART-Ausgabe über 10 s oder Neustartschleife | eine Startzeile, durchgehende Ausgabe | nicht ausgelöst |
| 5 | Display zeigt nicht die 4 Zeilen | **nicht geprüft** | **offen, Sichtprüfung durch den Nutzer** |
| 6 | HTS-Temperatur oder -Feuchte unplausibel | **nicht prüfbar**: Messwerte stehen nicht im UART-Protokoll | **offen, nur über das Display** |
| 7 | Alle Achsen von LSM6DSL und LIS2MDL 10 Rahmen lang gleich | **nicht prüfbar** aus dem UART-Protokoll | **offen, nur über das Display** |
| 8 | Stromaufnahme und Erwärmung (nur 5-V-Demo) | nicht Teil dieses Laufs | nicht zutreffend |

**Lücke:** Der Kandidat gibt pro Rahmen nur die Rückgabecodes aus, keine Messwerte. Die Kriterien 6 und 7 können deshalb nur über das Display bewertet werden. Für künftige Kandidaten sollte die UART-Zeile die Messwerte enthalten. Das ändert aber das Abbild und braucht eine neue Freigabe.

**E. Offene Punkte vor dem Restore**

1. **Sichtprüfung des Displays** durch den Nutzer: vier Zeilen (`Font_6x8`), Temperatur und Feuchte, Beschleunigung, Magnetfeld, Statuszeile mit Rahmenzähler. Die Anzeige ist nicht lesbar oder fehlt, dann ist Kriterium 5 ausgelöst.
2. **Restore** auf den Ausgangszustand über `tools/restore-backup.sh` (`EDGE_RESTORE_EXECUTE=1`, Quelle `495b6cf9…`). Er ist im Auftrag vorgesehen und wird nach der Sichtprüfung ausgeführt. Das Board läuft bis dahin mit Variante B weiter.
3. **Aufräumen** der Mitschnitte auf dem Pi erst nach dem Restore.

**F. Schutzregeln (bisher eingehalten)**

`<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst. Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`) unverändert. `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. D7 gesperrt. E-065 bis Projektende zurückgestellt.

**G. Abschluss (Stand 2026-12-15)**

- **Sichtprüfung (Nutzer):** Das Display zeigt Temperatur und Luftfeuchtigkeit. Beim Anheben des Boards ändern sich die Werte. Damit sind Kriterium 5 (Anzeige) bestanden und der Verdacht auf festgefahrene Beschleunigungs- und Magnetdaten (Kriterium 7) entkräftet. **[BEWIESEN als Nutzerbeobachtung]**. Die ACC-Werte (Beschleunigung, mg) hat der Nutzer ebenfalls am Display gesehen. Konkrete Zahlen sind nicht protokolliert. Die Temperatur- und Feuchtewerte hat der Nutzer aus dem Gedächtnis angegeben: rund 22 °C und rund 41,7 %RH. **[Nutzerangabe aus dem Gedächtnis, nicht protokolliert]**. Beide Werte liegen im Plausibilitätsband von Kriterium 6 (0,0 bis 50,0 °C, 5 bis 95 %RH). Kriterium 6 gilt damit als erfüllt, allerdings nur nach dieser Angabe.
- **Restore:** `tools/restore-backup.sh`, Modus `sector0`, 16 384 B aus `495b6cf9…`, `verified 16384 bytes`, `reset run`.
- **Kontrolle nach dem Restore:** Rücklese von Sektor 0 per OpenOCD, SHA-256 `ec647d4c…`, identisch mit dem Ausgangswert.
- **Pi:** Der Scratch-Ordner `~/edgenode-readback/` (Rücklesedatei, Mitschnitt `boot.raw`, Skripte, Logs) ist entfernt. Keine temporären Archive oder Skripte liegen mehr im Home-Verzeichnis. Die Kandidaten `~/edgenode-oled-b-candidate/` (`1092494d…`), `~/edgenode-oled-sensor-candidate/` (`400e9213…`) und `~/edgenode-whoami-candidate/` (`6d769c27…`) sind unverändert.
- **Offen für künftige Läufe:** Die UART-Zeile enthält keine Messwerte. Für eine numerische Plausibilitätsprüfung (Kriterium 6) müsste der Kandidat die Werte ausgeben. Das wäre ein neues Abbild mit eigener Freigabe.
- **Schutzregeln:** `<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert. Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`) unverändert. `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. D7 gesperrt. E-065 bis Projektende zurückgestellt.

### 2.22 Schritt 1: Lokale 5-V-OLED-Demo (Arbeitsgrundlage, Stand 2026-12-15)

Diese Beschreibung ist eine Arbeitsgrundlage. Sie ist **nicht freigegeben**. Eine Demo braucht eine eigene Freigabe mit Abbruchkriterien (Abschnitt E). Es wird nichts geflasht und nicht gemessen.

**A. Ausgangsbasis (verifiziert)**

- Abbild: Variante B, `~/edgenode-oled-b-candidate/oled-B-Os.bin`, 8 440 B, `-Os`, SHA-256 `1092494d…`.
- Auf dem Board geflasht, verifiziert und nach dem Test per Restore auf `ec647d4c…` zurückgesetzt (Abschnitt 2.21). Das Board läuft also aktuell mit dem Ausgangszustand, nicht mit Variante B.
- Bus: I²C1, 100 kHz, PB8 (SCL) und PB9 (SDA). Geräte: SSD1306 `0x3C`, HTS221 `0x5F`, LSM6DSL `0x6A`, LIS2MDL `0x1E`.
- Anzeige: 4 Zeilen `Font_6x8` bei y = 0, 16, 32, 48.

**B. Ablauf im 3-s-Rahmen**

| Zeit | Aktion | Buszugriff |
|---|---|---|
| 0 ms | HTS221 lesen (Temperatur, Feuchte) | ja |
| 250 ms | LSM6DSL lesen (Beschleunigung) | ja |
| 500 ms | LIS2MDL lesen (Magnetfeld) | ja |
| 750 ms | freier LPS22HB-Slot | **nein** |
| 1 000 ms | OLED zeichnen, UART-Zeile | ja (nur Schreiben) |
| bis 3 000 ms | Leerlauf | nein |

- Beim Start einmalig: Konfiguration der drei Sensoren (siehe 2.19 C). Dabei werden Bits in CTRL-Registern gesetzt, andere Bits bleiben erhalten.
- **Belegt:** Temperatur und Luftfeuchtigkeit ändern sich sichtbar. Beim Anheben des Boards ändern sich auch die Beschleunigungswerte. Das hat der Nutzer am Display beobachtet. Konkrete Zahlen liegen nicht vor.
- Der Nutzer hat rund 22 °C und 41,7 %RH aus dem Gedächtnis angegeben. Das ist **keine protokollierte Messung**.

**C. Pflicht zur Sichtprüfung**

- Der Kandidat meldet OLED-Schreibfehler nicht. Die UART-Zeile zeigt nur den Rahmenzähler und die Rückgabecodes der Sensoren.
- Deshalb gilt: Ohne Sichtprüfung des Displays ist kein Demo-Lauf bewertet. Die Sichtprüfung deckt die Kriterien 5 bis 7 aus 2.19 E ab.

**D. Numerische Ausgabe: eigene Freigabe nötig**

- Der aktuelle Kandidat gibt keine Messwerte über die UART aus. Sie stehen nur am Display.
- Eine Ausgabe der Messwerte im UART-Mitschnitt ist eine Änderung am Abbild. Sie braucht ein neues Abbild mit eigener statischer Prüfung, Hash, Freigabe und Flash.

**E. Randbedingungen für die 5-V-Demo**

- Versorgung: 5 V, ohne WLAN, ohne Cloud, rein lokal.
- Vor dem Start festzulegen und freizugeben: Stromaufnahme-Grenze, Temperatur-Grenze des Boards, Laufzeit, Aufbau und Protokoll.
- Abbruchkriterien aus 2.19 E gelten. Zusätzlich für die Demo: Stromaufnahme oder Erwärmung über der freigegebenen Grenze stoppt den Lauf.
- Vor jedem Flash braucht es die Sektor-0-Rücklese gegen `ec647d4c…`, die Restore-Bereitschaft und die Konsolenfreigabe (siehe 2.20 F).

**F. Einschränkungen von Variante B**

- Messwerte sind **Nennwerte**. Der LIS2MDL hat eine Empfindlichkeit von 1,5 mG/LSB mit ±7 % Toleranz (2.19 A). Bei 500 mG bedeutet das ±35 mG.
- Die Temperatur- und Feuchtewerte sind kalibriert im Treiber, aber am Board nicht numerisch geprüft.
- Die Beschleunigung ist für Lagekontrolle geeignet, nicht für Schwingungsmessung (Abtastung alle 3 s, ±2 g).

**G. Offene Punkte für Schritt 1**

- Freigabe des Demo-Aufbaus (Ort, Versorgung, Dauer).
- Festlegung der Stromaufnahme- und Temperaturgrenzen.
- Entscheidung, ob numerische Werte ausgegeben werden sollen (neues Abbild).

### 2.23 Schritt 2: Einordnung der reinen C-Bausteine für Phase 2 (Arbeitsgrundlage, Stand 2026-12-15)

**A. Bausteine und Status**

| Baustein | Ort im Repo | Status |
|---|---|---|
| `i2c1_poll` (Polling, Registerebene) | `firmware/platform/stm32f412rg/` | nicht im CMake, nicht im Release-Pfad |
| `ssd1306_port_i2c1` (Port des SSD1306 über I²C1) | `firmware/platform/stm32f412rg/` | nicht im CMake, nicht im Release-Pfad |
| `sensor_port_i2c1` (Port für HTS221, LSM6DSL, LIS2MDL) | `firmware/platform/stm32f412rg/` | nicht im CMake, nicht im Release-Pfad |
| `ssd1306` (Treiber, `Font_6x8`) | `firmware/third_party/ssd1306/` | nicht im CMake; Konfiguration nur `Font_6x8` |
| HTS221, LSM6DSL, LIS2MDL (ST-Treiber) | `firmware/third_party/st-mems/` | nicht im CMake |
| `oled_sensor` Variante B (Testabbild) | `tests/oled_sensor/` | Testcode, nicht im Release-Pfad |

- Der Release-Pfad (`firmware/CMakeLists.txt`, `firmware/app/main.cpp`) ist unverändert. Das Release-Abbild `736c657a…` ist unberührt.
- Der Testcode ist **kein** Phase-2-Anwendungscode. Er enthält nur den Zeitplan und die Anzeige für den Test. Die Phase-2-Logik (Zustandsmaschine, Auswertung, Datenweitergabe) fehlt noch.

**B. Speicher- und Budgetrechnung (Variante B, `-Os`)**

- Abbild: 8 440 B in Sektor 0 (16 384 B), 7 944 B frei.
- Statisches RAM: `data` 0 B + `bss` 1 080 B = **1 080 B**.
- Stack-Reserve: 8 192 B. Summe: **9 272 B**.
- Planungsbudget 115,2 KB (1024-Basis: 117 965 B): **rund 7,9 %** belegt.
- 120-KB-Schwelle (ADR-01 Kriterium 2, 122 880 B): **rund 7,5 %**. Die beiden Grenzen werden getrennt geführt (siehe 2.2).
- Die 12,8 KB SRAM-Reserve sind im Planungsbudget schon enthalten. Der Testcode belegt davon nur einen kleinen Teil.

**C. Offene Feinaufteilung der Variante B**

- Die Zuordnung der Restgruppe (Startup, libc-Rest, libgcc) ist für Variante B **nicht dedupliziert** nachgemessen. Gemessen ist nur die Gesamtdifferenz zu Variante A (6 440 B).
- Die Gruppe „Eigene Module“ ist für Variante B als Symbolsumme von etwa 6 500 B bekannt, nicht dedupliziert.
- Diese Feinaufteilung ist **offen**. Sie beeinflusst die Speichersumme nicht, weil die RAM-Zahl aus dem Linker-Ergebnis stammt. Sie ist nur für die Flash-Aufteilung relevant.

**D. Einordnung für Phase 2**

- Die Bausteine sind Vorstufen. Eine Übernahme in den Phase-2-Pfad braucht: Einbindung in CMake (eigener Schritt), Anpassung der Startlogik, Ablöse des Testcodes durch Anwendungscode.
- Die Anpassung in `HTS221_driver.h` (Assert aus, Variante B) ist nur im Kandidaten vorhanden. Die Übernahme in den Repo-Pfad braucht eine **eigene Freigabe**, neue Hash-Tabelle und neue statische Prüfung (siehe `firmware/third_party/st-mems/NOTICE.md`).
- Die Ausgabe numerischer Messwerte, eine Zustandsmaschine und eine Datenweitergabe sind eigene Schritte mit eigenen Freigaben.

**E. Netz, WLAN und Phasengrenzen**

- **MQTT über das Netz** bleibt auf spätere Schritte verschoben. Eine Netzanbindung über MQTT ist in dieser Phase nicht enthalten. Nach früherer Festlegung kommt Mosquitto frühestens in Phase 4.
- **WLAN (`D7`)** bleibt gesperrt. Die Herstellerfirmware zeigt einen WLAN-Verbindungsaufbau, aber das gehört nicht zum lokalen Pfad.
- Die lokale Phase-2-Firmware kommt ohne Netz aus.

**F. Schutzregeln für diesen Schritt**

- Kein Flash, kein ST-LINK- oder SWD-Zugriff. Keine Änderung an CMake oder am Release-Pfad.
- Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`, 1 048 576 B) unverändert.
- `<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst.
- `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. `D7` gesperrt. `E-065` bis Projektende zurückgestellt.

### 2.24 5-V-OLED-Demo-Lauf Variante B (Stand 2026-12-15, abgeschlossen mit Einschränkung)

Der Testlauf ist abgeschlossen. Die Sichtprüfung ist bestanden. **Nicht erfüllt:** der 5-V-Standalone-Aufbau mit Strom- und Temperaturgrenzen. Der Lauf fand am USB-Aufbau des Pi statt.

**A. Sektor-0-Rücklese vor dem Flash**

- OpenOCD `dump_image`, 16 384 B, SHA-256 `ec647d4c…`. Identisch mit dem Erwartungswert. Weitergemacht.

**B. Flash über `tools/flash.sh`**

- Abbild `~/edgenode-oled-b-candidate/oled-B-Os.bin`, 8 440 B, SHA-256 `1092494d…`, SP `0x20020000`, Reset `0x08001179`.
- Probelauf: alle Prüfungen OK, kein Prozess hält `ttyACM0` oder den ST-LINK.
- Schreiben mit `EDGE_FLASH_EXECUTE=1`: `Verified OK`, Reset.

**C. Mitschnitt nach dem Reset (115 200 Bd, 8N1, 60 s)**

- Startzeile `OLEDSENSOR-TEST start`, `INIT bus rc=0`, `SETUP bits=0x00000000`.
- Frames 1 bis 24 in Folge, jeweils `HTS rc=0 LSM rc=0 LIS rc=0`. Keine Neustartschleife.
- Die Zeilen davor sind Reste des vorherigen Laufs (Zähler 31 bis 35), die noch im USB-Puffer standen.

**D. Abbruchkriterien aus 2.19 E (Stand)**

| Nr. | Kriterium | Befund |
|---|---|---|
| 1 | Setup-Bits ungleich 0 | nicht ausgelöst (`0x00000000`) |
| 2 | `rc=1` in drei Rahmen | nicht ausgelöst |
| 3 | Stillstand über 4 s | nicht ausgelöst, Zähler lückenlos **[PLAUSIBEL]** |
| 4 | UART-Ausgabe über 10 s, Neustartschleife | nicht ausgelöst |
| 5 | Display zeigt nicht die 4 Zeilen | **nicht ausgelöst**: Nutzer bestätigt die Anzeige |
| 6 | Temperatur oder Feuchte unplausibel | **nicht ausgelöst** nach Nutzerangabe (22 °C, 41,7 %RH aus dem Gedächtnis). Numerisch nicht protokolliert |
| 7 | Achsen gleich über 10 Rahmen | **nicht ausgelöst**: Beschleunigung und Magnetfeld ändern sich am Display, Nutzer bestätigt |
| 8 | Strom oder Erwärmung über Grenze | **nicht bewertbar**: keine Grenzen festgelegt, keine Messung |

**E. Demo-Randbedingungen (Stand, nicht abgeschlossen)**

- Die Versorgung ist **nicht** als 5-V-Standalone-Aufbau dokumentiert. Das Board hängt am ST-LINK-/USB-Anschluss des Pi. Ein Standalone-Aufbau mit 5 V ist damit noch nicht belegt.
- Stromaufnahme und Temperatur wurden nicht gemessen. Grenzwerte sind nicht freigegeben.
- Ohne Freigabe von Aufbau, Strom- und Temperaturgrenzen ist die Demo **nicht bewertbar**.
- Ohne Sichtprüfung ist Kriterium 5 nicht erfüllt, und die Kriterien 6 und 7 bleiben offen.

**F. Ergebnis und Restore**

- **Sichtprüfung (Nutzer):** Temperatur, Luftfeuchtigkeit, Beschleunigung und Magnetfeld sind auf dem Display ablesbar. Die Anzeige funktioniert im Testlauf.
- **Restore:** `tools/restore-backup.sh`, Modus `sector0`, 16 384 B aus `495b6cf9…`, `verified 16384 bytes`, `reset run`.
- **Kontrolle:** Rücklese von Sektor 0 nach dem Restore, SHA-256 `ec647d4c…`, identisch mit dem Ausgangswert.
- **Pi:** `~/edgenode-readback/` (Rücklesedatei, Mitschnitte, Skripte, Logs) entfernt. Die Kandidaten `1092494d…`, `400e9213…` und `6d769c27…` sind unverändert.

**G. Offen für eine echte 5-V-Demo**

1. Standalone-Aufbau beschreiben (Versorgung ohne USB des Pi, Dauer, Ort).
2. Grenzen für Stromaufnahme und Temperatur des Boards festlegen und freigeben.
3. Erst danach kann Kriterium 8 bewertet werden. Der Lauf in 2.24 zählt nur als USB-Testlauf.

**H. Schutzregeln (eingehalten)**

`<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst. Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`) unverändert. `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. `D7` gesperrt. `E-065` bis Projektende zurückgestellt.

### 2.25 5-V-Standalone-Aufbau und Grenzen für Abbruchkriterium 8 (Spezifikation, Stand 2026-12-15)

**Status: vorbereitete Spezifikation, nicht freigegeben, nicht geflasht.** Der Aufbau und die Grenzen gelten erst nach einer eigenen Freigabe. Einige Werte sind Vorgaben des Nutzers und **nicht gemessen**. Das ist unten gekennzeichnet.

**A. Versorgung**

- **Quelle:** geregelte 5-V-DC-Quelle, Spannungsfenster **4,75 bis 5,25 V**, Nennwert **5,0 V DC**. Vorgabe des Nutzers.
- **Weg:** vollständig ohne USB-Verbindung zum Pi. Der Pi, der ST-LINK und das USB-Kabel sind beim Standalone-Lauf getrennt.
- **Eingang belegt (Schaltplan Blatt 1, Details in 2.26):** Der einzige 5-V-Netzeingang auf Blatt 1 ist die Netzklemme **VBUS** der USB-Buchse. Eine eigene 5-V-Klemme ist dort nicht zu finden. Die Einspeisung darf keine Rückspeisung in den USB-Anschluss zum Pi erzeugen (siehe 2.26 A).
- **Netz:** rein lokal. Kein WLAN (`D7` gesperrt), keine Cloud, kein Netzanschluss des Boards.
- **Abbild:** Variante B, `~/edgenode-oled-b-candidate/oled-B-Os.bin`, 8 440 B, `-Os`, SHA-256 `1092494d…`. Der Ablauf ist der in 2.22 beschriebene 3-s-Rahmen mit freiem LPS22HB-Slot bei 750 ms ohne Buszugriff, Anzeige bei 1 000 ms, 4 Zeilen `Font_6x8` auf `SSD1306` `0x3C`.

**B. Ort und Mechanik**

- Trockene, gut belüftete, nicht leitende Arbeitsfläche. Keine Kontaktflächen aus Metall unter dem Board.
- Abstand zu starken magnetischen Störquellen, Spulen, Motoren und Netzteilen mit Trafo. Ziel: Die Magnetwerte bleiben innerhalb des Nennwert-Rahmens (1,5 mG/LSB, ±7 %) nachvollziehbar.
- Das Board liegt flach und ruhig. Für die Beschleunigungswerte ist keine Bewegung vorgesehen, außer der Sichtprüfung beim Anheben.

**C. Dauer und Überwachung**

- Zeitfenster **5 bis 15 Minuten** pro Durchlauf. Kürzer wäre bei einem Abbruch besser.
- **Durchgängige Sichtprüfung** des 3-s-Rahmens, weil OLED-Schreibfehler nicht gemeldet werden. Die Anzeige muss in jedem Rahmen 4 Zeilen zeigen.
- Kontrolliertes Abschalten am Ende: Versorgung aus, dann Notiz im Protokoll.

**D. Grenzen für Abbruchkriterium 8 (Vorgabe des Nutzers, nicht gemessen)**

| Größe | Grenze | Abbruchbedingung |
|---|---|---|
| Versorgungsstrom | **I_max = 500 mA** bei 5,0 V DC | Überschreiten des Stromlimits |
| Spannung | 4,75 bis 5,25 V | Spannungseinbruch aus dem Fenster |
| Stromverlauf | — | sprunghafter Stromanstieg, Display-Flackern |
| Temperatur | **T_max = 50 °C** an MCU, Spannungsregler und OLED-Modul (Raumtemperatur) | Überschreiten von 50 °C, spürbare Überhitzung |
| Sinnesprüfung | — | Geruch, Rauch, Verfärbung |

- **Nicht gemessen:** Die Stromaufnahme des Boards mit OLED und drei Sensoren ist im Repo nicht belegt. Die 500-mA-Grenze ist eine Vorgabe. Ob sie den Normalbetrieb zulässt, muss im Lauf an einem Strommessgerät geprüft werden.
- **Messung:** Ein Strommessgerät in der Versorgungsleitung und ein Temperaturfühler oder Infrarotthermometer an MCU, Regler und OLED sind nötig. Beides ist bisher nicht festgelegt.

**D2. Stromangaben ohne Messbeleg (nicht verwendbar als Nachweis)**

- Der Nutzer hat angegeben: Mittelwert im WLAN-Sendebetrieb 100 bis 150 mA, Spitze beim Verbindungsaufbau bis etwa 350 mA.
- **Herkunft der 350-mA-Spitze:** Der Wert stammt aus einer Google-Suche. Eine KI-Antwort hat ihn bestätigt, **mit dem Vorbehalt, dass keine weiteren Sensoren angeschlossen sind**. Das ist eine allgemeine Auskunft, **keine Messung am Board**. Sie ist kein Beleg.
- Die Mittelwerte 100 bis 150 mA sind ebenfalls ohne Messbeleg übernommen. Ihre Quelle ist nicht angegeben.
- **Quellenprüfung (2026-12-15, abgeschlossen):** Das Datenblatt liegt als `docs/quellen/pdf/EMW3166-DS0047EN.pdf` vor (SHA-256 `84aea833…`, 1 775 762 B). Die Stromwerte stehen in **Tabelle 8** „Power Consumption in Typical Operation Mode“ (Abschnitt 2.3.2, S. 13). Ausgelesen (Spalte „3V3“, also Modulseite 3,3 V, nicht 5 V):
  - UDP-Senden: Mittel **91,64 mA**, Spitze **243,59 mA**. **[BEWIESEN]** (91,64 mA bestätigt).
  - Standby: Mittel **18,54 µA**, Spitze **54,36 µA**. **[BEWIESEN]** (18,54 µA bestätigt).
  - Easylink: Mittel 77,07 mA, Spitze **342,20 mA**.
  - WLAN-Verbindungsaufbau, nicht Low-Power: Mittel 77,52 mA, Spitze 95,52 mA. Low-Power: Mittel 11,52 mA, Spitze 34,28 mA. Low-Power (WLAN und MCU): Mittel 5,50 mA, Spitze 33,26 mA. WLAN initial: Mittel 13,42 mA, Spitze 13,49 mA.
  - Im Tabellentext steht „EMW3165“, im Titel „EMW3166“. Dass die Tabelle für den verbauten Baustein gilt, ist **[PLAUSIBEL]**.
  - **Abschnitt 4.4 existiert im Datenblatt nicht** (Inhaltsverzeichnis hat 4.1 bis 4.3). Die Angabe der KI-Antwort „Abschnitt 4.4“ ist also falsch. Die Tabellen 5 bis 7 (MCU-Teil, Run/Stop/Standby, S. 12 und 13) sind im Textauszug nicht eindeutig zuzuordnen und werden nicht verwendet.
  - Die Spitze **342,20 mA** (Easylink, 3V3) passt grob zu „bis etwa 350 mA“. Sie gilt nur im Easylink-Modus und nur für das Modul. Sie ist kein Wert für den Normalbetrieb und nicht für Variante B.
  - **Ohne Beleg:** „100 bis 150 mA Mittelwert“ steht in keiner Zeile. Der höchste Mittelwert der Tabelle ist 91,64 mA (UDP). Der Aufschlag von 20 bis 50 mA für das Gesamtboard steht im Datenblatt nicht. **[ohne Beleg]**.
  - Umrechnung auf die 5-V-Seite und Einordnung zum Limit: siehe 2.26 C.
- Auch der Aufschlag von 20 bis 50 mA ist eine Schätzung der KI-Antwort und kein Messwert.
- Der Vorbehalt der KI-Antwort trifft zu. Im Aufbau sind OLED, HTS221, LSM6DSL und LIS2MDL angeschlossen. Die Spitze ist deshalb nicht übertragbar.
- **Einordnung:** Diese Werte gelten für den **WLAN-Betrieb**. Variante B (`1092494d…`) hat **kein WLAN** und sendet nicht. Die Angabe lässt sich deshalb nicht direkt auf den Testlauf oder den 5-V-Demo-Aufbau übertragen. `D7` (WLAN) bleibt gesperrt.
- **Fehlend:** Messgerät, Messort (Versorgungsleitung oder Anschluss), Abtastung, Firmware-Stand bei der Messung, Messdauer. Diese Angaben sind nötig, bevor die Werte als Beleg gelten.
- **Status:** **[ohne Messbeleg]**. Für Variante B liegt keine Strommessung vor. Die 500-mA-Grenze bleibt als Vorgabe bestehen. Ob der Testbetrieb sie einhält, muss am Strommessgerät geprüft werden.
- **Folgerung für 2.25 D:** Eine Strommessung an Variante B im 5-V-Standalone-Aufbau ist eine eigene Voraussetzung. Sie ersetzt die WLAN-Angabe nicht.

**E. Voraussetzungen für eine spätere Durchführung**

Jede Durchführung der 5-V-Standalone-Demo braucht getrennt:

1. **Sektor-0-Rücklese** vor dem Flash, SHA-256 gegen `ec647d4c…`.
2. **Eigene Flash-Freigabe** für `1092494d…`, über `tools/flash.sh` mit Probelauf und `Verified OK`.
3. **Einhaltung der Grenzen in D** während des Laufs, mit Protokoll.
4. **Restore** über `tools/restore-backup.sh` (`EDGE_RESTORE_EXECUTE=1`, Quelle `495b6cf9…`) und Rücklese gegen `ec647d4c…`.

**F. Stand und Schutzregeln**

- Kein Flash, kein ST-LINK- oder SWD-Zugriff in diesem Schritt. Keine Änderung am Board.
- Die Kandidaten `1092494d…` (`~/edgenode-oled-b-candidate/`), `400e9213…` (`~/edgenode-oled-sensor-candidate/`) und `6d769c27…` (`~/edgenode-whoami-candidate/`) bleiben unverändert.
- Keine temporären Scratch-Ordner, Archive oder Hilfsskripte auf dem Pi. Der Pi-Stand wurde mit einem Lesezugriff geprüft.
- `<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst, gestartet, gestoppt oder neu gestartet.
- Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`, 1 048 576 B) unverändert.
- `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. `D7` gesperrt. `E-065` bis Projektende zurückgestellt.

### 2.26 Schaltplan-Prüfung Blatt 1 (EVK3166MS V0.1) und Messplan für Abbruchkriterium 8 (Stand 2026-12-15)

**Status: Prüfung und Plan, nicht freigegeben.** Kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Eingriff in Dienste. Der Pi wurde in diesem Schritt nicht verwendet.

**Methode und Grenze:** Blatt 1 (`docs/quellen/pdf/[DFR0512]EVK3166MS_SCH_1.pdf`) wurde über den Textauszug (`pdftotext`, Netzlabels) geprüft, nicht als Bild. Auf dem Arbeitsplatz steht kein PDF-Renderer zur Verfügung. Die Zuordnung der Netze folgt den Labels neben den Bauteilen. **Vor einer Freigabe muss der Nutzer das Originalblatt sichtprüfen.**

**A. Belegte Netzlage auf Blatt 1 (Versorgung)**

| Element (Blatt 1) | Befund | Status |
|---|---|---|
| USB-Buchse `mUSB` | Pin VBUS, D−, D+, ID, GND | [BEWIESEN] Textlabel |
| VBUS → U2 `TLV62565DBVT` Pin 4 `VIN` | Eingang des Abwärtswandlers. Am Eingang C5 100 nF | [BEWIESEN] Netzlabel |
| U2 Pin 3 `SW` → L1 2,2 µH → `VDD` | Ausgang auf die VDD-Schiene | [BEWIESEN] Netzlabel |
| U2 Pin 5 `FB`: R17 680 K, R18 150 K | Teiler. Bei Vref = 0,6 V ergibt sich VDD ≈ 3,32 V | [PLAUSIBEL] Vref nicht im Repo belegt |
| U2 Pin 1 `RUN`, Pin 2 `GND`, C12 22 pF | Enable und Masse | [PLAUSIBEL] |
| C11, C13, C14 je 10 µF, C6 10 µF, C8 100 nF | Ausgangs- und Stützkondensatoren an VDD | [BEWIESEN] Netzlabel |
| Header `P2` (SWD): VDD, SWDIO, SWCLK, RESET; R3/R4 0 Ω | Debug-Schnittstelle, führt VDD | [BEWIESEN] Netzlabel |
| STM32F103CBT6 (Debugger „DAP Link“, vgl. `docs/hardware.md` Abschnitt 7) | Hängt mit VDD_1 bis VDD_3 und VDDA am VDD-Netz | [BEWIESEN] Netzlabel; Zuordnung Debugger laut `hardware.md` |
| Sicherung, Schutzdiode, Schottky, Lastschalter auf VBUS | Im Textauszug nicht erkennbar. D2 nicht zuzuordnen | [UNBEKANNT] |

**Ergebnis A:** Der **einzige 5-V-Netzeingang** auf Blatt 1 ist **VBUS** an der USB-Buchse. Es gibt keine eigene 5-V-Klemme, keine Sicherung und keinen Verpolschutz im Textauszug. Der Versorgungsweg ist damit identisch mit dem USB-Anschluss, der beim Testlauf am Pi hängt.

**Einordnung zum Widerspruch:** Blatt 1 zeigt einen STM32F103CBT6. Laut `docs/hardware.md` Abschnitt 7 ist das der Debugger, nicht der Ziel-MCU. Der Ziel-MCU ist per Geräte-ID `0x30006441` (F412-Familie, siehe 2.17) belegt. Der Debugger hängt aber am selben VDD-Netz. Seine Stromaufnahme ist daher **Teil der gemessenen Schienenlast** (siehe C).

**B. Einspeisung, Rückspeisung und unbeteiligte Bauteile**

1. **Rückspeisung verhindern.** VBUS ist ohne sichtbare Schutzschaltung. Wenn die USB-Verbindung zum Pi bestehen bleibt, liegen zwei Quellen auf VBUS (Netzgerät und Pi-USB-Port). Daher: USB-Kabel zum Pi **vollständig abziehen**, bevor das Netzgerät einspeist.
2. **Einspeisepunkt.** Einspeisung am VBUS-Pin der USB-Buchse und GND, mit einem Prüfkabel, das nur VBUS und GND führt. D+ und D− bleiben offen. Alternative: Abgriff am VBUS-Pad des Board-Layouts, falls im Original sichtbar.
3. **Spannungsabfall.** Der Abfall über Kabel und Buchse zählt. Die Spannung wird **am Board** gemessen (an der Buchse), nicht nur am Netzgerät. Grenzen: 4,75 bis 5,25 V.
4. **SWD-Header P2 getrennt halten.** Der ST-LINK darf beim Standalone-Lauf nicht an P2 hängen, sonst wäre VDD über den Debugger eingespeist.
5. **`D7` (WLAN).** Das EMW3166 hängt an VDD. Ob das Modul im Testabbild Strom zieht, ist nicht belegt: Das Testabbild startet das WLAN nicht, aber der Zustand des Moduls ist **[UNBEKANNT]**. Die Messung erfasst das ohnehin im Gesamtstrom.
6. **`LPS22HB`, `NAU88C10`, `STSAFE-A100`.** Liegen nicht auf Blatt 1. Ihre Versorgungsnetze sind in dieser Prüfung nicht belegt **[UNBEKANNT]**. Das Testabbild spricht sie nicht an (LPS22HB nur als Slot ohne Buszugriff). Ein Strombeitrag über VDD kann nicht ausgeschlossen werden und geht in die Messung ein.

**C. Messplan Strom (Abbruchkriterium 8)**

1. **Netzgerät:** 5,0 V DC, Strombegrenzung am Netzgerät **600 mA**. Die Begrenzung wirkt vor dem Abbruchwert 500 mA, damit eine Überlast nicht ungebremst am Board anliegt.
2. **Messgerät in Reihe** im +5-V-Leiter zwischen Netzgerät und VBUS. Die Messung erfolgt entweder über ein DC-Strommessgerät mit Messbereich ≥ 1 A oder über einen Shunt (Vorschlag 0,1 Ω, Spannungsabfall bei 500 mA ≈ 50 mV). Der Spannungsabfall des Messgeräts muss in die 4,75-V-Grenze einbezogen werden.
3. **Spannung parallel** an der Board-Buchse (VBUS gegen GND) und am Netzgerät, jeweils geloggt.
4. **Abtastung:** Mittelwert ≥ 10 Hz. Für Spitzen eine Peak-Erfassung oder ein Logger mit ≥ 1 kHz, weil Stromspitzen bei WLAN-Vorgängen kurz sind. Für Variante B ohne WLAN ist die Spitze **[UNBEKANNT]**.
5. **Dauer:** 10 Minuten Dauerlauf. Auswertung in drei Abschnitten: Start (erste 60 s), Dauerlauf, Ende. Dazu Mittelwert, Spitze und Standardabweichung je Abschnitt.
6. **Protokoll je Lauf:** Messgerät mit Typ und Messbereich, Messort, Umgebungstemperatur, Firmware-SHA `1092494d…`, Startzeit, Netzgerätestellung.

**Umrechnung der Modul-Datenblattwerte auf die 5-V-Seite (Rechnung, keine Messung):** Strom 5 V ≈ I(3V3) × 3,3 V / (5,0 V × η). Der Wirkungsgrad η des Reglers ist **nicht belegt**. Mit η = 1 (Obergrenze der Rechnung) und mit der Annahme η = 0,85:

| Modulwert (Tabelle 8, 3V3) | 5-V-Seite, η = 1 | 5-V-Seite, η = 0,85 (Annahme) |
|---|---|---|
| UDP-Senden, Mittel 91,64 mA | ≈ 60 mA | ≈ 71 mA |
| Easylink, Spitze 342,20 mA | ≈ 226 mA | ≈ 266 mA |

Das ist nur der **Modulanteil** mit WLAN-Betrieb. Die Werte sind eine **Datenblatt-Referenz ohne lokale Gesamt-VDD-Messung**. Der Anteil von STM32F412RG (im Modul), DAP-Link STM32F103CBT6, SSD1306-OLED und Sensoren fehlt in dieser Summe. Für Variante B ohne WLAN liefert das Datenblatt **keinen** Wert. Die 500-mA-Grenze ist daher **nicht widerlegt**, aber auch **nicht belegt**.

**D. Messplan Temperatur (T_max = 50 °C)**

1. **Sensoren:** K-Typ-Thermoelemente, mit Wärmeleitpaste und Klebeband befestigt. Ein Infrarotthermometer nur mit bekanntem Emissionsgrad und nicht auf glänzenden Flächen.
2. **Messstellen:**
   - **MCU:** Der STM32F412 liegt im Modul und ist nicht zugänglich **[PLAUSIBEL]**. Die Messstelle ist die **Schirmhaube des EMW3166**, als Näherung für den MCU-Bereich. Das ist eine Näherung, kein Chip-Messwert.
   - **Spannungsregler U2:** Gehäuse, Oberseite.
   - **OLED-Modul:** Platine neben dem Treiber-IC, nicht die Glasfläche.
   - **Umgebung:** eine Messstelle etwa 10 cm über dem Board, ungeschützt.
3. **Abtastung:** 1 Messung je Sekunde über die ganze Laufzeit. Anfangswert vor dem Einschalten, Endwert nach Abschaltung.
4. **Auswertung:** Endwert im Dauerlauf je Messstelle, Anstieg gegenüber Umgebung. Grenze 50 °C **an jeder Messstelle**, nicht nur am Mittelwert.

**E. Bestätigung oder Anpassung der Richtwerte (vor jeder Standalone-Freigabe)**

- **Bestätigt**, wenn im Dauerlauf die Spitze ≤ 500 mA **und** jede Messstelle ≤ 50 °C bleibt, mit dem Messprotokoll aus C und D.
- **Vorsicht**, wenn die Spitze über 400 mA liegt (Vorschlag als Reserve von 20 %). Dann entscheidet der Nutzer, ob der Lauf weitergeht. Der Vorschlag ist nicht gesetzt.
- **Anpassung** der Grenzen nur durch eine schriftliche Entscheidung des Nutzers. Die Grenzen werden nicht stillschweigend geändert.
- **Freigabe** für den Standalone-Lauf erst nach: Messprotokoll, Entscheidung des Nutzers und eigener Flash-Freigabe (2.25 E).

**F. Abbruch während der Messung** (Ergänzung zu 2.25 D)

- Strom über 500 mA, Spannung am Board außerhalb 4,75 bis 5,25 V, Messstelle über 50 °C, Rauch, Geruch oder Verfärbung, Display zeigt nicht 4 Zeilen in 6 s.
- Abschalten: Netzgerät aus, dann Notiz im Protokoll. Keine Eingriffe am Pi.

**G. Was der Standalone-Lauf nicht zeigt**

Ohne USB gibt es **keine UART-Konsole**. Die Abbruchkriterien 1 bis 4 und 7 (UART-basiert) sind dann nicht beobachtbar. Beobachtbar sind 5 (Anzeige), 8 (Strom und Temperatur) und 6 (Plausibilität der Werte im Display, nur sichtbar, nicht als Zahl protokolliert). Kriterium 7 kann nur optisch beim Anheben geprüft werden. Für eine vollständige Prüfung braucht es eine separate Freigabe für einen UART-Weg.

**H. Stand**

- Keine Änderung am Board, kein Flash, kein ST-LINK-/SWD-Zugriff, kein Pi-Zugriff in diesem Schritt.
- `<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) unberührt.
- Kandidaten `1092494d…`, `400e9213…`, `6d769c27…` unverändert. Release `736c657a…` und Restore `495b6cf9…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` gesperrt. `E-065` bis Projektende zurückgestellt.
- Lokale Hilfsdateien nur im Scratchpad (Textauszüge der Datenblätter und Schaltpläne), nicht im Repo.

### 2.27 Akzeptanz Abbruchkriterium 8 und Phase-2-Integration in reinem C (Stand 2026-12-15)

**Status: Entscheidung des Nutzers und Integrationsplan. Kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Eingriff in Dienste, keine Änderung am Repo-Code.** Der Pi wurde nur lesend genutzt (ELF-Symbole des Kandidaten `oled-B-Os.elf`, Auswertung lokal).

**A. Akzeptanz Abbruchkriterium 8 (Nutzerentscheidung 2026-12-15)**

- **Akzeptiert:** Kriterium 8 (Strom und Temperatur für den 5-V-Standalone-Pfad) wird auf Basis der Datenblattwerte des EMW3166 akzeptiert, Tabelle 8, S. 13, Spalte 3V3. Dazu zählen UDP-Senden 91,64 mA mittel, 243,59 mA Spitze, und die Easylink-Spitze 342,20 mA.
- **Kein Blocker:** Eine lokale Strom- oder Temperaturmessung vor Ort ist für die Akzeptanz nicht erforderlich. Sie bleibt eine Option für spätere Läufe.
- **Einordnung:** Die Datenblattwerte sind eine Referenz ohne Gesamt-VDD-Messung des Boards (siehe 2.26 C). Die Akzeptanz stützt sich deshalb auf die Modulwerte und die Umrechnung auf 5 V (ca. 266 mA Easylink-Spitze bei η = 0,85, Annahme). Die übrigen Verbraucher auf VDD (STM32F412RG, Debugger-MCU, OLED, Sensoren) sind darin nicht enthalten. Die Akzeptanz gilt daher für den Standalone-Pfad mit der dokumentierten Konfiguration, nicht als Gesamtmessung.
- **Grenzwerte bleiben Vorgaben:** I_max = 500 mA und T_max = 50 °C aus 2.25 D sind unverändert gültig und gelten als Abbruchgrenzen.

**B. Standalone-Pfad über VBUS**

- USB-Kabel zum Pi **vollständig getrennt**. Debugger-Header `P2` **getrennt**. Kein Netzanschluss des Boards außer VBUS (2.26 B).
- `D7` (WLAN) bleibt **gesperrt**. Keine WLAN-Initialisierung im Testabbild.
- **Ohne UART-Konsole** greifen im Standalone-Betrieb nur die Kriterien, die physisch beobachtbar sind:
  - Kriterium 5 (Anzeige zeigt 4 Zeilen): ja, sichtbar.
  - Kriterium 6 (Plausibilität Temperatur/Feuchte): nur am Display, nicht als Zahl protokolliert.
  - Kriterium 7 (festgefahrene Achsen): nur optisch beim Anheben.
  - Kriterium 8 (Strom und Temperatur): über Datenblatt akzeptiert (A).
  - Kriterien 1 bis 4 (Setup-Bits, rc-Codes, Rahmenzähler, Neustartschleife): **nicht beobachtbar**.

**C. RAM-Feinaufteilung (Restgruppe, Variante B `-Os`, `1092494d…`)**

Quelle: Symboltabelle des vorhandenen Kandidaten-ELF auf dem Pi (`arm-none-eabi-nm -S -t d --size-sort`, nur lesend), Auswertung lokal. Dedupliziert nach Adresse und Größe.

| Gruppe | bss (B) | Symbole |
|---|---|---|
| SSD1306-Framebuffer | 1 024 | `SSD1306_Buffer` |
| SSD1306-Zustand | 6 | `SSD1306` |
| I²C1-Port | 8 | `g_i2c1_poll_ready`, `g_ssd1306_i2c_last_rc` |
| Zeitbasis | 4 | `g_millis` |
| Log-Hilfen (C++ `core::log`) | 8 | `g_sink`, `g_dropped` |
| newlib | 1 | `completed.1` |
| Linker-Objekt | 24 | `object.0` |
| **Summe der Symbole** | **1 075** | |
| Linker-Angabe `bss` | 1 080 | |
| Differenz | 5 | Ausrichtungsreste, nicht einzelnen Symbolen zugeordnet |

- Stack-Reserve: 8 192 B (`_stack_reserve`). Summe mit bss: **9 272 B**.
- Die Sensor-Treiber (HTS221, LSM6DSL, LIS2MDL) und der Sensor-Port belegen **kein** statisches RAM. Ihr Speicher liegt auf dem Stack.
- **Rechnung gegen die Grenzen:**
  - Planungsbudget 115,2 KB (117 965 B): 9 272 B entsprechen rund **7,9 %**.
  - 120-KB-Schwelle (ADR-01, Kriterium 2; 122 880 B): rund **7,5 %**.
- **Hinweis zur Zählweise:** Die 8 KB Stack-Reserve liegen laut 2.2 im 12,8-KB-SRAM-Reserve-Anteil. Die Summe 9 272 B ist deshalb eine konservative Obergrenze für die bekannten Blöcke. Die Zählweise bleibt wie in 2.20 und 2.23, damit die Zahlen vergleichbar sind.

**D. Verifiziert, offen, freigabepflichtig**

| Kategorie | Inhalt |
|---|---|
| **Verifiziert** | Variante B im Test (2.21, 2.24): Rücklese, Flash, 24 Rahmen ohne Fehlerzeile, Sichtprüfung, Restore. Statische Prüfung ohne Warnungen, ohne HAL-Symbole. RAM-Feinaufteilung (C). Datenblattwerte EMW3166 (2.25 D2). |
| **Offen, ohne Freigabe prüfbar** | Flash-Restgruppe (ca. 1 050 B der Variante B, nicht zerlegt). `-O2` nicht neu gemessen. Stack-Watermark auf dem Board (S2). Interrupt-Rahmen (Richtwert 104 B, nicht gemessen). KWS und WICED (ungemessen). |
| **Eigene Freigabe nötig** | HTS221-Anpassung im Repo-Pfad (`HTS221_driver.h`, Zeile 49). Eintrag in `NOTICE.md` und neue Hash-Tabelle gehören dazu. CMake-Einbindung der Bausteine. Jeder künftige Flash (je Aufruf, mit Sektor-0-Prüfung). Numerische UART-Ausgabe (neues Abbild). Anwendungscode mit Zustandsmaschine. Restore nach jedem Test. |
| **Nachgelagert** | MQTT (frühestens Phase 4). WLAN `D7` (gesperrt, Lizenzklärung D7). |
| **Gesperrt** | `E-065` bis Projektende. `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `<dienst-A>` (<PID-A>) und `<dienst-B>` (<PID-B>) unberührt. Release `736c657a…` und Restore `495b6cf9…` unverändert. |

**E. Struktur der Phase-2-Integration (reines C, Vorschlag, nicht umgesetzt)**

Die Bausteine werden in drei Schichten eingebunden. Jede Schicht bekommt eine eigene Freigabe.

1. **Plattform-Schicht** (`firmware/platform/stm32f412rg/`): `i2c1_poll.h/.c`, `ssd1306_port_i2c1.c`, `sensor_port_i2c1.h/.c`. Keine Anwendungslogik, nur Bus und Port.
2. **Treiber-Schicht** (`firmware/third_party/`): `ssd1306/` mit `Font_6x8`, `st-mems/` mit HTS221, LSM6DSL und LIS2MDL. Die Anpassung in `HTS221_driver.h` (Variante B) bleibt bis zur Freigabe nur im Kandidaten.
3. **Anwendungs-Schicht** (neu, `firmware/app/` oder Phase-2-Modul): Zeitraster aus 2.1, Slot-Verwaltung mit Timeout, Anzeige, Fehlerzähler, Status. Der Testcode `tests/oled_sensor/` wird dabei **nicht** übernommen, er bleibt Testcode.

Reihenfolge der Schritte (jeweils mit eigener Freigabe):

| Schritt | Inhalt | Freigabe nötig |
|---|---|---|
| I | Anwendungs-Schicht als reiner Host-Test ohne Board (Logik, Timeouts, Zeitraster) | nein, rein lokal |
| II | Einbindung der Plattform- und Treiber-Schicht in `firmware/CMakeLists.txt` | ja, Repo-Änderung |
| III | HTS221-Anpassung (Assert aus) im Repo-Pfad, mit NOTICE und Hash | ja, Repo-Änderung |
| IV | statische Prüfung des CMake-Builds, RAM und Flash neu, Sektor-0-Prüfung | nein, nur Prüfung |
| V | Flash des Phase-2-Abbilds | ja, je Aufruf, Sektor-0-Rücklese, Restore bereit |
| VI | Standalone-Lauf über VBUS nach 2.26 und A | ja, Freigabe mit Protokoll |

**F. Schutzregeln**

- Kein Flash und kein ST-LINK- oder SWD-Zugriff in diesem Schritt. Keine Änderung am Repo-Code.
- Die Kandidaten `1092494d…`, `400e9213…` und `6d769c27…` bleiben unverändert.
- Keine Scratch-Ordner, Archive oder Hilfsskripte auf dem Pi. Die ELF-Abfrage war rein lesend, es wurde nichts auf den Pi geschrieben.
- `<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst, gestartet, gestoppt oder neu gestartet.
- Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`) unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` gesperrt. `E-065` bis Projektende zurückgestellt.

### 2.28 Schritt I: Host-Test der Anwendungslogik ohne Board (Stand 2026-12-15)

**Status: reiner Host-Logiktest. Kein Ziel-MCU (`STM32F412RG`), keine I²C1- oder SSD1306-Hardware, keine Übernahme von `tests/oled_sensor/`, nicht im Repo, nicht im CMake.** Kein Flash, kein ST-LINK- oder SWD-Zugriff.

**A. Methode**

- Quellen: `app_logic.h` und `app_logic.c` (Anwendungslogik) und `test_app_logic.c` (Testfälle). Lokal im Scratchpad, nicht im Repo.
- Die Logik ist reines C ohne `printf`, `malloc` und HAL. Hardware-Aufrufe und Zeit sind über Callbacks abstrahiert. Der Test nutzt simulierte Zeit und Stub-Slots.
- Build auf dem Pi-Host (natives `gcc` 11.4, `armv7l`). Das ist ein Host-Lauf auf dem Pi, kein Lauf auf dem Board.
- Build-Optionen: `-std=c99 -pedantic -Wall -Wextra -Werror`, einmal mit `-O1 -fsanitize=address,undefined` (Abbruch bei jedem Fehler), einmal mit `-O2` ohne Sanitizer.

**B. Ergebnis**

| Lauf | Build | Ergebnis |
|---|---|---|
| ASan + UBSan, `-O1` | ohne Warnungen, rc 0 | **81 bestanden, 0 fehlgeschlagen** |
| `-O2` | ohne Warnungen | **81 bestanden, 0 fehlgeschlagen** |

- Erster Durchlauf: 80 bestanden, 1 fehlgeschlagen (T10, INT32_MIN). Ursache lag in der **Testerwartung**: `-214748364.8` hat 12 Zeichen, nicht 13. Die Formatierung war korrekt. Der Erwartungswert wurde korrigiert, danach lief der Test neu.

**C. Testfälle** (17 Testfunktionen, 81 Prüfungen)

| ID | Prüfung | Ergebnis |
|---|---|---|
| T01 | Zeitraster: Starts bei 0, 250, 500, 1000 ms, im zweiten Rahmen um 3 000 ms versetzt | pass |
| T02 | Reservierter LPS22HB-Slot (750 ms): nie aufgerufen, jeder Rahmen als `skipped` gezählt, ohne Fehler | pass |
| T03 | Normalbetrieb über 5 Rahmen: alle Slots `ok`, kein Fehler, kein Abbruch, keine Verspätung | pass |
| T04 | Timeout: Lauf 250 ms über Budget 200 ms wird als Timeout und Fehler gezählt, nachfolgende Slots laufen | pass |
| T05 | rc ≠ 0 wird gezählt, Erfolg setzt die Fehlerfolge zurück | pass |
| T06 | Abbruchkriterium 2: Abbruch erst nach drei Rahmen in Folge | pass |
| T06b | Fehlerfolge durch einen Erfolg unterbrochen: kein Abbruch | pass |
| T07 | Überlauf (HTS blockiert 600 ms): LSM und LIS als verspätet gezählt, alle Slots laufen trotzdem | pass |
| T08 | Lauf von 5 000 ms über drei Rahmen: Rahmenzähler läuft weiter, kein Stillstand | pass |
| T09 | Ganzzahl-Formatierung: 0, −1, INT32_MAX, INT32_MIN, Platzmangel liefert 0 | pass |
| T10 | Zehntel-Formatierung: 22.0, 41.7, 0.0, −0.5, −25.5, 0.5, 50.0, INT32_MIN; Platzmangel und genau passende Größe | pass |
| T11 | Zeilenformat `T <c>C H <rh>%`: Erfolg, negative Temperatur, Platzmangel liefert 0 und leeren Puffer | pass |
| T12 | Messumrechnung: ACC `(raw·61)/1000` (±2 g), MAG `(raw·3)/2`, Grenzwerte ±16384 und ±32768 | pass |
| T13 | Plausibilität: Temperatur 0.0 bis 50.0 °C, Feuchte 5.0 bis 95.0 %RH, inklusive Grenzen | pass |
| T14 | Setup-Bits: nur 0 gilt als in Ordnung | pass |
| T15 | Stuck-Erkennung: 10 Wiederholungen lösen aus, 9 nicht, Änderung setzt zurück | pass |
| T16 | Rahmen-Integration: ein Rahmen mit allen Slots, anschließend Zeilenformat aus den Messwerten | pass |

**D. Abgedeckte Logikpfade**

- Zeitraster und Slot-Reihenfolge, Verspätung und Weiterlauf bei Überlauf.
- Reservierter Slot ohne Buszugriff.
- Fehlerzähler: rc-Fehler, Timeout-Zählung, Rücksetzung durch Erfolg, Abbruch nach drei Rahmen in Folge.
- Formatierung ohne `printf` mit Platzprüfung, Grenzwerten und Null-Terminierung.
- Messumrechnung, Plausibilitätsgrenzen, Setup-Bits, Stuck-Erkennung.

**E. Was der Test nicht zeigt (Abhängigkeiten zum Ziel)**

1. **Timeout ist nur Buchführung.** Auf dem Ziel blockiert ein I²C-Aufruf den Superloop, bis er zurückkehrt. Der Test misst die Dauer erst nach dem Aufruf. Ein wirksamer Schutz braucht begrenzte Warteschleifen im Port (wie in 2.10 umgesetzt) und einen Zeitgeber. Das ist Arbeit auf dem Ziel, die nur mit Freigabe erfolgt.
2. **Keine echten Busfehler.** NACK, Bus-Fehler und Verhalten des Ports sind nur über Stubs geprüft.
3. **Zeitüberlauf nach 49 Tagen** ist nicht gezielt getestet. Die Vergleiche sind wrap-sicher ausgelegt, das ist aber nicht belegt.
4. **Kriterien 1 bis 4 (UART-basiert, Neustartschleife) und Watchdog-Fütterung** sind nicht Teil dieses Tests.
5. **Stack und RAM des Zielcodes** sind nicht gemessen. Der Host-Build sagt dazu nichts. Die Messung bleibt 2.27 C.
6. **Ziel-Compiler:** Der Test läuft mit `gcc` 11 auf dem Host. Der Zielbau nutzt `arm-none-eabi-gcc` 10.3.1, der noch nicht mit diesem Code geprüft ist.
7. **Stuck-Schwelle** (10 Wiederholungen) ist eine Festlegung dieses Tests. Die Doku (2.19 E) nennt 10 Rahmen. Die Zählweise „10 Wiederholungen nach dem ersten Wert“ ist hier festgelegt.

**F. Was für Schritt II nötig ist (eigene Freigabe)**

- Die Quellen liegen nur lokal. Für eine Übernahme ins Repo bräuchte es eine Freigabe, zum Beispiel unter `tests/host/`, ohne CMake-Einbindung.
- Die Einbindung der Anwendungslogik in `firmware/CMakeLists.txt` und die Anpassung der Startlogik sind Repo-Änderungen mit eigener Freigabe.
- Die Timeout-Umsetzung auf dem Ziel (Warteschleifen, Zeitgeber) ist ein eigener Schritt mit Hardwaretest.

**G. Aufräumen und Schutzregeln**

- Der Pi-Scratch-Ordner `~/edgenode-hosttest` (Quellen, Build, Binärdatei) wurde nach dem Lauf entfernt. Die Prüfung danach: Ordner nicht vorhanden.
- Kein Flash. Kein ST-LINK- oder SWD-Zugriff. Keine Änderung am Repo-Code.
- Die Kandidaten `1092494d…`, `400e9213…` und `6d769c27…` bleiben unverändert.
- `<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst, gestartet, gestoppt oder neu gestartet.
- Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`, 1 048 576 B) unverändert.
- `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt.

### 2.29 Ablage der Host-Tests unter `tests/host/` (Vorbereitung, Stand 2026-12-15)

**Status: abgelegt im Arbeitsverzeichnis (Nutzerfreigabe 2026-12-15), nicht eingecheckt.** Die Dateien stehen unter `tests/host/` und `firmware/app/phase2/` (Stand unten, Abschnitt 2.30). Kein Git-Commit. Die CMake-Einbindung, der Zielbau und echte Timeouts auf dem Ziel brauchen je eine eigene Freigabe (Abschnitt D).

**A. Einordnung**

- `tests/README.md` nennt „Simulation (Host-Build)“ als zulässige Testart. Dieselbe Datei hält fest: **Ein Offline-Test gilt nicht als Nachweis für Hardwarefunktion.** Die Ablage unter `tests/host/` ist deshalb ein Logiknachweis und kein Hardwarenachweis.
- Strikt getrennt von `tests/oled_sensor/`, `tests/whoami/` und `tests/measure/`. Dort liegt Hardware-Testcode, `tests/host/` bleibt ohne Board.

**B. Struktur (Vorschlag)**

```
tests/host/
  README.md          Zweck, Build-Befehl, Abgrenzung (kein Hardwarenachweis)
  build.sh           gcc-Aufruf mit den Optionen aus 2.28 A, ohne CMake
  test_app_logic.c   Testfälle T01 bis T16 (81 Prüfungen)
```

**Logik-Quelle (offene Platzierungsfrage):** `app_logic.h` und `app_logic.c` gehören zur Firmware, nicht zum Test. Vorschlag: Ablage unter `firmware/app/phase2/` mit eigener Freigabe, nicht unter `tests/host/`. `build.sh` verweist dann auf diesen Pfad. Bleibt die Logik unter `tests/host/`, würde Testcode und Firmware vermischt. Diese Entscheidung liegt beim Nutzer.

**C. Abhängigkeiten (geprüft am lokalen Stand)**

| Datei | Includes | Abhängigkeit |
|---|---|---|
| `app_logic.h` | `stddef.h`, `stdint.h` | nur C99-Standard |
| `app_logic.c` | `app_logic.h` | nur die Header-Datei |
| `test_app_logic.c` | `stdio.h`, `string.h`, `stdint.h`, `app_logic.h` | nur C99-Standard und Host-`printf` im Test |

- **Keine** Abhängigkeit zu `firmware/platform/`, `firmware/third_party/`, HAL, CMake oder der Arm-Toolchain.
- **Keine** Hardware, kein I²C, kein Display, kein ST-LINK, kein Netzwerk.
- Build-Befehl (aus 2.28 A):
  - `gcc -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all app_logic.c test_app_logic.c -o host_test`
  - `gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 app_logic.c test_app_logic.c -o host_test_O2`
- Erwartetes Ergebnis: `ERGEBNIS: 81 bestanden, 0 fehlgeschlagen`, Rückgabewert 0.

**D. Freigaben (je eigene Freigabe)**

| Schritt | Inhalt | Freigabe | Hinweis |
|---|---|---|---|
| 1 | Einchecken von `tests/host/` ins Repository | **ja**, eigene Freigabe | Ein Commit nur auf Anforderung. Attributionszeile wie vorgegeben |
| 2 | Platzierung der Logik unter `firmware/app/phase2/` | **ja** | Repo-Änderung an Firmware-Pfad |
| 3 | CMake-Einbindung (Haupt-Build) | **ja** | Die Host-Tests bleiben außerhalb des Haupt-Builds |
| 4 | Zielbau der Logik mit `arm-none-eabi-gcc` 10.3.1 | **ja** | Build, kein Flash. Stack und RAM werden dabei neu gemessen |
| 5 | Echte Timeouts und Timer auf dem Ziel | **ja** | Hardwaretest nötig. Vorher blockiert ein Bus-Aufruf den Superloop |
| 6 | Flash eines Phase-2-Abbilds | **ja**, je Aufruf | Sektor-0-Prüfung, Rücklese und Restore wie in 2.25 E |

**E. Was die Ablage nicht leistet**

- Die Host-Tests beweisen die Logik, nicht die Funktion am Board. Zeitverhalten, Busfehler und Stack-Verhalten am Ziel bleiben offen (2.28 E).
- Die Timeout-Prüfung ist eine Buchführung nach dem Aufruf. Ein wirksamer Schutz vor Hängen braucht Arbeit auf dem Ziel (Schritt 5).
- Der Host-Build nutzt `gcc` 11, der Zielbau `arm-none-eabi-gcc` 10.3.1. Die Ergebnisse sind nicht ohne Zielbau übertragbar.

**F. Aufräumen und Schutzregeln**

- Auf dem Pi geprüft (rein lesend): Der Scratch-Ordner `~/edgenode-hosttest` ist nicht vorhanden. Im Home-Verzeichnis liegen nur `edgenode` (Repo-Kopie mit Backup-Ordner), die drei Kandidatenordner und die üblichen Dotfiles.
- Kein Flash. Kein ST-LINK- oder SWD-Zugriff. Keine Änderung am Repo.
- Kandidaten unverändert: `oled-B-Os.bin` (`1092494d…`), `oled-Os.bin` (`400e9213…`), `whoami-Os.bin` (`6d769c27…`).
- `<dienst-A>.service` (`<dienst-A>`, PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert, nicht angefasst, nicht gestartet, nicht gestoppt.
- Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`, 1 048 576 B) unverändert.
- `LPS22HB`, `NAU88C10` und `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt.

### 2.30 Ablage im Arbeitsverzeichnis (Stand 2026-12-15, nicht eingecheckt)

**Freigabe des Nutzers (2026-12-15):** Ablage der Dateien unter `tests/host/` und Platzierung der Logik unter `firmware/app/phase2/`. **Kein Git-Commit.** Ein Commit erfolgt nur auf ausdrückliche Anforderung.

**A. Abgelegte Dateien (SHA-256, erste 16 Zeichen)**

| Datei | SHA-256 (Anfang) | Zweck |
|---|---|---|
| `firmware/app/phase2/app_logic.h` | `73189dfd5060d62a` | Schnittstelle der Anwendungslogik |
| `firmware/app/phase2/app_logic.c` | `50835c734d00cb56` | Anwendungslogik (Host-Stand) |
| `tests/host/test_app_logic.c` | `1f6b3fa7efdfe13b` | Testfälle T01 bis T16 (81 Prüfungen) |
| `tests/host/build.sh` | `016c8d2c6143f83f` | Build und Lauf, ASan/UBSan und `-O2` |
| `tests/host/README.md` | `99714846166c866a` | Zweck, Abgrenzung, Aufruf |

Die Hashes gelten für den abgelegten Stand. Lokale Scratch-Kopien sind identisch.

**B. Geprüfter Lauf**

- `sh tests/host/build.sh` wurde auf dem Pi aus einer temporären Kopie der abgelegten Dateien ausgeführt. Ergebnis: `ERGEBNIS: 81 bestanden, 0 fehlgeschlagen` in beiden Läufen, Rückgabe 0.
- Die temporäre Kopie `~/edgenode-hostcheck` wurde danach gelöscht und ist nicht mehr vorhanden.

**C. Einbindung und Abgrenzung**

- `firmware/` hat kein `GLOB` in den CMake-Dateien. Die neuen Dateien unter `firmware/app/phase2/` werden vom Haupt-Build **nicht** erfasst. `firmware/app/` enthält weiterhin nur `main.cpp` für den Release-Pfad.
- `tests/host/` ist nicht im CMake-Haupt-Build. Der Release-Pfad ist unverändert.
- Die Dateien enthalten nur C99-Standardheader. Keine Abhängigkeit zu Plattform, HAL, Treibern oder der Arm-Toolchain.

**D. Offen (je eigene Freigabe, siehe 2.29 D)**

- CMake-Einbindung der Logik.
- Zielbau mit `arm-none-eabi-gcc` 10.3.1.
- Echte Timeouts und Timer auf dem Ziel, danach Hardwaretest.
- Jeder Flash, je Aufruf, mit Sektor-0-Prüfung und Restore.

**E. Schutzregeln**

- Kein Flash. Kein ST-LINK- oder SWD-Zugriff.
- Kandidaten `1092494d…`, `400e9213…`, `6d769c27…` unverändert.
- Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`, 1 048 576 B) unverändert.
- `<dienst-A>.service` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt.

### 2.31 Ziel-Compile-Check von `app_logic.c` mit `arm-none-eabi-gcc` 10.3.1 (Stand 2026-12-15)

**Status: reiner Offline-Compile-Check der Logik-Objektdatei. Kein Link, kein vollständiger Firmware-Build, kein CMake-Eingriff, kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit.**

**A. Ausführung**

- Compiler: `arm-none-eabi-gcc (15:10.3-2021.07-4) 10.3.1 20210621`, auf dem Pi (dort vorhanden).
- Quelle: `firmware/app/phase2/app_logic.c` (SHA-256 `50835c734d00cb56…`), Kopie in einem temporären Ordner `~/edgenode-armcheck`.
- Flags: `-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -Os` bzw. `-O2`, `-std=c99 -pedantic -Wall -Wextra -Werror -DNDEBUG -ffunction-sections -fdata-sections -fstack-usage`.
- Abweichung vom Projekt: Das Projekt nutzt `-std=gnu11` für C. Der Check nutzt den strengeren Standard `c99 -pedantic`, damit er keine Erweiterungen zulässt, die der Host-Test nicht prüft.
- Ergebnis: Compile rc 0 für beide Optimierungsstufen, **0 Warnungen, 0 Fehler**. Undefinierte Symbole: keine (`arm-none-eabi-nm -u` leer). Die Logik ruft keine Bibliotheksfunktionen auf.

**B. Sektionsgrößen (Objektdatei, nicht gelinkt)**

| Optimierung | `.text` | `.data` | `.bss` | Summe `text+data+bss` |
|---|---|---|---|---|
| `-Os` | **840 B** | 0 B | 0 B | 840 B |
| `-O2` | **989 B** | 0 B | 0 B | 989 B |

Die Logik hat keine globalen oder statischen Variablen. Sie belegt damit **kein** statisches RAM.

**C. Stack (aus `-fstack-usage`, pro Funktion)**

| Funktion | `-Os` | `-O2` |
|---|---|---|
| `app_run_frame` | 32 B | 32 B |
| `app_fmt_hts_line` | 24 B | 24 B |
| `app_fmt_tenths` | 40 B | 48 B |
| `app_fmt_int` | 40 B | 40 B |
| `app_stuck_update` | 16 B | 8 B |
| übrige Funktionen | 0 bis 8 B | 0 bis 8 B |

- Längste Kette innerhalb der Logik: `app_fmt_hts_line` → `app_fmt_tenths`: **72 B (-O2)**, **64 B (-Os)**. `app_run_frame` ruft Slot-Callbacks über Funktionszeiger auf. Deren Stack kommt extra hinzu und ist nicht Teil dieser Messung.

**D. Einordnung gegen Planungsbudget und Schwelle**

- **Statisches RAM:** unverändert. Die Logik hat `bss` 0 B und `data` 0 B. Der Wert bleibt bei 1 080 B (Variante B, 2.20 C).
- **Stack:** Die Logik trägt höchstens 72 B bei (intern), zuzüglich der Callback-Frames. Das liegt im Stack-Reserveanteil von 8 KB. Die Summe aus 2.20 C (1 080 B bss + 8 192 B Stack-Reserve = **9 272 B**) bleibt damit gleich. Das entspricht rund **7,9 %** des Planungsbudgets 115,2 KB und rund **7,5 %** der 120-KB-Schwelle (ADR-01, Kriterium 2). Die Grenzen werden wie in 2.2 getrennt geführt.
- **Flash:** Die Logik ergibt höchstens 989 B Code (-O2) oder 840 B (-Os). Zur Variante B (8 440 B, `-Os`) addiert, ergibt sich eine **obere Abschätzung von rund 9 280 B**. Das liegt unter der Sektor-0-Grenze von 16 384 B. Das ist **nicht gelinkt**. Ein Link ohne Gewähr (Kürzung durch `--gc-sections`, Gemeinsamkeiten) kann kleiner ausfallen.

**E. Was dieser Check nicht zeigt**

- Kein Link, kein Abbild, kein Hash des Gesamtabbilds. Die Größen gelten für die Objektdatei allein.
- Kein CMake-Build. `firmware/CMakeLists.txt` ist unverändert, die Logik ist nicht eingebunden.
- Keine Ausführung am Ziel. Die Zeitfunktionen laufen nur als Simulation (2.28 E).
- Die Callback-Stacks der Sensor- und OLED-Funktionen sind nicht Teil der Messung.

**F. Aufräumen und Schutzregeln**

- Der temporäre Ordner `~/edgenode-armcheck` (Quellkopien, Objekte, `.su`-Dateien) ist gelöscht. Die Prüfung danach: Ordner nicht vorhanden.
- Kein Flash. Kein ST-LINK- oder SWD-Zugriff. Kein Git-Commit. Keine Änderung am Repo in diesem Schritt.
- Kandidaten `1092494d…`, `400e9213…` und `6d769c27…` unverändert.
- `<dienst-A>.service` (`<dienst-A>`, PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst, gestartet, gestoppt oder neu gestartet.
- Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`, 1 048 576 B) unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt.

### 2.32 Schnittstellen- und CMake-Integrationsplan für `firmware/app/phase2/` (Konzept, Stand 2026-12-15)

**Status: Konzept. Keine CMake-Datei geändert, nichts geflasht, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, kein Pi-Zugriff in diesem Schritt.** Jede Umsetzung braucht eine eigene Freigabe (Abschnitt E).

**A. Bestandsaufnahme (lokal gelesen)**

| Punkt | Befund | Konsequenz für den Plan |
|---|---|---|
| `firmware/CMakeLists.txt` | Explizite Quellliste (`startup.c`, `system_clock.cpp`, `uart_backend.cpp`, `reset_watchdog.cpp`, `fault.cpp`, `core/log.cpp`, `app/main.cpp`). Kein `GLOB`. C-Standard 11, C++17 | Erweiterung nur durch explizite Zeilen. Keine Glob-Suche |
| Release-Link | `-T` Linker-Skript und `-Wl,--gc-sections`. **Keine** `--specs=nano.specs`/`nosys.specs` | Vor einem Link mit Treibern prüfen, ob Libc-Stubs (`_write`, `_sbrk`) gebraucht werden. Offen |
| `millis()` | C++-Funktion in `system_clock.cpp`, deklariert in `board.h` **ohne** `extern "C"` | Für C-Code fehlt ein C-Zugriff auf die Zeit. Siehe B.1 |
| `i2c1_poll.h` | C-Schnittstelle mit `extern "C"`, Codes OK 0, ARG −1, TIMEOUT −2, NACK −3, BUS −4 | Direkt nutzbar aus C und C++ |
| `sensor_port_i2c1.h` | `sensor_port_i2c1_init()`, `sensor_port_i2c1_whoami()`, `sensor_port_i2c1_lis2mdl_ctx()`. Adressen `0x5F`, `0x6A`, `0x1E` | Die Treiber-Callbacks (`HTS221_io_*`, `LSM6DSL_io_*`) sind global, LIS2MDL über `stmdev_ctx_t` |
| `ssd1306_port_i2c1.c` | `ssd1306_port_reset`, `write_command`, `write_data`, `delay_ms`; Adresse `0x3C` | Die Port-Schicht ist bereits C |
| `third_party/st-mems/` | `HTS221_driver.c/.h`, `LSM6DSL_acc_gyro_driver.c/.h`, `lis2mdl_reg.c/.h`, `NOTICE.md`, Lizenztext | Für die Quellliste nötig. D8 ist vor der ersten Übernahme zu prüfen |
| `third_party/ssd1306/` | `ssd1306.c/.h`, `ssd1306_fonts.c/.h`, `ssd1306_conf.h`, `ssd1306_port.h` | `ssd1306_conf.h` nur `Font_6x8` |
| `HTS221_driver.h`, Zeile 49 | `USE_FULL_ASSERT_HTS221` **aktiv** (Repo-Stand, Hash `dbf08e37…`) | Mit aktivem Assert zieht der Link `printf`/`malloc` (5,4 kB, 2.19 B). Die Variante B (Assert aus) liegt nur im Kandidaten vor |

**B. Schnittstellen zwischen Logik und Bausteinen**

**B.1 Zeit (`app_clock_t`)**

- `now_ms`: liefert `millis()`. Dafür ist ein C-Zugriff nötig: eine Funktion `uint32_t edge_millis_c(void)` mit `extern "C"`, die `millis()` aufruft. Die Änderung betrifft `system_clock.cpp` und `board.h` (eigene Freigabe).
- `wait_until_ms`: wartet im Superloop bis zum Slot-Beginn. Der Host-Test hat diese Funktion blockierend getestet. Auf dem Ziel bedeutet das aktives Warten. Die Alternative ist ein nicht blockierender Schritt `app_step()`, der aus der Hauptschleife aufgerufen wird. Diese Entscheidung ist offen. Sie ändert die API von `app_logic`, deshalb eigene Freigabe.
- Die Port-Schicht heißt `firmware/platform/stm32f412rg/app_clock_port.c`. Sie implementiert `app_clock_t` über `edge_millis_c()`.

**B.2 Slots (Adapter, je Slot eine Funktion `int (*)(void *)`)**

| Slot | Offset | Budget | Adapter ruft | Rückgabe |
|---|---|---|---|---|
| `APP_IDX_HTS` | 0 ms | 200 ms | `HTS221_Get_Measurement(NULL, &h, &t)` | 0, wenn beides OK |
| `APP_IDX_LSM` | 250 ms | 200 ms | `LSM6DSL_ACC_GYRO_GetRawAccData(ctx, buf)` | 0 bei OK |
| `APP_IDX_LIS` | 500 ms | 200 ms | `lis2mdl_magnetic_raw_get(ctx, mag)` mit Kontext aus `sensor_port_i2c1_lis2mdl_ctx` | 0 bei OK |
| `APP_IDX_LPS` | 750 ms | — | **reserviert**, kein Buszugriff, kein Treiber eingebunden | — |
| `APP_IDX_RENDER` | 1000 ms | 200 ms | Formatierung mit `app_fmt_hts_line` / `app_fmt_tenths`, dann `ssd1306_*`-Aufrufe | 0 bei OK |

- Die Adapter liegen in `firmware/app/phase2/phase2_slots.c` (C). Sie kennen die Treiber, die Logik kennt sie nicht.
- Die Werte aus den Adaptern (Rohwerte, Messumrechnung) gehen über `app_accel_mg`, `app_mag_mG` und die Plausibilitätsfunktionen in die Logik. Die Abbruchkriterien 1, 2, 6 und 7 werden dort ausgewertet.

**B.3 Anzeige**

- Die Zeilen (`Font_6x8`, y = 0, 16, 32, 48) entstehen in `phase2_slots.c`. Der Text kommt aus `app_fmt_hts_line` und den Formatierern. Der Pufferinhalt geht per `ssd1306_*` an das Display.
- Die `ssd1306_port_i2c1.c`-Funktionen bleiben unverändert.

**B.4 Abbruch und Watchdog**

- Bei `app.abort == 1`: Display zeigt `ABBRUCH`, die Sensorslots laufen nicht mehr. Kein automatischer Neustart, damit eine Neustartschleife sichtbar bleibt. Verhalten nur nach Freigabe.
- Watchdog: Die Fütterung steht in der **Hauptschleife**, nie in einem Slot (2.3, 2.11). Wenn ein Slot hängt, bleibt die Fütterung aus und der Watchdog setzt zurück. Das ist die gewollte Schutzwirkung.

**B.5 Abgrenzung zu echten Ziel-Timeouts und `tests/oled_sensor/`**

- **Heute:** Der Timeout in `app_logic` misst nur die Dauer **nach** dem Aufruf. Ein Bus-Aufruf, der hängt, blockiert den Superloop.
- **Der eigentliche Schutz** liegt in der Port-Schicht. `i2c1_poll.c` begrenzt jede Warteschleife auf eine feste Zahl Durchläufe (2.10). Die Umrechnung in Millisekunden ist **nicht gemessen** und braucht einen Hardwaretest. Eine echte Zeitbegrenzung über einen Timer oder SysTick-Interrupt ist eine eigene Umsetzung (Freigabe).
- **`tests/oled_sensor/`** bleibt Testcode mit eigenem `main()`. Er wird **nicht** übernommen. Die Anwendung in `firmware/app/phase2/` hat ihren eigenen Einstieg.

**C. CMake-Konzept (selektiv, explizit, ohne `GLOB`)**

- Kein Eingriff in `edgenode.elf`. Der Release-Pfad bleibt unverändert, damit das Release-Abbild `736c657a…` gleich bleibt.
- Neue Option `EDGE_PHASE2` (Standard `OFF`). Nur bei `ON` wird ein zweites Ziel `phase2.elf` angelegt. Die Datei dafür: `cmake/phase2.cmake`, eingebunden über `include(...)` mit der Bedingung `if(EDGE_PHASE2)`.
- Quellliste des Ziels, nur explizit:
  - Plattform: `startup.c`, `system_clock.cpp`, `uart_backend.cpp`, `reset_watchdog.cpp`, `fault.cpp`, `i2c1_poll.c`, `sensor_port_i2c1.c`, `ssd1306_port_i2c1.c`, `app_clock_port.c`
  - Anwendung: `firmware/app/phase2/app_logic.c`, `phase2_slots.c`, `phase2_main.cpp` (oder C-Einstieg)
  - Treiber: `third_party/st-mems/HTS221_driver.c`, `LSM6DSL_acc_gyro_driver.c`, `lis2mdl_reg.c`, `third_party/ssd1306/ssd1306.c`, `ssd1306_fonts.c`
  - Core: `core/log.cpp`, falls benötigt
- Include-Pfade nur für das Ziel `phase2.elf`, nicht global.
- Linkoptionen wie beim Release (`-T`, `--gc-sections`). Zusätzlich zu prüfen: `--specs=nosys.specs`, falls Libc-Stubs fehlen. Das ist eine Entscheidung für den Build-Schritt.
- Ausgabe: `phase2.elf`, `phase2.bin` mit eigener Größenprüfung. Kein Überschreiben von `edgenode.bin`.
- Prüfung nach der Änderung: Standard-Build ohne `EDGE_PHASE2` muss `edgenode.bin` mit SHA-256 `736c657a…` ergeben. Das ist die Regressionsprüfung für den Release-Pfad.

**D. Festgelegt und offen**

| Punkt | Status |
|---|---|
| Logik unter `firmware/app/phase2/` (2.30) | festgelegt, Ablage freigegeben |
| Getrennte Ziel-Option `EDGE_PHASE2` (Standard OFF) | Vorschlag, Freigabe nötig |
| `edge_millis_c()` und `app_clock_port.c` | Vorschlag, Freigabe nötig (Änderung an `system_clock.cpp`) |
| Blockierendes `wait_until` oder nicht blockierender `app_step()` | **offen**, Entscheidung vor der Umsetzung |
| `HTS221`-Assert aus (Variante B) im Repo-Pfad | **Freigabe nötig**, neue Hash-Tabelle in `NOTICE.md` |
| Libc-Stubs / `nosys.specs` | **offen**, Prüfung beim Build-Schritt |
| Abbruchverhalten `ABBRUCH` ohne Neustart | Vorschlag, Freigabe nötig |
| D8 (Lizenzprüfung ST-Treiber) vor Übernahme | **Pflicht** laut 2.1 Gate-Stand |
| Echte Zeitbegrenzung der Busaufrufe | **Freigabe nötig**, danach Hardwaretest |

**E. Freigaben (je eigene Freigabe, nichts davon ist mit diesem Plan erteilt)**

1. Änderung einer CMake-Datei (`firmware/CMakeLists.txt`, neue `cmake/phase2.cmake`).
2. HTS221-Anpassung im Repo-Pfad (`HTS221_driver.h`, Zeile 49) mit `NOTICE.md`-Eintrag und Hash.
3. Änderung an `system_clock.cpp` und `board.h` für `edge_millis_c()`.
4. Jeder Ziel-Build von `phase2.elf` (Arm-Toolchain 10.3.1), mit Größen- und SHA-Protokoll.
5. Echte Zeitbegrenzung der Busaufrufe (Timer oder SysTick).
6. Jeder Flash, je Aufruf, mit Sektor-0-Prüfung, Rücklese und Restore.
7. Standalone-Lauf über VBUS nach 2.26 und 2.27 C.

**F. Abgrenzung und Schutzregeln**

- Dieser Plan ändert keine Datei im Repo. Er beschreibt nur den Weg.
- Kein Flash. Kein ST-LINK- oder SWD-Zugriff. Kein Git-Commit. Kein Pi-Zugriff in diesem Schritt.
- Kandidaten `1092494d…`, `400e9213…` und `6d769c27…` unverändert.
- `<dienst-A>.service` (`<dienst-A>`, PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst, gestartet, gestoppt oder neu gestartet.
- Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`, 1 048 576 B) unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt.

### 2.33 D8-Lizenzprüfung, Ablaufmodell und Abbruchverhalten (Stand 2026-12-15)

**Status: Prüfung und Empfehlung. Keine Änderung an CMake, `system_clock.cpp`, `board.h`, `NOTICE.md`, `app_logic` oder `tests/host/`. Kein Ziel-Build, kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit.** Pi-Zugriff nur lesend (`nm`, `sha256sum`, `grep`). Es wurde nichts auf dem Pi angelegt.

**1. D8-Lizenzprüfung der ST-Treiber**

**A. Befund je Datei (lokal geprüft)**

| Datei | Lizenzkopf im Quelltext | Klauseln gefunden | Haftungsausschluss | SHA-256 (Anfang) | Abgleich mit `NOTICE.md` |
|---|---|---|---|---|---|
| `HTS221_driver.c` | ST, 2016, BSD-3-Clause | 3 | ja | `bfacef80…` | stimmt |
| `HTS221_driver.h` | ST, 2016, BSD-3-Clause | 3 | ja | `dbf08e37…` | stimmt |
| `LSM6DSL_acc_gyro_driver.c` | ST, 2016, BSD-3-Clause | 3 | ja | `63aa4861…` | stimmt |
| `LSM6DSL_acc_gyro_driver.h` | ST, 2016, BSD-3-Clause | 3 | ja | `e28bfc09…` | stimmt |
| `lis2mdl_reg.c` | ST, 2021, verweist auf `LICENSE`-Datei | 0 im Quelltext | nur in der Lizenzdatei | `704e3da4…` | stimmt |
| `LICENSE-ST-lis2mdl-pid.txt` | BSD-3-Clause, ST, 2019 | Lizenztext vollständig | ja | `b54f36a4…` | stimmt |

- **Lizenztyp:** BSD-3-Clause (permissiv). Nach `ADR-08`, Regel 2, zulässig.
- **Bedingungen:** Weitergabe von Quell- und Binärform nur mit Copyright-Hinweis, Lizenztext und Haftungsausschluss. Der Name von STMicroelectronics darf nicht zur Werbung oder Billigung verwendet werden.
- **Pflicht bei Binärweitergabe:** Der Hinweis muss in der Dokumentation oder den Begleitdateien des Abbilds stehen. Für ein rein internes Abbild gilt das nur bei Weitergabe.
- **Geprüft:** Die drei BSD-Klauseln und der Haftungsausschluss stehen in den vier Dateien mit Kopf. Der Wortlaut ist damit im Repo vollständig vorhanden.
- **Nicht geprüft:** Die Lizenz des Quellrepositoriums `microsoft/devkit-sdk` (MIT laut `NOTICE.md`) bleibt getrennt. Sie betrifft nur die Herkunft, nicht die ST-Dateien.

**B. Pflichttext für `NOTICE.md` (Entwurf, nicht eingetragen)**

> Die Dateien `HTS221_driver.c/.h` und `LSM6DSL_acc_gyro_driver.c/.h` stammen von STMicroelectronics und stehen unter der BSD-3-Clause-Lizenz. Der Lizenzkopf bleibt in jeder Datei unverändert erhalten. Bei jeder Weitergabe in Quell- oder Binärform bleiben Copyright-Hinweis, Lizenzbedingungen und Haftungsausschluss erhalten. `lis2mdl_reg.c/.h` steht unter der BSD-3-Clause-Lizenz von STMicroelectronics (Lizenztext in `LICENSE-ST-lis2mdl-pid.txt`). Der Name STMicroelectronics wird nicht zur Werbung oder Billigung verwendet.

**C. Auswirkung der Abschaltung von `USE_FULL_ASSERT_HTS221` (Repo-Pfad, Variante B)**

Die Zahlen stammen aus 2.19 B und 2.20 B. Sie sind nicht neu gemessen.

| Größe | Mit Assert (Variante A) | Ohne Assert (Variante B) | Differenz |
|---|---|---|---|
| Abbild `-Os` (Test-Abbild) | 14 880 B | 8 440 B | **6 440 B** |
| davon `printf`/stdio/malloc-Kette | 5 390 B | 0 B | 5 390 B |
| Sektor 0, frei | 1 504 B | 7 944 B | +6 440 B |
| `bss` (statisches RAM) | 1 096 B | 1 080 B | 16 B |
| Syscall-Symbole im Abbild (`_write`, `_sbrk`, `_read`, `_close`, `_fstat`, `_isatty`, `_lseek`) | **vorhanden** | **nicht vorhanden** | |

- **Planungsbudget 115,2 KB:** Die statischen Zahlen ändern sich um 16 B. Die Summe 9 272 B (Variante B) bzw. 9 288 B (Variante A) bleibt praktisch gleich. Die Anteile liegen bei rund 7,9 % bzw. 7,5 % der 120-KB-Schwelle (ADR-01, Kriterium 2).
- **Nicht im Budget erfasst:** Mit Assert wird `malloc` (über `_sbrk`) in den Abbild-Pfad gezogen. Der Heap liegt im SRAM oberhalb des `bss` und ist in der Budgetrechnung nicht enthalten. Das ist ein unbudgetierter Verbraucher. Variante B entfernt ihn.
- **Stack:** Der Stack von `printf` und `vfprintf` ist nicht gemessen. Die Summe mit Assert ist deshalb **keine belastbare obere Grenze**. Variante B schließt diese Unsicherheit aus, weil der Pfad nicht mehr im Abbild liegt.
- **Folgerung:** Die Abschaltung ändert das Budget kaum, sie beseitigt aber einen ungemessenen Heap- und Stack-Pfad. Das spricht für Variante B.

**D. Text für `NOTICE.md` (Entwurf, Änderung nur mit gesonderter Freigabe)**

> **Anpassung Variante B (Repo-Übernahme, Entwurf).** In `HTS221_driver.h`, Zeile 49, ist `#define USE_FULL_ASSERT_HTS221` auskommentiert. Ursache: Mit aktivem Schalter zieht die Assert-Funktion `HTS221_assert_failed` über `printf` die stdio- und malloc-Kette in das Abbild (ca. 5,4 kB) und enthält eine Endlosschleife. Die Änderung ist eine Kommentierung, sonst ist die Datei unverändert. Original-SHA-256 `dbf08e3728fa1ec6eccd55e69e5d8aea9732b45cb5a6e91b510ca2c85643cbbc`, geänderte Fassung `<neuer Hash nach Übernahme>`. Die BSD-3-Klauseln bleiben vollständig erhalten.

- Der Platzhalter `<neuer Hash nach Übernahme>` wird erst beim Übernahmeschritt gefüllt, mit dem Hash der tatsächlich eingecheckten Datei.
- Die Änderung ist eine Kommentierung (keine neue Funktion). Eine Modifikationsmarkierung im Kopf der Datei ist eine Änderung an der Datei selbst und braucht die gleiche Freigabe.

**2. Ablaufmodell: blockierendes `wait_until` oder nicht blockierendes `app_step()`**

**A. Vergleich**

| Kriterium | Blockierend `wait_until` (Host-Stand) | Nicht blockierend `app_step()` |
|---|---|---|
| Determinismus der Starts (0, 250, 500, 1000 ms) | exakt, weil die Schleife bis zum Slot wartet | exakt, solange jeder Slot innerhalb seiner Lücke endet. Startzeiten bleiben gleich |
| Hauptschleife während des Wartens | **blockiert** | läuft weiter, `app_step()` kehrt sofort zurück |
| Watchdog-Fütterung in der Hauptschleife | nur einmal je Rahmen (alle 3 s), oder die Wartezeit muss füttern, was verboten ist | bei jedem Durchlauf der Hauptschleife, also in Millisekunden |
| Wirkung des IWDG-Timeouts | Die Fütterung kommt nur alle 3 s. Der Watchdog (max. 4 095 ms, nominal 1 ms pro Tick) liegt dann knapp daneben und kann auslösen | Ausreichend Abstand zum Timeout |
| LPS22HB-Slot bei 750 ms | Freie Zeit wird nur gewartet, nicht genutzt | Freie Zeit ist Leerlauf, Hauptschleife füttert |
| Testbarkeit in `tests/host/` | Simulation über `sim_wait` | Simulation über Zeitvorschub, Schritt für Schritt. Gut testbar und ohne Wartefunktion |
| Ziel-Risiko | Blockierend im Superloop, kein Eingriff möglich (z. B. bei Abbruch) | Abbruchzustand jederzeit abfragbar |

**B. Empfehlung**

**Nicht blockierendes `app_step()`.** Gründe:
1. Die Watchdog-Regel aus 2.3 und 2.32 B.4 lässt sich nur einhalten, wenn die Hauptschleife in kurzen Abständen läuft. Blockierendes Warten verletzt das.
2. Der Determinismus bleibt erhalten, weil Slots an festen Zeitpunkten starten. Die Zeitbasis ist der SysTick, nicht die Schleifenzahl.
3. Im Abbruchfall lässt sich der Zustand sofort umschalten.

**C. Erforderliche Anpassung (nur nach Freigabe, noch nicht umgesetzt)**

- `firmware/app/phase2/app_logic.h`:
  - `app_clock_t` verliert `wait_until_ms`. Es bleibt nur `now_ms`.
  - `app_run_frame()` wird ersetzt durch `int app_step(app_t *a)`. Der Rückgabewert ist 1, wenn ein Slot gelaufen ist, sonst 0.
  - Neues Feld `next_idx` (nächster Slot im Rahmen) und `next_due_ms` (Startzeit des nächsten Slots).
- `firmware/app/phase2/app_logic.c`:
  - `app_step()` prüft `now_ms() >= next_due_ms`. Erst dann läuft der Slot. Danach `next_idx` erhöhen. Nach dem letzten Slot Rahmenzähler erhöhen und `frame_start_ms` um 3 000 ms verschieben.
  - Verspätung (`late`) wird wie bisher gezählt, wenn `now` über `next_due_ms` liegt.
- `tests/host/test_app_logic.c`:
  - Die Stub-Funktion `sim_wait` entfällt. Ein Helfer `drive(a, sim, ms)` ruft `app_step()` auf und setzt die simulierte Zeit auf den nächsten Fälligkeitszeitpunkt.
  - Die bestehenden 16 Testfunktionen bleiben inhaltlich gleich, nur der Treiber ändert sich. Erwartung bleibt 81 Prüfungen, bis neue Fälle dazukommen.
  - Neu: T17 (Fütterung): ein Zähler für die Watchdog-Fütterung läuft pro `app_step()`-Aufruf mit. Erwartung: mehr Fütterungen als Slot-Läufe.
  - Neu: T18 (Abbruch): nach `abort` laufen keine Sensorslots mehr, der Abbruchtext wird genau einmal gerendert.

**3. Abbruchverhalten `ABBRUCH` ohne Neustart**

**A. Auslöser** (Kriterien aus 2.19 E, Zuordnung zur Abbruchgrund-Nummer)

| Code | Grund | Quelle |
|---|---|---|
| `E1` | Setup-Bits ungleich 0 | Kriterium 1 |
| `E2` | `rc ≠ 0` in drei Rahmen in Folge, Sensor angegeben | Kriterium 2 |
| `E6` | Temperatur- oder Feuchtewert außerhalb des Plausibilitätsbands | Kriterium 6 |
| `E7` | Achsen unverändert über 10 Wiederholungen | Kriterium 7 |

Kriterium 3 (Stillstand über 4 s) und Kriterium 4 (keine UART-Ausgabe, Neustartschleife) sind mit dem `app_step()`-Modell nur durch Zeitvergleich erfassbar. Die Umsetzung ist ein eigener Schritt.

**B. Zielzustand nach dem Abbruch**

1. **Sensor-Buszugriffe beenden.** Alle drei Sensorslots werden `reserved` gesetzt. Zusätzlich wird die I²C1-Peripherie abgeschaltet (Bit PE = 0 in I2C1_CR1), damit die Leitungen nicht mehr getrieben werden. Dafür braucht es eine neue Funktion im Port (`i2c1_poll_disable()`), die nur nach Freigabe entsteht.
2. **Display-Hinweis.** Der Renderslot zeigt genau zwei Zeilen: `ABBRUCH <Code>` und die betroffenen Sensoren mit ihrem letzten `rc`. Beispiel: `ABBRUCH E2` / `HTS LSM`. Die Anzeige wird nur einmal gezeichnet, nicht in jedem Rahmen neu. Das vermeidet Lastspitzen auf dem Bus.
3. **Fütterung.** Die Hauptschleife füttert den Watchdog weiter (Schritt `app_step()` + Fütterung). Es kommt **keine** Reset-Schleife zustande. Der Zustand bleibt stehen, bis der Nutzer eingreift.
4. **Ausgabe.** Eine UART-Zeile `ABBRUCH <Code> rc=<…>` im Abstand von 10 s, damit eine laufende Konsole den Zustand sieht. Ohne Konsole bleibt nur das Display.
5. **Kein Neustart.** Ein Reset erfolgt nur durch den Nutzer (Netz aus/ein oder Reset-Taste). Ein automatischer Neustart würde die Ursache verdecken.
6. **D7 (WLAN)** bleibt gesperrt. Im Abbruchzustand läuft kein WLAN-Pfad.

**C. Grenzen dieses Zielzustands**

- Schlägt der Display-Schreibzugriff selbst fehl, bleibt nur die UART-Zeile. Bei fehlender Konsole ist der Zustand dann nicht sichtbar. Das ist vorab zu akzeptieren oder durch eine zweite Anzeige (LED) zu ergänzen.
- Ein Hang im Bus-Aufruf vor dem Abbruch ist mit dem Modell nicht abgefangen. Dafür gelten die Grenzen aus 2.32 B.5.
- Der Zustand ist **nicht geprüft**. Die Umsetzung braucht eigene Tests (T18) und einen Hardwaretest mit Display.

**4. Linker-Prüfung: `nosys.specs`**

**A. Lesende Prüfung der vorhandenen Abbilder (Pi, `nm`, keine Änderung)**

| Abbild | Undefinierte Symbole | Syscall-Symbole im Abbild |
|---|---|---|
| Release `edgenode.elf` (SHA-256 `736c657a…`, `edgenode.bin`) | keine | keine |
| Variante B `oled-B-Os.elf` | keine | keine |
| Variante A `oled-Os.elf` (Assert an) | keine (alles gebunden) | **ja**: `_write`, `_sbrk`, `_read`, `_close`, `_fstat`, `_isatty`, `_lseek`, dazu `printf`, `_printf_r`, `_vfprintf_r`, `_malloc_r` |

- Die Release-Linkkonfiguration (`-T` und `--gc-sections`, ohne `--specs`) baut das Release-Abbild ohne Syscall-Symbole. Das Release-Abbild ist damit unabhängig von `nosys`. Das Release-SHA-256 `736c657a…` wurde am Pi bestätigt.

**B. Ergebnis**

- **Variante B (Assert aus) braucht `nosys.specs` nicht.** Im Abbild liegen keine Syscall-Symbole. Ein Link ohne `--specs` findet keine Referenz, die `nosys` auflösen müsste.
- **Variante A (Assert an) braucht `nosys.specs` oder eigene Stubs**, weil `printf` und `malloc` die Syscalls benötigen. Die Schlussfolgerung „ohne nosys wäre der Link fehlgeschlagen“ ist aus dem Abbild abgeleitet, **nicht im Link getestet**.
- **`memcpy` und `memset`** (SSD1306-Treiber) sind im Abbild als Textsymbole vorhanden. Sie brauchen keine Syscalls.

**D. Empfehlung**

- `phase2.elf` ohne `--specs=nosys.specs` bauen, nur mit Variante B.
- Eine Absicherung im Build-Schritt, nach dem Link: Abbruch, wenn eines der Symbole `printf`, `malloc`, `_malloc_r`, `_write`, `_sbrk` im Abbild steht. Das erzwingt Variante B ohne Sonderregel.
- Diese Prüfung ist ein eigener Schritt (Abschnitt E).

**E. Freigaben (nichts davon ist mit diesem Abschnitt erteilt)**

| Schritt | Freigabe nötig |
|---|---|
| Änderung von `NOTICE.md` (Abschnitt 1 D) | ja |
| HTS221-Assert-Anpassung im Repo-Pfad, mit neuem Hash | ja |
| Umstellung auf `app_step()` in `app_logic.h/.c` und `test_app_logic.c` | ja |
| Neue Port-Funktion `i2c1_poll_disable()` | ja |
| Symbol-Prüfung nach dem Link in CMake | ja (CMake-Änderung) |
| Jeder Ziel-Build und Flash | ja, je Aufruf |

**5. Aufräumen und Schutzregeln**

- Keine Scratch-Ordner auf dem Pi angelegt. Die Pi-Zugriffe waren rein lesend (`nm`, `sha256sum`, `find`, `grep`).
- Kein Flash. Kein ST-LINK- oder SWD-Zugriff. Kein Git-Commit. Keine Änderung an CMake, `system_clock.cpp`, `board.h`, `NOTICE.md`, dem ST-Treiberpfad, `app_logic` oder `tests/host/`.
- Kandidaten `1092494d…`, `400e9213…` und `6d769c27…` unverändert.
- `<dienst-A>.service` (`<dienst-A>`, PID <PID-A>) und `<dienst-B>` (PID <PID-B>) nicht angefasst, gestartet, gestoppt oder neu gestartet.
- Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`, 1 048 576 B) unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt.

### 2.34 Umsetzung der Bausteine aus 2.33 (Stand 2026-12-15, nicht eingecheckt, nicht geflasht)

**Status: umgesetzt im Arbeitsverzeichnis, geprüft im Pi-Temp-Ordner.** Freigabe: Bündel für die Bausteine aus 2.33 (NOTICE, `app_step()`, ABBRUCH ohne Neustart, `EDGE_PHASE2`-Ziel). Kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, kein Eingriff in laufende Dienste.

**1. Geänderte und neue Dateien**

| Datei | Art | Inhalt |
|---|---|---|
| `firmware/app/phase2/app_logic.h` | geändert | `app_step()`-API, Abbruchcodes E1/E2/E6/E7, Slot- und Zeittypen |
| `firmware/app/phase2/app_logic.c` | geändert | nicht blockierender Ablauf, Abbruchzählung, Formatierung der Abbruchzeilen |
| `firmware/app/phase2/phase2_slots.h` | neu | Zustand `phase2_t`, Konfiguration der Sensoren, Slot-Start |
| `firmware/app/phase2/phase2_slots.c` | neu | Slot-Adapter HTS221, LSM6DSL, LIS2MDL, reservierter LPS-Slot ohne Buszugriff, Prüfung E6/E7, OLED-Zeilen |
| `firmware/app/phase2/phase2_main.cpp` | neu | Hauptschleife: Watchdog-Fütterung, ein Slot je Durchlauf, Rahmenzeile, Abbruchzeile alle 10 s |
| `firmware/platform/stm32f412rg/app_clock_port.c` | neu | `app_clock_t` über `edge_millis_c()` |
| `firmware/platform/stm32f412rg/edge_clock.h` | neu | C-Zugriff auf `millis` |
| `firmware/platform/stm32f412rg/system_clock.cpp` | geändert | `extern "C" edge_millis_c()` angehängt, `board.h` unverändert |
| `firmware/platform/stm32f412rg/i2c1_poll.c/.h` | geändert | `i2c1_poll_disable()`: PE = 0, Bereitschaftsflag zurück. Danach liefern alle Funktionen ARG |
| `firmware/third_party/st-mems/HTS221_driver.h` | geändert | Zeile 49: `USE_FULL_ASSERT_HTS221` auskommentiert. SHA-256 `ec5cee97349d31f072fbaf4dd4d5cc3726da889ebe9adc0d07089bd55450090e` (vorher `dbf08e37…`). `HTS221_driver.c` unverändert (`bfacef80…`) |
| `firmware/third_party/st-mems/NOTICE.md` | geändert | Hash-Tabelle, Abschnitt „Anpassung Variante B (im Repo-Pfad übernommen)“, Hinweise zur BSD-3-Pflicht. Platzhalter aus 2.33 D gefüllt |
| `firmware/CMakeLists.txt` | geändert | Option `EDGE_PHASE2` (Standard OFF), `include(cmake/phase2.cmake)` nur bei ON. Release-Ziel unverändert |
| `firmware/cmake/phase2.cmake` | neu | Ziel `phase2.elf`, explizite Quelllisten ohne GLOB, `tests/oled_sensor/` nicht enthalten |
| `firmware/cmake/check_phase2_symbols.sh` | neu | Post-Link-Prüfung: bricht ab bei `printf`, `malloc`, `_write`, `_sbrk` und weiteren Libc-Ein-/Ausgabe- und Heap-Symbolen |
| `tests/host/test_app_logic.c` | geändert | 23 Testfunktionen (T01–T22, mit T06b), 111 Prüfungen |
| `tests/host/README.md` | geändert | Zählung, T17–T22, Hinweis auf `EDGE_PHASE2` |

Hashes der neuen und geänderten Dateien (Pi-Kopie, SHA-256, Anfang): `app_logic.c` `27857c50…`, `phase2_slots.c` `4a744a2c…`, `phase2.cmake` `0ddde087…`, `firmware/CMakeLists.txt` `056a09e4…`.

**2. Umsetzung je Punkt aus 2.33**

- **Ablauf (2.33 B):** `app_step()` kehrt sofort zurück und bearbeitet höchstens einen fälligen Slot. Startzeiten 0 / 250 / 500 / 750 (reserviert, `run = NULL`, kein Buszugriff) / 1 000 ms. Die Zeit kommt aus dem SysTick über `edge_millis_c()`.
- **ABBRUCH ohne Neustart (2.33 3 B):** Nach drei Fehlern in Folge eines Sensors (E2) oder bei E1, E6, E7 werden die Sensorslots übersprungen. Die I²C1-Peripherie wird bei Abbruch nicht abgeschaltet. `i2c1_poll_disable()` ist vorhanden, aber nicht aufgerufen (siehe Abschnitt 5). Der Renderslot zeigt einmal `ABBRUCH E<code>` und die betroffenen Sensoren (`HTS`, `LSM`, `LIS` oder `-`), darunter „Sensoren gestoppt“ und „UART alle 10 s“. Die UART-Zeile kommt alle 10 s aus der Hauptschleife.
- **Fütterung:** Nur in der Hauptschleife, bei jedem Durchlauf, nie in einem Slot.
- **Tests (2.33 C-Liste):** T17 prüft Fütterung je Durchlauf (maximaler Abstand ≤ 1 ms), T18 Abbruchverhalten (keine Buszugriffe nach Abbruch, Anzeige nur einmal), T19 Abbruchzeile alle 10 s, T20 erster Code bleibt, T21 Abbruchzeilen, T22 Platzmangel.
- **Symbolprüfung (2.33 4 D):** Umgesetzt in `firmware/cmake/check_phase2_symbols.sh`, aufgerufen als POST_BUILD vor `phase2.bin`.
- **Setup-Bit 512:** Ein fehlgeschlagener Bus-Init (`sensor_port_i2c1_init() ≠ 0`) setzt das Bit 512. Das ist eine Ergänzung zu den Bits 1–256 aus der Sensorkonfiguration und wird als Abbruch E1 gemeldet.

**3. Prüfergebnisse**

| Prüfung | Ergebnis |
|---|---|
| Host-Test `sh tests/host/build.sh` (Pi-Temp-Kopie, ASan/UBSan `-O1` und `-O2`, `-Wall -Wextra -Werror`) | `ERGEBNIS: 111 bestanden, 0 fehlgeschlagen` in beiden Läufen, rc 0 |
| Release, unveränderter Quellstand (Projekt-Flags: `CMAKE_BUILD_TYPE=Release`, `EDGE_IWDG_ENABLE=OFF`, `EDGE_IWDG_TEST_HANG_MS=0`) | `edgenode.bin` SHA-256 `736c657a19cb5911…`, 3 160 B |
| Release, neuer Stand, `EDGE_PHASE2` aus (Standard) | `edgenode.bin` SHA-256 `736c657a19cb5911…`, 3 160 B, identisch zum Referenzabbild |
| Phase 2, `EDGE_PHASE2=ON`, Release-Flags, Ziel `phase2.elf` | rc 0, keine Warnungen in der Build-Ausgabe (`grep warning`) |
| Symbolprüfung nach dem Link | keine verbotenen Symbole in `phase2.elf` |
| Größe `phase2.elf` (`arm-none-eabi-size`) | text 14 584 B, data 0 B, bss 1 436 B |
| Statisches RAM mit Stack | bss 1 436 B + Stack-Reserve 8 192 B = 9 628 B. Das sind rund 8,2 % der 115,2 KB Planung (117 965 B) bzw. 7,8 % der 120-KB-Schwelle. Die Abweichung zum Budget aus 2.27 (1 080 B bss) ist um 356 B höher. Ursache noch nicht zerlegt |

Hinweis zur Reproduzierbarkeit: Ein erster Versuch ohne `CMAKE_BUILD_TYPE` ergab einen anderen SHA-256 (`74616b00…`), und zwar auch für den unveränderten Quellstand. Die Ursache ist die Build-Konfiguration, nicht der Code. Mit den Projekt-Flags aus `tools/build.sh` stimmt der Referenz-SHA.

**4. Korrekturen zu früheren Abschnitten**

- **Zu 2.33, Abschnitt 4 A und B:** Die Aussage „Release-Linkkonfiguration (`-T` und `--gc-sections`, ohne `--specs`)“ ist falsch. `cmake/arm-none-eabi.cmake` setzt `CMAKE_EXE_LINKER_FLAGS_INIT` mit `--specs=nano.specs --specs=nosys.specs` für alle Ziele, auch für das Release-Ziel. Das Release-Abbild hat trotzdem keine Syscall-Symbole (Referenz-SHA bestätigt). Für `phase2.elf` gilt dasselbe, und die Symbolprüfung besteht. Die Empfehlung „Variante B ohne `nosys`“ ist damit gegenstandslos. Die Symbolprüfung erzwingt den Zustand unabhängig von der Linkoption.
- **Zu 2.33, Abschnitt 2 C und 3 B:** Die dort beschriebenen Änderungen sind jetzt umgesetzt (siehe Abschnitt 1). Der Platzhalter `<neuer Hash nach Übernahme>` in 2.33 D ist mit `ec5cee97…` gefüllt. Der Abschnitt 2.33 selbst bleibt als Entscheidungsstand unverändert.
- **Aufrufhinweis:** Der Pfad in `-DCMAKE_TOOLCHAIN_FILE` muss absolut sein. Ein relativer Pfad wird gegen das Quellverzeichnis `-S firmware` aufgelöst und scheitert. Der Kommentar in `firmware/CMakeLists.txt` nennt den relativen Pfad. Das ist in `tools/build.sh` bereits absolut gelöst.

**5. Offene Punkte (nicht geprüft)**

- **Kein Hardwaretest.** Display, Watchdog, I²C-Verhalten bei Fehlern und das Zeitverhalten am Ziel sind nicht geprüft. Die Zeitbudgets wirken nur nachträglich. Der Schutz vor Hängen liegt in den begrenzten I²C-Wartezeiten, die nicht in Millisekunden gemessen sind.
- **`i2c1_poll_disable()` ist nicht eingebunden:** Die Funktion existiert, wird aber bei Abbruch nicht aufgerufen. Ob die Peripherie bei Abbruch abgeschaltet werden soll, ist eine offene Entscheidung. Aktuell bleibt der Bus aktiv, aber ohne Zugriff der Slots.
- **Schwellen sind Entwurfswerte:** drei Rahmen für E2 und E6, zehn Wiederholungen für E7, Plausibilitätsband 0,0–50,0 °C und 5,0–95,0 %RH. Sie sind nicht gegen Datenblatt oder Messung abgeglichen.
- **Kriterien 3 und 4 aus 2.19 E** (Stillstand über 4 s, fehlende UART-Ausgabe) sind nicht umgesetzt. Das Modell braucht dafür eine Zeitüberwachung, die noch fehlt.
- **Watchdog:** `EDGE_IWDG_ENABLE` ist im Phase-2-Ziel wie im Release aus (Standard OFF). Ein gestarteter IWDG ist nicht abschaltbar. Vor einer Aktivierung ist ein Hardwaretest nötig.
- **Warnungen:** Geprüft mit `arm-none-eabi-gcc` 10.3.1 ohne `-Werror`. Die Ausgabe enthielt keine Warnungen.
- **Stack** der Phase-2-Logik ist nicht gemessen. Der Stack des Testabbilds ist mit 8 192 B reserviert.

**6. Aufräumen und Schutzregeln (Stand dieses Abschnitts)**

- Pi: zwei Temp-Ordner (`~/edgenode-p2check`, `~/edgenode-p2orig`) angelegt und gelöscht. Danach geprüft: beide nicht vorhanden. Keine `sudo`-Befehle.
- Referenz `~/edgenode/build/release/edgenode.bin` nur gelesen: SHA-256 `736c657a…` unverändert.
- Kandidaten `1092494d…` (8 440 B), `400e9213…` (14 880 B) und `6d769c27…` (3 696 B) unverändert vorhanden.
- `<dienst-A>.service` (`<dienst-A>`, PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert. Es gab keinen Eingriff.
- Kein Flash. Kein ST-LINK- oder SWD-Zugriff. Kein Git-Commit.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert.

### 2.35 Offline-Ziel-Build, Symbolprüfung, Map-Analyse und Release-Regression (Stand 2026-12-15)

**Status: Offline-Build auf dem Pi, Temp-Ordner, nicht geflasht.** Kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, kein Eingriff in laufende Dienste. Die Aussage ist eine Build- und Linkprüfung, kein Hardwarenachweis.

**1. Build-Umgebung**

- Pi `<Entwicklungshost-IP>`, Benutzer `<host-user>`, ohne `sudo`. Toolchain `arm-none-eabi-gcc` 10.3.1, `cmake` 3.22.1, `ninja`.
- Quellstand: `firmware/` und `cmake/` aus dem Arbeitsverzeichnis, 45 Dateien, in einen frischen Temp-Ordner kopiert. `phase2_slots.c` mit SHA-256-Anfang `4a744a2c…` wie in 2.34 geprüft.
- Konfiguration mit den Flags aus `tools/build.sh`: `CMAKE_BUILD_TYPE=Release`, `EDGE_IWDG_ENABLE=OFF`, `EDGE_IWDG_TEST_HANG_MS=0`. `CMAKE_TOOLCHAIN_FILE` absolut.

**2. Ziel-Build `EDGE_PHASE2=ON` (`phase2.elf` / `phase2.bin`)**

| Prüfung | Ergebnis |
|---|---|
| Konfiguration und Build (`--target phase2.elf`) | rc 0 |
| Warnungen in der Build-Ausgabe (`grep -ci warning`) | 0 |
| Symbolprüfung `check_phase2_symbols.sh` (POST_BUILD) | „keine verbotenen Libc-Symbole“ |
| Manuelle Gegenprüfung mit `arm-none-eabi-nm` | `printf` 0, `malloc` 0, `_malloc_r` 0, `_write` 0, `_sbrk` 0 Treffer |
| `phase2.bin` | erzeugt, 14 584 B |
| Linker-ASSERT (`_ebss + _stack_reserve <= _estack`) | besteht, sonst hätte der Link abgebrochen |

**3. Sektionsgrößen und Map-Analyse**

Quelle: `arm-none-eabi-size -A build/phase2/phase2.elf` und `build/phase2/firmware.map`.

| Sektion | Größe | Adresse | Bemerkung |
|---|---|---|---|
| `.isr_vector` | 452 B | 0x08000000 | Flash |
| `.text` | 12 080 B | 0x080001C4 | Flash |
| `.rodata` | 2 044 B | 0x080030F4 | Flash |
| `.init_array` / `.fini_array` | 4 B / 4 B | | Flash |
| **Flash gesamt** (= `phase2.bin`) | **14 584 B** | | Sektor 0 hat 16 384 B. Abstand 1 800 B |
| `.data` | 0 B | | |
| `.bss` | 1 436 B (0x59C) | 0x20000000 | statisches RAM |
| Stack-Reserve (`_stack_reserve`) | 8 192 B (0x2000) | | aus dem Linker-Skript |
| **Statisches RAM + Stack-Reserve** | **9 628 B** | | |

**Einordnung gegen das Budget**

| Grenze | Wert | Belegung durch phase2 | Anteil |
|---|---|---|---|
| Planungsbudget 115,2 KB | 117 965 B | 9 628 B | 8,2 % (Rest 108 337 B) |
| ADR-01, Kriterium 2 (120 KB) | 122 880 B | 9 628 B | 7,8 % |
| SRAM-Reserve 12,8 KB | 13 107 B | nicht belegt | unverändert |
| SRAM gesamt (128 KB laut Linker-Skript) | 131 072 B | 9 628 B | Rest 121 444 B |

Die Planung trennt 115,2 KB Nutzung und 12,8 KB SRAM-Reserve. Zusammen ergeben sie 128 KB, also den SRAM laut Linker-Skript. Die 8 KB Stack-Reserve sind in der Vorgabe der Planung zugeordnet. Die Tabelle belegt beide Lesarten: Die Belegung von 9 628 B liegt in jeder Lesart innerhalb der Grenzen.

**Zerlegung des `.bss` (Map, Eingabesektionen)**

| Symbol / Modul | Größe | Herkunft |
|---|---|---|
| `SSD1306_Buffer` | 1 024 B | `ssd1306.c` (OLED-Framebuffer) |
| `g_p` (`phase2_t`) | 356 B | `phase2_main.cpp` (Ablaufzustand, Slots, Messwerte, Stuck-Zustand, LIS-Kontext) |
| `SSD1306` (Handle) + Ausrichtung | 8 B | `ssd1306.c` |
| `g_millis`, `g_i2c1_poll_ready`, `g_ssd1306_i2c_last_rc`, `g_sink`, `g_dropped` | 5 × 4 B | Zeit, Bus, Port, Log |
| übrige Module | 28 B | nicht einzeln zerlegt |

**Korrektur zu 2.27:** Das dort angesetzte `bss` von 1 080 B galt für das Testabbild ohne die Zustandsstruktur `phase2_t`. Die Abweichung von 356 B ist damit erklärt: Sie ist die Struktur `g_p` und keine Fehlkalkulation des Stacks.

**Hinweis Sektor 0:** Das Abbild `phase2.bin` (14 584 B) liegt unter der 16-KB-Grenze von Sektor 0. Bevor ein Abbild geflasht wird, bleibt die Sektor-0-Prüfung am finalen Abbild Pflicht (Schutzregel).

**4. Release-Regression `EDGE_PHASE2=OFF`**

| Prüfung | Ergebnis |
|---|---|
| Konfiguration und Build (`edgenode.elf` / `edgenode.bin`) | rc 0, 0 Warnungen oder Fehler |
| `edgenode.bin` SHA-256 | `736c657a19cb59112a44a8b4fd94cfe7881136890afe891e3ff08e54cd297ea6` |
| Größe | 3 160 B |
| Abgleich | identisch mit dem Referenzabbild `736c657a…` (Release-Abbild unverändert) |

Der Vergleich mit dem unveränderten Quellstand (`~/edgenode`, eigener Temp-Ordner mit denselben Flags) ergab ebenfalls `736c657a…`. Die Änderungen an `system_clock.cpp`, `CMakeLists.txt` und `i2c1_poll` wirken daher nicht auf das Release-Abbild.

**5. Aufräumen und Schutzregeln (Stand dieses Abschnitts)**

- Pi: Temp-Ordner `~/edgenode-p2final` angelegt. Die früheren Temp-Ordner `~/edgenode-p2check` und `~/edgenode-p2orig` wurden vorher entfernt. Danach geprüft: keiner der Temp-Ordner vorhanden. Keine Skripte, Archive oder Hilfsdateien auf dem Pi übrig.
- Referenz `~/edgenode/build/release/edgenode.bin` nur gelesen, SHA-256 `736c657a…` unverändert.
- Kandidaten unverändert: `oled-B-Os.bin` 8 440 B (`1092494d…`), `oled-Os.bin` 14 880 B (`400e9213…`), `whoami-Os.bin` 3 696 B (`6d769c27…`).
- `<dienst-A>.service` (`<dienst-A>`, PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert. Es gab keinen Eingriff.
- Restore-Abbild (`495b6cf9…`, 1 048 576 B) nicht berührt.
- Kein Flash. Kein ST-LINK- oder SWD-Zugriff. Kein Git-Commit.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert.

**6. Offene Punkte**

- Kein Hardwaretest. Das Abbild ist nur gebaut und gelinkt.
- Die Entscheidung, ob `i2c1_poll_disable()` beim ABBRUCH aufgerufen wird (siehe 2.34, Abschnitt 5), ist weiterhin offen.
- Der Stack der Phase-2-Logik ist nicht gemessen. Die 8 192 B sind eine Reserve, kein Messwert.

### 2.36 I²C1-Stillegung im ABBRUCH, Host-Test T23 und aktualisierter Prüfbau (Stand 2026-12-15)

**Status: umgesetzt im Arbeitsverzeichnis, geprüft im Pi-Temp-Ordner, nicht geflasht.** Kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, kein Eingriff in laufende Dienste.

**1. Umsetzung**

- **Bedingung in der Logik:** `app_abort_bus_stop_due()` in `app_logic.h/.c`. Sie ist 1, wenn ein Abbruch aktiv ist und die Abbruchanzeige gezeichnet wurde. Damit ist die Reihenfolge (Sensorslots gestoppt, Anzeige einmal, dann Bus) im Host-Test prüfbar.
- **Aufruf im Ziel:** `phase2_main.cpp`, direkt nach `app_step()`. Sobald die Bedingung erfüllt ist, ruft die Hauptschleife `i2c1_poll_disable()` genau einmal auf (Flag `bus_stopped`). Danach folgt eine UART-Zeile „I2C1 stillgelegt (Abbruch)“.
- **Unverändert im ABBRUCH-Zustand:** Watchdog-Fütterung in jedem Schleifendurchlauf, die UART-Abbruchzeile alle 10 s, kein Neustart. Die Anzeige wird nicht mehr neu gezeichnet, weil der Renderslot nach dem Abbruch übersprungen wird.
- **Busaktivität:** Nach dem Stillegen liefern alle Portfunktionen ARG (`g_i2c1_poll_ready = 0`). Die Sensorslots laufen nicht mehr. Ein Zugriff auf den Bus ist damit nicht vorgesehen.

**Korrekturen zu früheren Abschnitten**

- **Zu 2.34, Abschnitt 2 und 5:** Der Satz „I²C1 wird bei Abbruch nicht abgeschaltet“ und die offene Entscheidung zu `i2c1_poll_disable()` sind mit dieser Umsetzung erledigt.
- **Zu 2.34, Abschnitt 3 und 2.34 Zeile „Tests“:** Die Zählung „23 Funktionen, 111 Prüfungen“ gilt nicht mehr. Der aktuelle Stand ist 24 Funktionen, 116 Prüfungen (T23).

**2. Host-Test (`sh tests/host/build.sh`, Pi-Temp-Kopie)**

| Prüfung | Ergebnis |
|---|---|
| Lauf 1: ASan/UBSan, `-O1`, `-fno-sanitize-recover=all` | `ERGEBNIS: 116 bestanden, 0 fehlgeschlagen` |
| Lauf 2: `-O2` | `ERGEBNIS: 116 bestanden, 0 fehlgeschlagen` |
| Gesamt | rc 0, „beide Laeufe ohne Fehler“ |

T23 prüft: kein Bus-Stopp ohne Abbruch; kein Stopp vor der Anzeige; genau eine Anzeige; keine Sensorzugriffe während des Abbruchs; Stopp nach der Anzeige fällig.

**3. Prüfbau und Release-Regression (Pi-Temp-Ordner, Projekt-Flags: `CMAKE_BUILD_TYPE=Release`, `EDGE_IWDG_ENABLE=OFF`, `EDGE_IWDG_TEST_HANG_MS=0`)**

| Prüfung | Ergebnis |
|---|---|
| `phase2.elf` (`EDGE_PHASE2=ON`), Build | rc 0, 0 Warnungen in der Build-Ausgabe |
| Symbolprüfung POST_BUILD | „keine verbotenen Libc-Symbole“ |
| Gegenprüfung `arm-none-eabi-nm` | `printf` 0, `malloc` 0, `_malloc_r` 0, `_write` 0, `_sbrk` 0 Treffer |
| `phase2.bin` | 14 720 B (vorher 14 584 B, +136 B) |
| Sektionen `phase2.elf` | `.isr_vector` 452 B, `.text` 12 188 B (vorher 12 080 B), `.rodata` 2 072 B (vorher 2 044 B), `.init_array`/`.fini_array` je 4 B, `.data` 0 B |
| `.bss` (Map) | 1 436 B, unverändert. `g_p` 356 B, `SSD1306_Buffer` 1 024 B |
| Statisches RAM mit Stack-Reserve | 1 436 + 8 192 = 9 628 B. Anteil am Planungsbudget (117 965 B) 8,2 %, an der 120-KB-Schwelle (122 880 B) 7,8 %. Unverändert zu 2.35 |
| Flash gegen Sektor 0 (16 384 B) | 14 720 B, Abstand 1 664 B |
| Release, `EDGE_PHASE2=OFF`, Build | rc 0, 0 Warnungen oder Fehler |
| Release `edgenode.bin` SHA-256 | `736c657a19cb59112a44a8b4fd94cfe7881136890afe891e3ff08e54cd297ea6`, 3 160 B, **identisch zum Referenzabbild** |

Die Zunahme im Flash (+136 B: `.text` +108 B, `.rodata` +28 B) ist gemessen. Die Zuordnung auf die neue Bedingung und den Aufruf in der Hauptschleife ist vermutet und nicht einzeln zerlegt.

**4. Aufräumen und Schutzregeln**

- Pi: Temp-Ordner `~/edgenode-busstop` angelegt, mit `rm -rf` gelöscht, danach geprüft: nicht vorhanden. Keine Skripte, Archive oder Hilfsdateien übrig. Keine `sudo`-Befehle.
- Referenz `~/edgenode/build/release/edgenode.bin` nur gelesen, SHA-256 `736c657a…` unverändert.
- Kandidaten unverändert: `oled-B-Os.bin` 8 440 B (`1092494d…`), `oled-Os.bin` 14 880 B (`400e9213…`), `whoami-Os.bin` 3 696 B (`6d769c27…`).
- `<dienst-A>.service` (`<dienst-A>`, PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert. Kein Eingriff.
- Restore-Abbild (`495b6cf9…`, 1 048 576 B) nicht berührt.
- Kein Flash. Kein ST-LINK- oder SWD-Zugriff. Kein Git-Commit.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt.

**5. Offene Punkte**

- Kein Hardwaretest. Ob die I²C1-Stillegung am Board die Leitungen wie erwartet freigibt, ist nicht geprüft. Die Stillegung ist ein reines Peripherie-Abschalten im Code (PE = 0).
- Ein Neustart ist im ABBRUCH-Zustand nicht vorgesehen. Die Freigabe eines Reset durch den Nutzer bleibt offen (2.33 3 B, Punkt 5).

### 2.37 Kontrollierter Hardware-Testlauf `phase2.bin` mit Restore (Stand 2026-12-15)

**Status: Flash auf das Board, Test und Restore durchgeführt, Restore verifiziert.** Freigabe ausschließlich für diesen einen Testlauf mit anschließendem Restore. Danach kein weiterer Flash. Kein Git-Commit. Keine Änderung an `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>).

**1. Abbild und Ausgangszustand**

| Größe | Wert |
|---|---|
| `phase2.bin` (`EDGE_PHASE2=ON`, Release-Flags, Temp-Ordner auf dem Pi) | 14 720 B, SHA-256 `da460a822d5742cb44c7b99ae4dc415cd62f9d5b6e707a6871d18f71e0c42483` |
| Vektoren | SP `0x20020000`, Reset `0x08000481` (Thumb) |
| Sektor 0 vor dem Flash (OpenOCD `dump_image`, 16 384 B) | SHA-256-Anfang `ec647d4c…`, entspricht dem Restore-Zustand |

**2. Ablauf**

- `tools/flash.sh` mit `EDGE_FLASH_EXECUTE=1` (Prüfungen: Größe, Prüfsumme, Vektoren, Backup-Prüfsumme `495b6cf9…`, keine Belegung von `ttyACM0` oder ST-LINK). OpenOCD: `Programming Finished`, `Verified OK`, `Resetting Target`, rc 0.
- Konsolenmitschnitt `/dev/ttyACM0`, 115 200 Bd, direkt nach dem Reset gestartet. Der Mitschnitt endete nach höchstens 150 s, dann war die Gerätedatei wieder frei.
- Rücklesen von Sektor 0 nach dem Test: die ersten 14 720 B haben SHA-256-Anfang `da460a82…`, der Rest ist `0xFF`.
- `tools/restore-backup.sh` im Modus `sector0` mit `EDGE_RESTORE_EXECUTE=1`: `wrote 16384 bytes`, `verified 16384 bytes`, rc 0.
- Rücklesen nach dem Restore: Sektor 0 SHA-256-Anfang `ec647d4c…`. Ausgangszustand wiederhergestellt.

**3. Ergebnisse auf dem Ziel**

| Prüfpunkt | Befund | Quelle |
|---|---|---|
| Start | `UP bits=0x00000000`. Die Zeile `SETUP` ist im Mitschnitt abgeschnitten, weil der Mitschnitt nach dem Reset begann | Konsole |
| 3-s-Zyklus | 50 Rahmen (`F 1` bis `F 50`) im Mitschnitt von höchstens 150 s, also konsistent mit 3 s je Rahmen. Der Zyklus wurde nicht zeitlich gemessen (keine Zeitstempel im Protokoll) | Konsole |
| Sensorik | `HTS221 rc=0`, `LSM6DSL rc=0`, `LIS2MDL rc=0` in allen 50 Rahmen | Konsole |
| Anzeige | Vom Nutzer beobachtet: `24,3 °C`, `45 %`, `ACC 380 34 984`, `MAG -316 273 -507`, `H0 A0 M0 #59`. Nicht von mir gemessen | Nutzermeldung |
| ABBRUCH | Nicht ausgelöst. 0 Zeilen `ABBRUCH`, 0 Zeilen `I2C1 stillgelegt` | Konsole |

**4. Nicht geprüft**

- **ABBRUCH-Pfad am Board:** Im unveränderten Abbild lässt sich kein Sensorfehler erzeugen. Slots, Stilllegung und 10-s-Zeile sind damit auf dem Ziel nicht belegt. Die Host-Tests (T18, T19, T23) decken nur die Logik ab.
- **Busverhalten (Leitungen):** Ohne Logikanalysator oder Oszilloskop nicht messbar. Die Behauptung „keine Busaktivität nach Abbruch“ bleibt ungeprüft.
- **LPS22HB-Slot bei 750 ms ohne Buszugriff:** Im Code umgesetzt (`run = NULL`), am Board nicht gemessen.
- **Stack-Watermark:** Nicht ermittelt. Das Abbild enthält keine Stack-Markierung. Die 8 192 B sind eine Reserve (2.35).
- **Watchdog:** Im Abbild aus (`EDGE_IWDG_ENABLE=OFF`). Kein Test.

**5. Zwischenfall: Kennwort in der Ausgabe**

Beim ersten Versuch des Flash-Laufs wurde das `sudo`-Kennwort als Zeile in das Remote-Skript geschrieben. Die Shell gab es in der Ausgabe aus. `sudo` las danach den Rest des Skripts als Kennwort und scheiterte (3 Fehlversuche). Es wurde nichts geflasht, das Board war unverändert. Der Fehler wurde beim zweiten Versuch behoben, indem das Kennwort als einzige stdin-Zeile an `sudo -S` ging. Das Kennwort gilt als offengelegt. Die Rotation erfolgt nach Abschluss des Projekts (Entscheidung des Nutzers).

**6. Aufräumen und Schutzregeln**

- Temp-Ordner `~/edgenode-p2hw` auf dem Pi gelöscht und geprüft (nicht vorhanden). Die Belege liegen neben dem Backup: `~/edgenode/backup/phase2-hw-run1-console.raw`, `phase2-hw-run1-flash.log`, `phase2-hw-run1-restore.log`.
- Kein Holder auf `ttyACM0` nach dem Lauf.
- Release-Abbild `736c657a…` (3 160 B) unverändert. Restore-Abbild `495b6cf9…` (1 048 576 B) unverändert.
- Kandidaten unverändert: `oled-B-Os.bin` 8 440 B (`1092494d…`), `oled-Os.bin` 14 880 B (`400e9213…`), `whoami-Os.bin` 3 696 B (`6d769c27…`).
- `<dienst-A>.service` (`<dienst-A>`, PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert. Kein Eingriff.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt.
- Kein weiterer Flash. Kein Git-Commit.

**7. Stand am Board**

Das Board läuft nach dem Restore wieder mit dem Ausgangsabbild (Sektor 0 `ec647d4c…`). Die Phase-2-Firmware ist nicht mehr auf dem Board.

### 2.38 Hardware-Testlauf des ABBRUCH-Pfads mit Restore (Stand 2026-12-15)

**Status: Testabbild geflasht, ABBRUCH-Pfad beobachtet, Restore verifiziert.** Freigabe ausschließlich für diesen Testlauf mit anschließendem Restore. Kein Git-Commit. Keine Änderung an den laufenden Diensten.

**1. Testabbild (nicht das Abbild aus 2.37)**

- Das Abbild aus 2.37 enthält keinen Sensorfehler, der einen ABBRUCH auslöst. Für den Test wurde deshalb eine Kopie im Temp-Ordner angepasst: In `phase2_slots.c` liefert der HTS221-Slot immer `rc=-1` und fragt den Sensor nicht mehr ab (simulierte Sensorstörung).
- Die Änderung existiert nur in der Temp-Kopie. Das Repository ist unverändert, es gab keinen Commit.
- Abbild: `phase2.bin`, 14 220 B, SHA-256 `2f67c3b9f3e0b484c3a83b78250ded064349091cad6131b213720a64e97ff946`, SP `0x20020000`, Reset `0x08000481`. Symbolprüfung ohne Treffer, keine Warnungen.
- Build-Flags: Release, `EDGE_IWDG_ENABLE=OFF`, `EDGE_IWDG_TEST_HANG_MS=0`. Der Watchdog war damit **aus**.

**2. Ablauf**

| Schritt | Ergebnis |
|---|---|
| Sektor 0 vor dem Flash | SHA-256-Anfang `ec647d4c…` (Ausgangszustand) |
| `tools/flash.sh` (`EDGE_FLASH_EXECUTE=1`) | Prüfungen OK, `Programming Finished`, `Verified OK`, Reset, rc 0 |
| Konsolenmitschnitt, 70 s nach dem Reset | 839 Byte, Auswertung unten |
| Sektor 0 nach dem Test | ersten 14 220 B: SHA-256-Anfang `2f67c3b9…` |
| `tools/restore-backup.sh` (`sector0`, `EDGE_RESTORE_EXECUTE=1`) | `wrote 16384 bytes`, `verified 16384 bytes`, rc 0 |
| Sektor 0 nach dem Restore | SHA-256-Anfang `ec647d4c…` |

**3. Beobachtung auf dem Ziel (Konsole)**

- Frame 1 und Frame 2: `HTS rc=1`, `LSM rc=0`, `LIS rc=0`.
- Frame 3: keine `F`-Zeile. Der dritte Fehler in Folge löste den ABBRUCH aus.
- Danach: `ABBRUCH E2 Sensoren: HTS (Sensoren gestoppt, kein Neustart)`, dann einmal `I2C1 stillgelegt (Abbruch)`.
- Die Abbruchzeile kam in 70 s siebenmal: sofort, danach alle 10 s. Das entspricht der Vorgabe.
- Kein automatischer Neustart. Die Zeilen liefen über den gesamten Mitschnitt weiter.

**4. Befunde**

- **Textfehler:** Die Abbruchzeile lautet `ABBRUCH ABBRUCH E2 …`. Das Präfix steht doppelt in `phase2_main.cpp` (`log_abort`). Der Code ist dadurch nicht falsch, aber die Ausgabe ist falsch. Die Korrektur ist für ein neues Abbild vorgesehen und nicht Teil dieses Laufs.
- **Pufferreste:** Am Anfang des Mitschnitts stehen Zeilen `F 59` bis `F 63` aus einem früheren Lauf, dazu ein Binärbyte und eine Zeile `MXChip -SETUP bits=…`. Die Zeilen stammen aus dem Puffer des ST-LINK-Ports und gehören nicht zu diesem Lauf (wie in 2.17).

**5. Nicht geprüft bzw. offen**

- **OLED:** Die Anzeige wurde nicht von mir beobachtet. Erwartet sind die Zeilen `ABBRUCH E2`, `HTS`, `Sensoren gestoppt`, `UART alle 10 s`. Eine Bestätigung durch den Nutzer steht aus.
- **Busverhalten nach dem Stopp:** Auf den Leitungen nicht gemessen (kein Logikanalysator). Die Stilllegung ist im Log bestätigt, ihre Wirkung auf den Bus nicht.
- **Watchdog:** Aus, also nicht geprüft. Die Fütterung in der Hauptschleife lief im Code, eine Wirkung auf das Board ist nicht belegt.
- **Stack-Watermark:** nicht gemessen.
- **Sensorstörung:** simuliert (Temp-Kopie), nicht durch eine echte Störung am Sensor.

**6. Aufräumen und Schutzregeln**

- Temp-Ordner auf dem Pi gelöscht und geprüft. Belege liegen neben dem Backup: `phase2-abbruch-testabbild-console.raw`, `-flash.log`, `-restore.log`.
- Keine Holder auf der Gerätedatei nach dem Lauf.
- Release-Abbild `736c657a…` (3 160 B), Restore-Abbild `495b6cf9…` (1 048 576 B) und die Kandidaten sind unverändert.
- `<dienst-A>` und `<dienst-B>` laufen unverändert. Kein Eingriff.
- Kein weiterer Flash. Kein Git-Commit. `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` gesperrt. `E-065` bis Projektende zurückgestellt. Die Kennwort-Rotation bleibt bis nach Projektende vorgemerkt.

### 2.39 Entscheidungsgrundlage und Checkliste für das dauerhafte Aufspielen von `phase2.bin` (Stand 2026-12-15)

**Status: Vorbereitung, nicht ausgeführt.** Kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, kein Eingriff in laufende Dienste. Das Board bleibt im Restore-Zustand (Sektor 0 `ec647d4c…`).

**1. Was „dauerhaft“ bedeutet**

- `phase2.bin` (14 720 B, SHA-256 `da460a82…`, Stand 2.37) bleibt auf dem Board. Danach folgt **kein Restore**. Das Release-Abbild `736c657a…` ist dann nicht mehr auf dem Board, bleibt aber als Datei erhalten.
- Das Aufspielen braucht eine **eigene, ausdrückliche Freigabe**. Die Freigaben aus 2.37 und 2.38 gelten dafür nicht.

**2. Prüfpunkte**

| Punkt | Stand | Offen | Bewertung |
|---|---|---|---|
| ABBRUCH-Pfad | Auf dem Board nur mit simuliertem HTS-Fehler geprüft (2.38, Testabbild 14 220 B). Das Abbild des Dauerbetriebs hat den Pfad nur per Code und Host-Test T23 belegt. | OLED-Bestätigung durch den Nutzer, Busverhalten nach dem Stopp, Textfehler `ABBRUCH ABBRUCH E2` | **teilweise erfüllt** |
| Sektor-0-Limit (Option A) | 14 720 B von 16 384 B, Rest **1 664 B** (ca. 10 %) | Jede Erweiterung über 1 664 B sprengt die Grenze | **erfüllt, Rand knapp** |
| RAM-Budget | bss 1 436 B + Stack-Reserve 8 192 B = 9 628 B. Das sind 8,2 % von 115,2 KB (117 965 B) und 7,8 % von 120 KB (122 880 B) | Stack-Watermark auf dem Board (S2) | **rechnerisch erfüllt** |
| Watchdog (IWDG) | Im Abbild **aus** (`EDGE_IWDG_ENABLE=OFF`), nie auf dem Board getestet | Entscheidung, ob er aktiv bleibt (siehe 7b) | **Entscheidung offen** |
| Versorgung über VBUS | Einzige 5-V-Einspeisung auf Blatt 1 ist VBUS (2.26 A). Pi-USB muss abgezogen sein, SWD-Header P2 frei | Strom und Temperatur nicht gemessen. 500 mA und 50 °C sind nicht belegt (2.26 C, D) | **offen** |
| Konsole ohne Pi-USB | Ohne USB gibt es keine UART-Ausgabe. Die Abbruchkriterien 1 bis 4 und 7 sind dann nicht beobachtbar (2.26 G) | Entscheidung, ob ein anderer Kanal nötig ist (7d) | **Entscheidung offen** |
| Textfehler `log_abort` | `ABBRUCH` steht doppelt. Die Korrektur braucht ein neues Abbild | Korrektur, Build, Host-Test, Hardwarelauf | **offen** |
| Rückweg ohne Restore | Kein Restore vorgesehen. Ein Fehler nach dem Flash lässt sich nur durch einen neuen Flash über den ST-LINK beheben | ST-LINK-Blockade (Halter-Prüfung `<dienst-A>`, 2.15) muss vorher geklärt sein | **kritisch, offen** |
| WLAN (`D7`) | nicht im Abbild, gesperrt | keine | **erfüllt** |
| Lizenzen (D8) | HTS221 (Variante B), LSM6DSL, LIS2MDL in `NOTICE.md` | Prüfung, dass die Hash-Tabelle zum Abbild passt | **erfüllt, vor dem Flash erneut prüfen** |

**3. Checkliste vor dem Flash (alles abhaken, sonst kein Flash)**

- [ ] Ausdrückliche Freigabe für das dauerhafte Aufspielen liegt vor, mit Abbild-SHA `da460a82…` (oder dem korrigierten Nachfolger).
- [ ] Entscheidung zum Textfehler `log_abort` getroffen. Bei Korrektur: neuer Build, Symbolprüfung, Host-Test und Release-Regression sind neu gelaufen.
- [ ] Entscheidung zum Watchdog getroffen und dokumentiert.
- [ ] Entscheidung zur Konsole getroffen (ohne UART oder mit eigenem Kanal).
- [ ] Standalone-Aufbau beschrieben: VBUS-Einspeisung, Pi-USB abgezogen, P2 frei, Messort für Strom und Temperatur.
- [ ] Strom- und Temperaturgrenzen aus 2.26 D und E sind an einem Messaufbau bestätigt. Ohne Messung kein Dauerbetrieb.
- [ ] ST-LINK-Blockade geklärt: Halter-Prüfung von `/dev/ttyACM0` und des ST-LINK ist ohne offene Frage. Ein Rückweg über den ST-LINK ist damit möglich.
- [ ] Sektor-0-Rücklese vor dem Flash gegen `ec647d4c…` vorgesehen.
- [ ] Verzicht auf den Restore ist schriftlich festgehalten (Nutzerentscheidung).
- [ ] Der Dienst `<dienst-A>` und `<dienst-B>` sind unverändert. Keine Eingriffe vorgesehen.

**4. Ablauf nach der Freigabe (nur mit Freigabe)**

1. Sektor-0-Rücklese (OpenOCD `dump_image`, 16 384 B). Erwartung `ec647d4c…`. Weicht der Befund ab, wird nicht geflasht.
2. Probelauf `tools/flash.sh` ohne `EDGE_FLASH_EXECUTE`. Alle Prüfungen müssen OK sein, kein Halter auf `ttyACM0` oder dem ST-LINK.
3. Schreiben mit `EDGE_FLASH_EXECUTE=1`. Erwartung: `Verified OK`, Reset.
4. Rücklese der ersten 14 720 B. SHA-256-Anfang muss `da460a82…` sein. Der Rest muss `0xFF` sein.
5. **Kein Restore.** Die Sektor-0-Rücklese dient nur der Kontrolle, nicht einer Rückführung.
6. Konsolenmitschnitt nur mit eigener Freigabe, und nur wenn ein UART-Weg gewählt ist (7d).

**5. Rückweg, wenn der Dauerbetrieb versagt**

- Die Abbruchkriterien aus 2.19 E gelten weiter. Die Reaktion ändert sich: Es gibt keinen Restore im Lauf. Ein Eingriff ist nur ein **neuer Flash über den ST-LINK**, mit eigener Freigabe und Abbild-SHA.
- Das Restore-Abbild `495b6cf9…` bleibt auf dem Pi. Es ist der Rückweg auf den Ausgangszustand, aber nur mit eigener Freigabe.
- Ohne freigegebenen ST-LINK-Zugang ist kein Rückweg möglich. Das ist der Grund für die Checkpunkte in Abschnitt 3.

**6. Schutzregeln**

- Kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, bis die Freigabe ausdrücklich erteilt ist.
- Keine temporären Scratch-Dateien auf dem Pi belassen.
- `<dienst-A>` und `<dienst-B>` werden weder angefasst, gestartet, gestoppt noch neu gestartet.
- Kandidaten, Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` bleiben unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` gesperrt. `E-065` bis Projektende zurückgestellt. Die Kennwort-Rotation ist bis nach Projektende vorgemerkt.

**7. Entscheidungen des Nutzers (vor einer Freigabe)**

- **a) Textfehler vor dem Dauerbetrieb korrigieren?** Empfehlung: ja. Das ist ein neues Abbild mit neuem Build, Symbolprüfung, Host-Test und einem erneuten Hardwarelauf mit Restore. Die Freigabe dafür ist getrennt zu erteilen.
- **b) Watchdog aus oder an?** Empfehlung: für den ersten Dauerbetrieb aus lassen. Ein gestarteter IWDG ist nicht abschaltbar. Aktivieren nur nach eigenem Hardwaretest mit Fütterung aus der Hauptschleife und einem Fehlerfall.
- **c) Strom und Temperatur vor dem Dauerbetrieb messen?** Empfehlung: ja. Ohne Messung ist die 500-mA-Grenze und die 50-°C-Grenze nicht belegt.
- **d) Konsole ohne Pi-USB?** Entweder akzeptiert der Nutzer, dass die UART-Kriterien im Dauerbetrieb nicht beobachtet werden, oder es braucht einen anderen Kanal (eigene Freigabe, neues Abbild).
- **e) Verzicht auf den Restore.** Der Nutzer bestätigt schriftlich, dass nach dem Flash kein Restore folgt. Der Rückweg bleibt der ST-LINK mit neuer Freigabe.

**Empfehlung:** Den Dauerflash **noch nicht** freigeben. Zuerst a) umsetzen, dann b) bis d) entscheiden, dann die Checkliste aus Abschnitt 3 abarbeiten.

### 2.40 Nachgelagerte WLAN-Stufe: Architektur, Sicherheitsrahmen und Gates (Konzept, Stand 2026-12-15)

**Status: Konzept. Nicht umgesetzt, nicht eingebunden, nicht geflasht.** `D7` (WLAN) bleibt in Phase 2 gesperrt. Diese Stufe beginnt erst nach Abschluss und dauerhafter Freigabe von Phase 2 und nach einer eigenen Freigabe für `D7`. Kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, kein Eingriff in laufende Dienste.

**A. Ziel der Stufe**

- Mess- und Statusdaten aus `app_logic` über WLAN abrufbar machen (Pull durch einen Client im Netz). Der Abruf ist eine Lesefunktion, keine Steuerung des Boards.
- Umfang: nur aggregierte Werte (Temperatur, Feuchte, ACC, MAG, Rahmenzähler, Abbruchstatus). Keine Rohdaten, keine Konfiguration über das Netz.
- MQTT bleibt nachgelagert (frühestens Phase 4, siehe 2.23 E). Diese Stufe ist ein Vorläufer, kein MQTT.

**B. Entkopplung der Schichten**

Die Schichten sind strikt getrennt. Jede Schicht kennt nur die Schnittstelle der nächsten.

| Schicht | Aufgabe | Darf | Darf nicht |
|---|---|---|---|
| Sensorschleife (`app_step`, Slots aus `phase2_slots`) | Messen, Plausibilität, Abbruchzähler | Werte in den Snapshot schreiben | Netz, Puffer, Warten auf andere Schichten |
| Snapshot (`app_snapshot_t`) | Festgeschriebene Kopie des letzten vollständigen Rahmens | Nur von der Sensorschleife am Rahmenende geschrieben, von anderen nur gelesen (Kopie per Wert) | Verweise auf interne Puffer des Sensorpfads |
| ABBRUCH-Pfad (`app_raise_abort`, `app_abort_bus_stop_due`) | Sensorausfall, Stilllegung des I²C1, UART-Zeile | Sein Zustand wird als Feld im Snapshot mitgegeben | Auf das Netz warten. Ein fehlender oder hängender Netzpfad darf den Abbruch nicht verzögern oder verhindern |
| Transportpfad (später) | Versand über WLAN, Antwort auf Abruf | Snapshot kopieren, Ringpuffer lesen | Sensorslots aufrufen, I²C1 anfassen, Abbruchzustand ändern |

**Regeln für die Übergabe:**
- Die Übergabe erfolgt **nur über Kopie am Rahmenende**. Kein Zeiger aus der Sensorschleife zeigt in den Transportpfad.
- Der Transportpfad läuft als **eigener Schritt** im Hauptschleifen-Aufruf mit festem Zeitbudget, nie innerhalb eines Sensorslots.
- Der Abbruchpfad bleibt vollständig lokal. UART-Zeile und OLED bleiben die Anzeige, auch wenn der Netzpfad ausgefallen ist.
- Puffer haben feste Größe und verwerfen den ältesten Eintrag (kein dynamischer Speicher, kein Blockieren).

**C. Leitplanken**

1. **RAM-Budget.** Heute: bss 1 436 B, Stack-Reserve 8 192 B, Summe 9 628 B (8,2 % von 115,2 KB). Der WLAN-Stack ist der große Posten. ADR-01 Kriterium 1 löst eine Revision aus, wenn ThreadX, NetX Duo und WICED zusammen über 64 KB ohne Audio und KWS liegen. Der WICED-Laufzeitpuffer ist nicht gemessen (S4). Die Messung entscheidet, nicht die Schätzung aus 2.3.
2. **Sektor-0-Budget.** Heute 14 720 B von 16 384 B, Rest 1 664 B. Jeder WLAN-Stack liegt weit darüber. Option A (nur Sektor 0 über `tools/flash.sh`) ist dann nicht mehr tragfähig. Das Schreibverfahren für größere Abbilder braucht eine eigene Freigabe und eine eigene Prüfung (Abschnitt 3 G5). Ohne sie gibt es keinen WLAN-Flash.
3. **Watchdog-Verträglichkeit.** Der IWDG ist nicht abschaltbar, sobald er läuft. Er darf nur aus der Hauptschleife gefüttert werden, nie aus dem Transportpfad oder einem Sensorslot. Ein WLAN-Aufruf kann Sekunden dauern (Assoziation, DHCP). Jeder Schritt muss daher **nicht blockierend** sein: Zustandsmaschine mit Zeitbudget pro Aufruf, kein Warten in einer Schleife. Bevor der IWDG aktiv ist, ist ein Hardwaretest mit Hängerfall nötig (siehe 2.32 B.4).
4. **Leistung.** Die WLAN-Datenblattwerte aus 2.25 D2 gelten nur für das Modul (Spitze bis 342 mA im Easylink-Modus, bei 3,3 V). Ein WLAN-Betrieb muss in der Strommessung aus 2.26 C mit aktivem Funk gemessen werden. Die 500-mA-Grenze gilt dann für den Funkbetrieb. Sie ist nicht übertragbar.
5. **`D7`-Gate.** Die Lizenz der WLAN-Binärdateien ist nicht geklärt (ADR-08 Regel 5). Ohne Klärung und ohne Einzelfreigabe nach ADR-08 wird nichts eingebunden.
6. **Kein Zugangsdaten-Klartext im Repo.** Zugangsdaten werden nicht im Quellcode oder in der Dokumentation abgelegt. Die Bereitstellung der Zugangsdaten am Gerät ist ein eigener Entwurf, der noch aussteht. `login.txt` bleibt vom Repo ausgeschlossen (`.gitignore`).
7. **Transportsicherheit.** Verschlüsselung und Authentifizierung des Abrufs sind nicht entschieden **[UNBEKANNT]**. Ohne Entscheidung wird kein Netzpfad freigegeben.
8. **`E-065` und Kennwort.** Die Kennwort-Rotation bleibt bis Projektende zurückgestellt. Der WLAN-Pfad ändert daran nichts.

**D. Gates für die WLAN-Stufe (in dieser Reihenfolge)**

| Gate | Inhalt | Nachweis | Freigabe |
|---|---|---|---|
| G-W0 | Phase 2 dauerhaft freigegeben, Checkliste 2.39 erfüllt | Protokoll des Dauerflash-Laufs | Nutzer, ausdrücklich |
| G-W1 | Lizenzklärung der WLAN-Binärdateien (`D7`) | Lizenztext, `NOTICE.md`-Eintrag | Nutzer (ADR-08) |
| G-W2 | RAM-Messung mit WLAN-Stack (S3/S4) | Map und Stack-Messung, Summe gegen 115,2 KB und 120 KB | Nutzer |
| G-W3 | Schreibverfahren für größere Abbilder | Prüfskript, Rücklese, Restore-Abbild für den Vollbereich (1 048 576 B) | Nutzer, je Aufruf |
| G-W4 | Strommessung mit aktivem Funk | Messprotokoll (2.26 C) | Nutzer |
| G-W5 | Watchdog-Test mit Hängerfall, Hauptschleifen-Fütterung | Protokoll mit Hängerfall | Nutzer |
| G-W6 | Transportsicherheit entschieden (7 oben) | Entscheidungsvermerk | Nutzer |
| G-W7 | Flash-Freigabe für das WLAN-Abbild, mit Restore-Pfad | Probelauf, Sektor-Rücklese, Freigabe je Aufruf | Nutzer, ausdrücklich |

Jeder Schritt ist eine eigene Freigabe. Eine Freigabe für G-W3 gilt nicht für G-W7.

**E. Schutzregeln (gelten für diese Stufe)**

- Kein Flash, kein ST-LINK- oder SWD-Zugriff, bis G-W7 freigegeben ist. Kein Git-Commit ohne ausdrückliche Anforderung.
- `D7` (WLAN) bleibt gesperrt, bis G-W1 bis G-W6 erfüllt sind.
- `<dienst-A>` und `<dienst-B>` werden nicht angefasst, gestartet, gestoppt oder neu gestartet.
- Kandidaten, Release-Abbild (`736c657a…`) und Restore-Abbild (`495b6cf9…`) bleiben unverändert.
- `LPS22HB`, `NAU88C10` und `STSAFE-A100` bleiben unberührt. `E-065` bleibt bis Projektende zurückgestellt. Die Kennwort-Rotation bleibt bis nach Projektende vorgemerkt.
- MQTT bleibt nachgelagert.

### 2.41 Korrektur des Textfehlers `ABBRUCH ABBRUCH` und Prüfbau (Stand 2026-12-15)

**Status: Quelltext korrigiert, Host-Tests und Prüfbau auf dem Pi grün. Nicht geflasht, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, kein Eingriff in laufende Dienste.** Das Board bleibt im Restore-Zustand (Sektor 0 `ec647d4c…`).

**A. Ursache und Korrektur**

- Ursache: `log_abort` in `firmware/app/phase2/phase2_main.cpp` schrieb das Präfix `ABBRUCH ` selbst. Die Zeile `l0` aus `app_fmt_abort_lines` (`app_logic.c`) beginnt aber bereits mit `ABBRUCH E<code>`. Die Ausgabe war daher `ABBRUCH ABBRUCH E2 …`.
- Korrektur: die doppelte Schreibung entfällt. `l0` wird einmal ausgegeben. Die Ausgabe lautet jetzt `ABBRUCH E2 Sensoren: <Liste> (Sensoren gestoppt, kein Neustart)`.
- Unverändert: das 10-s-Intervall der Abbruchzeile, die einmalige Anzeige auf dem OLED (Renderslot nach dem Abbruch), `i2c1_poll_disable()` nach dem Abbruch und der Verzicht auf Neustart. Die Änderung betrifft nur die Textausgabe in `log_abort`.
- Host-Tests wurden nicht geändert, weil sie `phase2_main.cpp` nicht abdecken (reines C in `app_logic`).

**B. Ergebnisse (Pi, temporärer Ordner, danach gelöscht)**

| Prüfung | Ergebnis |
|---|---|
| Host-Test `sh tests/host/build.sh` (ASan/UBSan `-O1`, `-O2`) | 116 bestanden, 0 fehlgeschlagen, beide Läufe |
| Ziel-Build `phase2.elf` / `phase2.bin` (`EDGE_PHASE2=ON`, Release, `EDGE_IWDG_ENABLE=OFF`) | rc 0, 0 Warnungen |
| Symbolprüfung (`check_phase2_symbols.sh`) | keine verbotenen Libc-Symbole |
| Größe `phase2.elf` | text 14 700 B, data 0, bss 1 436 B |
| `phase2.bin` | **14 700 B**, SHA-256 `db4d4e93…` |
| Release-Regression (`EDGE_PHASE2=OFF`) | rc 0, 0 Warnungen, `edgenode.bin` 3 160 B, SHA-256 **`736c657a…`** (identisch zur Referenz) |
| Temporärer Ordner auf dem Pi | nach dem Lauf vollständig gelöscht |

**C. Auswirkungen auf die Vorgaben**

- Das Abbild ist 20 B kleiner als das in 2.37 und 2.39 genannte Abbild (14 720 B, SHA `da460a82…`). Die Angaben dort sind für den damaligen Stand korrekt, gelten aber für dieses Abbild nicht mehr.
- Sektor-0-Rest: 16 384 − 14 700 = **1 684 B**.
- Für einen dauerhaften Flash gilt das **neue** Abbild `db4d4e93…`. Vor einer Freigabe ist der Hardware-Testlauf mit diesem Abbild zu wiederholen. Der Lauf aus 2.37 zählt nur für das alte Abbild, nicht für die Textkorrektur.
- Der Punkt „Textfehler `log_abort`“ aus 2.39 Abschnitt 2 ist damit im Quelltext erledigt. Die Checkliste 2.39 Abschnitt 3 (Punkt 2) gilt als erfüllt, sobald dieser Stand freigegeben wird.

**D. Offen (unverändert)**

- Die Ausgabe `ABBRUCH E2 …` auf dem Board ist mit dem neuen Abbild nicht beobachtet. Erst ein Hardwarelauf mit Restore zeigt die korrigierte Zeile.
- OLED-Bestätigung, Busverhalten, Watchdog und Stack-Watermark sind unverändert offen (siehe 2.38 Abschnitt 5).

**E. Schutzregeln (eingehalten)**

- Kein Flash, kein ST-LINK- oder SWD-Zugriff. Kein Git-Commit (die Änderung liegt im Arbeitsbaum).
- Kandidaten, Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert. Das Board bleibt im Zustand `ec647d4c…`.
- `<dienst-A>` und `<dienst-B>` nicht angefasst.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Die Kennwort-Rotation ist bis nach Projektende vorgemerkt.

### 2.42 Vorbereitung des Hardware-Testlaufs für `phase2.bin` (`db4d4e93…`) mit Restore (Stand 2026-12-15)

**Status: Vorbereitung, nicht ausgeführt.** Kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, kein Eingriff in laufende Dienste. Das Board bleibt im Restore-Zustand (Sektor 0 `ec647d4c…`).

**A. Abbild**

- Abbild: `phase2.bin`, 14 700 B, SHA-256 `db4d4e93…` (Prüfbau aus 2.41, Release-Flags, `EDGE_IWDG_ENABLE=OFF`, `EDGE_IWDG_TEST_HANG_MS=0`).
- Auf dem Pi liegt dieses Abbild nicht mehr (der temporäre Ordner aus 2.41 ist gelöscht). Vor dem Lauf wird es **neu gebaut** in einem Kandidatenordner (Vorschlag `~/edgenode-phase2-candidate/`). Der Neubau ist kein Flash.
- Pflicht vor dem Lauf: Die SHA-256 des Neubaus muss `db4d4e93…` sein. Weicht sie ab, wird nicht geflasht. Die Ursache wird dokumentiert.
- Vektorkopf (SP, Reset) des Neubaus auslesen und im Protokoll festhalten. Erwartung: SP im SRAM (`0x2002xxxx`), Reset in Thumb-Adresse im Flash.
- Warnungen 0, Symbolprüfung ohne Treffer (2.41).

**B. Ausgangszustand und Freigabebedingungen**

1. Sektor-0-Rücklese per OpenOCD `dump_image` (16 384 B aus `0x08000000`). Erwartung SHA-256 `ec647d4c…`. Weicht sie ab, wird nicht geflasht.
2. Halterprüfung: `/dev/ttyACM0` und der ST-LINK dürfen von keinem Prozess gehalten sein. `tools/flash.sh` meldet das im Probelauf. Ist die Prüfung ohne root nicht vollständig (2.15), gilt sie nicht als bestanden. Dann braucht es eine gesonderte Freigabe für den root-Aufruf.
3. Restore-Quelle `~/edgenode/backup/flash-0x08000000-1M.bin`: 1 048 576 B, SHA-256 `495b6cf9…` vor dem Lauf prüfen.

**C. Ablauf (nur mit Freigabe, Schritt für Schritt)**

1. Neubau des Kandidaten, SHA-Prüfung `db4d4e93…`, Vektorkopf protokollieren.
2. Sektor-0-Rücklese, Erwartung `ec647d4c…`.
3. Probelauf `tools/flash.sh` **ohne** `EDGE_FLASH_EXECUTE`. Erwartung: Größe 14 700 ≤ 16 384, SHA, Vektorkopf und Halterprüfung OK.
4. Konsolenmitschnitt auf `/dev/ttyACM0` (115 200 Bd, 8N1), **vor** dem Reset starten, ca. 90 s Aufnahme.
5. Schreiben mit `EDGE_FLASH_EXECUTE=1`. Erwartung: `Programming Finished`, `Verified OK`, Reset.
6. Rücklese der ersten 14 700 B. SHA-256-Anfang `db4d4e93…`. Der Rest bis 16 384 B ist `0xFF`.
7. Mitschnitt auswerten (Abschnitt D und F).
8. **Restore (Pflicht, auch bei Erfolg):** `tools/restore-backup.sh` im Modus `sector0` mit `EDGE_RESTORE_EXECUTE=1`. Quelle `495b6cf9…`, 16 384 B, Ausgabe `verified 16384 bytes`.
9. Rücklese Sektor 0. Erwartung SHA-256 `ec647d4c…`. Abweichung ist ein Fehlschlag, der dokumentiert und nicht still übergangen wird.
10. Belege neben dem Backup ablegen. Pi-Ordner entfernen, Halter- und Dienstprüfung dokumentieren.

**D. Erwartete Ausgabe im Normalbetrieb**

- Start: `PHASE2 start (EDGE_PHASE2, app_step, 3-s-Rahmen, I2C1 100 kHz)`, `reset flags=0x…`, `IWDG aus (EDGE_IWDG_ENABLE=0)`, `SETUP bits=0x00000000`.
- Frames: `F n HTS rc=0 LSM rc=0 LIS rc=0` in einem Abstand von ca. 3 s. Der Zähler `n` ist lückenlos.
- LPS22HB-Slot bei 750 ms: kein Buszugriff, keine UART-Zeile. Das ist nur über den Code belegt, nicht über den Bus gemessen.
- OLED (Sichtprüfung durch den Nutzer): vier Zeilen (Temperatur/Feuchte, ACC, MAG, Status `H0 A0 M0 #n`), Aktualisierung bei jedem Rahmen.
- Keine `ABBRUCH`-Zeile, kein Neustart (keine zweite Startzeile, `reset flags` ändert sich nicht).

**E. Prüfung der korrigierten ABBRUCH-Zeile**

- Mit dem Normalabbild wird der ABBRUCH nicht ausgelöst, weil kein Sensorfehler vorliegt. Die korrigierte Zeile ist damit auf dem Board **nur** mit einer Testkopie prüfbar, wie in 2.38: der HTS-Slot liefert `rc=-1`.
- Die Testkopie ist ein **anderes Abbild** (eigener Build, eigene SHA-256, eigene Freigabe). Sie wird nur dann in diesem Lauf geprüft, wenn der Nutzer Teil B ausdrücklich einschließt. Sonst bleibt die Prüfung offen.
- Erwartete Zeilen im Teil B: genau eine Zeile `ABBRUCH E2 Sensoren: HTS (Sensoren gestoppt, kein Neustart)`, danach einmal `I2C1 stillgelegt (Abbruch)`, danach alle 10 s dieselbe ABBRUCH-Zeile.
- Akzeptanz: **kein** `ABBRUCH ABBRUCH` in der Ausgabe.

**F. Akzeptanzkriterien (Lauf bestanden, wenn alle erfüllt sind)**

1. Sektor 0 vor dem Lauf `ec647d4c…`.
2. Probelauf ohne Fehler, Halterprüfung ohne Befund.
3. `Verified OK`, Rücklese `db4d4e93…` (14 700 B), Rest `0xFF`.
4. Startzeilen wie in D, `SETUP bits=0x00000000`.
5. Frames lückenlos, alle drei `rc=0`, Abstand ca. 3 s (Zeitstempel fehlen im UART-Protokoll, daher **[PLAUSIBEL]**).
6. Keine ABBRUCH-Zeile, kein Neustart (Teil A).
7. OLED durch den Nutzer bestätigt (vier Zeilen).
8. Restore verifiziert, Sektor 0 `ec647d4c…`.
9. Keine Halter auf `ttyACM0` oder dem ST-LINK nach dem Lauf. Temp-Ordner entfernt.
10. Teil B (falls eingeschlossen): kein Doppelpräfix, `I2C1 stillgelegt` genau einmal, 10-s-Intervall eingehalten.

**Abbruchkriterien während des Laufs** (sinngemäß aus 2.19 E): `SETUP bits` ungleich 0; `rc=1` bei HTS, LSM oder LIS in drei Rahmen in Folge; keine `F`-Zeile über 4 s; keine UART-Ausgabe über 10 s; OLED zeigt nicht die vier Zeilen. Bei jedem Abbruchkriterium: sofort Schritt 8 (Restore).

**G. Freigabetext (Vorlage, abgrenzbar)**

> Freigabe ausschließlich für **einen** kontrollierten Hardware-Testlauf von `phase2.bin`, 14 700 B, SHA-256 `db4d4e93…`, aus dem Kandidatenordner nach Neubau-Prüfung. Ablauf: Sektor-0-Rücklese (Erwartung `ec647d4c…`), Probelauf und Schreiben über `tools/flash.sh` mit `EDGE_FLASH_EXECUTE=1` (einmal), Konsolenmitschnitt über `/dev/ttyACM0` (115 200 Bd, ca. 90 s, vor dem Reset), Sichtprüfung des OLED durch den Nutzer, danach **zwingend** Restore über `tools/restore-backup.sh` (Modus `sector0`, `EDGE_RESTORE_EXECUTE=1`, Quelle `495b6cf9…`) und Rücklese (Erwartung `ec647d4c…`). Nicht Teil dieser Freigabe: ABBRUCH-Testkopie (Teil B, nur wenn ausdrücklich eingeschlossen), Dauerbetrieb, Git-Commit, `sudo` (nur gesondert), Eingriffe in `<dienst-A>` oder `<dienst-B>`, ST-LINK außerhalb dieses Ablaufs.

**H. Offen vor einer Freigabe**

- Neubau-Prüfung erledigt: Der Kandidat wurde im temporären Ordner auf dem Pi neu gebaut. Größe 14 700 B, SHA-256 `db4d4e93…` identisch reproduziert, 0 Warnungen, `printf`, `malloc`, `_malloc_r`, `_write`, `_sbrk` im ELF ohne Treffer. Der Ordner wurde danach gelöscht. Der Kandidat liegt nicht auf dem Pi (Schritt C.1 ist damit bei einem späteren Lauf zu wiederholen).
- Entscheidung des Nutzers: Teil B (ABBRUCH-Testkopie) einschließen oder in einen eigenen Lauf verschieben.
- Falls die Halterprüfung root braucht: gesonderte Freigabe.
- Der Nutzer muss das OLED während des Laufs beobachten.

**I. Schutzregeln (eingehalten)**

- Kein Flash, kein ST-LINK- oder SWD-Zugriff. Kein Git-Commit. Keine Scratch-Ordner auf dem Pi.
- `<dienst-A>` und `<dienst-B>` nicht angefasst, gestartet, gestoppt oder neu gestartet.
- Kandidaten, Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.43 Teil A: Vorstufe vor dem Flash, Flash ausstehend (Stand 2026-12-15)

**Status: Vorstufe abgeschlossen. Flash nicht ausgeführt.** Die Freigabe für Teil A (2.42) umfasst keinen `sudo`-Aufruf. `tools/flash.sh` und `tools/restore-backup.sh` verlangen root (`require_root`, `check_holders`). Deshalb wurde nicht geschrieben.

**A. Ergebnisse der Vorstufe (Pi)**

| Prüfung | Ergebnis |
|---|---|
| Neubau `phase2.bin` (`EDGE_PHASE2=ON`, `EDGE_IWDG_ENABLE=OFF`) | rc 0, 0 Warnungen |
| Größe | 14 700 B |
| SHA-256 (Hash-Gate) | `db4d4e938c5e3c981197353a3e337124eb4a3a2ba5ff1a52ab8f7973750e38ba`, identisch |
| Symbolprüfung | keine verbotenen Libc-Symbole |
| Sektor-0-Rücklese vor dem Flash (OpenOCD, 16 384 B) | SHA-256-Anfang `ec647d4c…`, identisch zum Ausgangszustand |
| Kandidat | `~/edgenode-phase2-candidate/phase2-db4d4e93.bin`, SHA-256 geprüft |
| Temporärer Build-Ordner | gelöscht |

**B. Was fehlt**

- **Freigabe für `sudo`:** Der Probelauf und das Schreiben über `tools/flash.sh` laufen nur als root. Eine ausdrückliche Freigabe für genau diesen Aufruf fehlt.
- Ohne diese Freigabe wurde weder der Probelauf noch der Schreibvorgang gestartet. Das Board ist unverändert.

**C. Stand und Schutzregeln**

- Kein Flash, kein Restore nötig (nichts geschrieben). Kein Git-Commit.
- `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert. Nicht angefasst.
- Release-Abbild `736c657a…`, Restore-Abbild `495b6cf9…` (1 048 576 B, Prüfsumme unverändert) und die Kandidaten unberührt.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

**D. Nächster Schritt (nach ausdrücklicher sudo-Freigabe)**

1. Probelauf: `sudo tools/flash.sh <kandidat> db4d4e93…` ohne `EDGE_FLASH_EXECUTE`.
2. Konsolenmitschnitt vor dem Reset, Schreiben mit `EDGE_FLASH_EXECUTE=1`, Rücklese, Auswertung.
3. Pflicht-Restore über `sudo EDGE_RESTORE_EXECUTE=1 tools/restore-backup.sh` (Modus `sector0`) und Rücklese gegen `ec647d4c…`.

### 2.44 Teil A: Hardware-Testlauf `phase2.bin` (`db4d4e93…`) mit Restore (Stand 2026-12-15)

**Status: durchgeführt. Flash, Normalbetrieb und Restore abgeschlossen. Sektor 0 wieder auf `ec647d4c…`.** Freigabe: 2.42 (Teil A), sudo-Freigabe für genau diesen Ablauf. Kein Teil-B-Lauf (keine ABBRUCH-Testkopie), kein Git-Commit, kein Eingriff in `<dienst-A>` (PID <PID-A>) oder `<dienst-B>` (PID <PID-B>).

**A. Ablauf und Ergebnisse**

| Schritt | Ergebnis |
|---|---|
| Hash-Gate: Neubau `phase2.bin` | 14 700 B, SHA-256 `db4d4e93…` identisch, 0 Warnungen, keine verbotenen Libc-Symbole |
| Sektor-0-Rücklese vor dem Flash | `ec647d4c…` (Ausgangszustand) |
| Probelauf `tools/flash.sh` ohne Schreibfreigabe | SP `0x20020000`, Reset `0x08000481`, Backup-Prüfsumme `495b6cf9…` OK, kein Halter auf ttyACM / ST-LINK, Schreiben nicht ausgeführt |
| Schreiben `tools/flash.sh` mit `EDGE_FLASH_EXECUTE=1` | Programming Finished, **Verified OK**, Reset |
| Konsolenmitschnitt (115 200 Bd, 8N1, ca. 95 s, Reset per OpenOCD nach Start der Aufnahme) | Startzeile `PHASE2 start …`, `reset flags=0x14000000`, `IWDG aus`, `SETUP bits=0x00000000` |
| Rahmen | **32 Frames**, Nummern lückenlos 1 bis 32, alle `HTS rc=0 LSM rc=0 LIS rc=0`. Ca. 3 s je Rahmen aus der Laufzeit (ca. 95 s / 32), Zeitstempel fehlen **[PLAUSIBEL]** |
| ABBRUCH nach dem Start | **0** Zeilen. Kein Neustart (eine Startzeile) |
| Rücklese nach dem Flash | ersten 14 700 B SHA-256 `db4d4e93…`, Rest bis 16 384 B vollständig `0xFF` |
| Restore `tools/restore-backup.sh` (Modus `sector0`, `EDGE_RESTORE_EXECUTE=1`) | Quelle `495b6cf9…` geprüft, `wrote` und `verified 16384 bytes`, `reset run` |
| Rücklese Sektor 0 nach dem Restore | SHA-256 **`ec647d4c…`**, identisch mit Restore-Abbild |

**B. Befunde aus dem Mitschnitt**

- Vor der Startzeile stehen zwei Zeilen `ABBRUCH ABBRUCH E2 Sensoren: HTS (…)` und Restreste aus dem Lauf von 2.38. Sie stammen aus dem Puffer des USB-Ports, nicht aus diesem Lauf. Sie sind mit dem Lauf nicht verknüpft. Der Textfehler ist im neuen Abbild nicht mehr vorhanden, dafür steht die korrigierte Zeile bei einem späteren ABBRUCH-Lauf an.
- Die Frames aus dem Puffer (`F 59` bis `F 63` aus 2.38) stehen ebenfalls davor. Die gezählten Frames nach der Startzeile sind alle aus diesem Lauf.

**C. Nicht geprüft oder offen**

- **OLED-Sichtprüfung:** durch den Nutzer bestätigt (während des Laufs beobachtet). Erwartet waren vier Zeilen (T/H, ACC, MAG, `H0 A0 M0 #n`) mit Aktualisierung pro Rahmen. Ich habe die Anzeige nicht selbst gesehen.
- Busverhalten (LPS22HB-Slot ohne Buszugriff, Taktflanken) nicht gemessen.
- Watchdog aus, nicht geprüft.
- Zeitstempel fehlen, der 3-s-Takt ist nur aus der Gesamtlaufzeit geschätzt.
- Die korrigierte ABBRUCH-Zeile ist auf dem Board **nicht** beobachtet (Teil B, nicht freigegeben).

**D. Belege auf dem Pi**

- `~/edgenode/backup/phase2-db4d4e93-run-console.raw` (Konsolenmitschnitt, 1 479 B).
- `~/edgenode/backup/phase2-db4d4e93-post-sector0.bin` (Rücklese nach dem Flash, 16 384 B).
- Lokale Protokolldatei des Flashlaufs liegt im Scratchpad, nicht im Repo.

**E. Pi-Stand und Schutzregeln**

- Kandidat `~/edgenode-phase2-candidate/phase2-db4d4e93.bin` bleibt als Kandidat liegen. Der temporäre Build-Ordner ist gelöscht.
- Release-Abbild `736c657a…` (3 160 B) und Restore-Abbild `495b6cf9…` (1 048 576 B) unverändert.
- `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert.
- Kein weiterer Flash nach dem Restore. Kein ST-LINK- oder SWD-Zugriff außerhalb von Probelauf, Flash, Rücklese und Restore. Kein Git-Commit.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.45 Teil B: Testkopie für die ABBRUCH-Prüfung, Vorstufe (Stand 2026-12-15)

**Status: Testkopie gebaut und Sektor 0 vor dem Flash geprüft. Flash ausstehend.** Die Freigabe für Teil B umfasst keinen `sudo`-Aufruf. Die Tools `tools/flash.sh` und `tools/restore-backup.sh` brauchen root. Ohne ausdrückliche sudo-Freigabe für Teil B wurde nicht geschrieben.

**A. Vorstufe auf dem Pi**

| Prüfung | Ergebnis |
|---|---|
| Basis | aktueller Stand (Commit `a93ce99`, ABBRUCH-Textkorrektur) |
| Eingriff | nur in der Temp-Kopie: `run_hts` liefert `rc = -1` (simulierte HTS-Störung), HTS221 wird nicht mehr abgefragt |
| Build | `EDGE_PHASE2=ON`, Release, `EDGE_IWDG_ENABLE=OFF`, 0 Warnungen |
| Größe | 14 200 B |
| SHA-256 | `f3c3561ab29294452ff018f75c72ff8e2ec616d211bf6fe91e1580db8fd32175` (eigene SHA, nicht das Normalabbild `db4d4e93…`) |
| Kandidat | `~/edgenode-phase2-candidate/phase2-testabbruch-f3c3561a.bin` |
| Sektor 0 vor dem Flash (OpenOCD) | SHA-256-Anfang `ec647d4c…`, Ausgangszustand bestätigt |
| Temporärer Build-Ordner | gelöscht |

**B. Repo**

- Die Testkopie ist nicht im Repo. Der Commit `a93ce99` enthält sie nicht.

**C. Ergebnis**

- Probelauf, Flash, Konsolenmitschnitt und Restore sind in Abschnitt 2.46 dokumentiert.

**D. Schutzregeln**

- Kein Flash, kein ST-LINK- oder SWD-Zugriff außer der Sektor-0-Rücklese. Kein Git-Commit der Testkopie.
- `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert.
- Release-Abbild `736c657a…`, Restore-Abbild `495b6cf9…` und die Kandidaten unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.46 Teil B: Hardware-Testlauf ABBRUCH mit Testkopie und Restore (Stand 2026-12-15)

**Status: durchgeführt. Flash der Testkopie, ABBRUCH-Auslösung beobachtet, Restore verifiziert. Sektor 0 wieder `ec647d4c…`.** Freigabe: Teil B (2.45) mit sudo-Freigabe für genau diesen Ablauf. Kein Git-Commit, kein Eingriff in die Dienste.

**A. Ablauf**

| Schritt | Ergebnis |
|---|---|
| Testkopie | 14 200 B, SHA-256 `f3c3561a…`, HTS-Slot `rc = -1` (simuliert) |
| Sektor 0 vor dem Flash | `ec647d4c…` |
| Probelauf `tools/flash.sh` (ohne Schreibfreigabe) | SP `0x20020000`, Reset `0x08000481`, Backup `495b6cf9…` OK, kein Halter |
| Schreiben `tools/flash.sh` (`EDGE_FLASH_EXECUTE=1`) | Programming Finished, **Verified OK**, Reset |
| Konsolenmitschnitt (ca. 92 s, Reset per OpenOCD nach Start der Aufnahme) | siehe B |
| Restore `tools/restore-backup.sh` (`sector0`, `EDGE_RESTORE_EXECUTE=1`) | `wrote 16384 bytes`, `verified 16384 bytes` |
| Rücklese Sektor 0 nach dem Restore | SHA-256 **`ec647d4c…`**, identisch zum Restore-Abbild |

**B. Befunde aus dem Mitschnitt (nach der Startzeile)**

- Startzeile `PHASE2 start`, `reset flags=0x14000000`, `IWDG aus`, `SETUP bits=0x00000000`.
- Frames 1 und 2: `HTS rc=1 LSM rc=0 LIS rc=0`. Frame 3 fehlt: nach dem dritten Fehler in Folge wird der ABBRUCH ausgelöst.
- **Korrigierte ABBRUCH-Zeile:** `ABBRUCH E2 Sensoren: HTS (Sensoren gestoppt, kein Neustart)`. **Kein** doppeltes Präfix (Prüfung: 0 Treffer für `ABBRUCH ABBRUCH`).
- `I2C1 stillgelegt (Abbruch)` genau einmal.
- Danach 9 ABBRUCH-Zeilen in ca. 92 s: eine sofort, danach im 10-s-Takt. Kein Neustart, keine zweite Startzeile.

**C. Nicht geprüft oder offen**

- **OLED: bestätigt.** Der Nutzer hat die Anzeige während des Teil-B-Laufs beobachtet und bestätigt: `ABBRUCH E2`, `HTS`, `Sensoren gestoppt`, `10-s`-Takt. Ich habe das Display nicht selbst gesehen.
- Busverhalten nach dem Stopp (I²C1-Leitungen) nicht gemessen.
- Watchdog aus, nicht geprüft.
- Zeitstempel fehlen. Das 10-s-Intervall ist aus den Zeilenabständen geschätzt, nicht gemessen **[PLAUSIBEL]**.
- Die Sensorstörung ist simuliert (Testkopie), nicht durch einen echten Sensorfehler.

**D. Belege und Pi-Stand**

- Konsolenmitschnitt: `~/edgenode/backup/phase2-testabbruch-run-console.raw` (1 130 B).
- Testkopie bleibt als Kandidat: `~/edgenode-phase2-candidate/phase2-testabbruch-f3c3561a.bin`.
- Temporärer Build-Ordner gelöscht.
- Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert.
- `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>) laufen unverändert. Nicht angefasst.

**E. Schutzregeln (eingehalten)**

- Kein weiterer Flash nach dem Restore. Kein dauerhafter Flash ohne eigene Freigabe. Kein ST-LINK- oder SWD-Zugriff außerhalb von Probelauf, Flash, Rücklese und Restore. Kein Git-Commit.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.47 Entscheidungsübersicht und Abarbeitungs-Checkliste für den dauerhaften Flash (Stand 2026-12-15)

**Status: Entscheidungsvorlage. Nichts ist beschlossen, nichts ist geflasht.** Grundlage sind 2.39 bis 2.46. Der dauerhafte Flash von `phase2.bin` (14 700 B, SHA-256 `db4d4e93…`) **ohne** anschließenden Restore braucht eine ausdrückliche, eigene Freigabe. Die Freigaben aus 2.42, 2.44 und 2.46 gelten dafür nicht.

**A. Entscheidungen**

| # | Entscheidung | Aktueller Status | Vorteile | Nachteile / Risiko | Beschlussvorlage |
|---|---|---|---|---|---|
| 1 | Korrigierte ABBRUCH-Zeile | Im Feld belegt (2.46): `ABBRUCH E2 …` genau einmal, kein Doppelpräfix, `I2C1 stillgelegt` einmal, 10-s-Takt. OLED-Bestätigung für 2.46 **liegt vor** (Nutzer, während des Laufs) | Text stimmt, Verhalten ist beobachtet | Nur mit simulierter Störung geprüft. Busverhalten nicht gemessen | **Beschluss:** Abbruchzeile gilt als geprüft, die OLED-Bestätigung zu 2.46 liegt vor (erfüllt) |
| 2 | Watchdog `EDGE_IWDG_ENABLE` | Im Abbild **aus** (`OFF`). Nie auf dem Board getestet | Kein Reset-Schleifen-Risiko, kein unbemerkter Neustart | Ein Hänger bleibt liegen, bis jemand eingreift. Keine automatische Erholung | **Beschluss:** Watchdog aus für den ersten Dauerbetrieb. Risiko schriftlich festhalten. Aktivierung nur nach eigenem Hängertest (2.32 B.4) |
| 3 | Standalone über VBUS ohne Pi-USB und ohne P2 | Einzige 5-V-Einspeisung ist VBUS (2.26 A). Strom und Temperatur **nicht gemessen**. 500 mA und 50 °C sind nicht belegt | Kein Pi im Aufbau, kein Debugger am Board | VBUS hat keine erkennbare Schutzschaltung. Rückspeisung, wenn Pi-USB angeschlossen bleibt | **Beschluss:** Dauerbetrieb erst nach Messung (siehe 4). Pi-USB abziehen, P2 frei lassen |
| 4 | Strom- und Temperaturmessung | **Offen**: Messplan in 2.26 C/D steht, keine Messung | Belegt die Grenzen 500 mA und 50 °C | Ohne Messung gibt es keine Grundlage für den Dauerbetrieb | **Beschluss:** Messung vor dem Dauerbetrieb durchführen. Protokoll mit Messgerät, Ort und Dauer |
| 5 | Beobachtbarkeit ohne Pi-USB | Ohne USB keine UART-Ausgabe. Abbruchkriterien 1 bis 4 und 7 nicht beobachtbar (2.26 G) | Keine Abhängigkeit vom Pi | Ein Ausfall wird nur über das OLED sichtbar | **Beschluss (Wahl):** (a) akzeptieren, Beobachtung über OLED und Messung. Oder (b) zweiter Kanal mit eigener Freigabe und neuem Abbild |
| 6 | Rückweg ohne Restore | Kein Restore vorgesehen. Rückweg ist nur ein neuer Flash über ST-LINK mit eigener Freigabe. Restore-Abbild `495b6cf9…` liegt auf dem Pi | Kein Zeitdruck im Restore-Ablauf | Abhängig von Pi, sudo und ST-LINK. Ohne diese Wege kein Rückweg | **Beschluss:** Verzicht auf den Restore schriftlich bestätigen. Rückweg bleibt der Flash mit neuer Freigabe |

**B. Weitere Prüfpunkte (nicht eigenständig entscheidungsbedürftig)**

- **Sektor 0:** 14 700 B von 16 384 B, Rest 1 684 B. Jede Änderung am Abbild braucht eine neue Prüfung und Freigabe.
- **RAM:** bss 1 436 B, Stack-Reserve 8 192 B, Summe 9 628 B (8,2 % von 115,2 KB). Die Stack-Watermark ist nicht gemessen.
- **Lizenzen (D8):** HTS221 (Variante B), LSM6DSL, LIS2MDL in `NOTICE.md`. Vor dem Flash erneut prüfen, dass die Hash-Tabelle zum Abbild passt.
- **WLAN (`D7`):** nicht im Abbild, gesperrt.
- **Textfehler `ABBRUCH ABBRUCH`:** behoben (Commit `a93ce99`).

**C. Abarbeitungs-Checkliste (alles erledigt, bevor geflasht wird)**

- [ ] Beschluss zu Punkt 1 (OLED-Bestätigung zu 2.46 liegt vor: **erfüllt**, Beschluss selbst offen).
- [ ] Beschluss zu Punkt 2 (Watchdog aus, Risiko schriftlich).
- [ ] Messung zu Punkt 4 durchgeführt, Protokoll mit Grenzen 500 mA und 50 °C abgelegt.
- [ ] Standalone-Aufbau nach Punkt 3 beschrieben und umgesetzt (Pi-USB ab, P2 frei).
- [ ] Beschluss zu Punkt 5 (Beobachtbarkeit gewählt).
- [ ] Beschluss zu Punkt 6 (Verzicht auf Restore schriftlich).
- [ ] Hash-Gate: Neubau `phase2.bin`, SHA-256 `db4d4e93…`, 14 700 B.
- [ ] Sektor-0-Rücklese vor dem Flash, Erwartung `ec647d4c…`.
- [ ] Probelauf `tools/flash.sh` ohne Schreibfreigabe, kein Halter.
- [ ] Ausdrückliche Freigabe für den dauerhaften Flash, mit Verweis auf 2.47. Diese Freigabe ist eigenständig.

**D. Freigabetext (Vorlage, nicht erteilt)**

> Freigabe ausschließlich für den **dauerhaften** Flash von `phase2.bin`, 14 700 B, SHA-256 `db4d4e93…`, auf Sektor 0. **Kein** Restore im Anschluss. Voraussetzung: Checkliste 2.47 C ist vollständig abgehakt. Ablauf: Sektor-0-Rücklese (Erwartung `ec647d4c…`), Probelauf und Schreiben über `tools/flash.sh` mit `EDGE_FLASH_EXECUTE=1` (einmal), Rücklese der ersten 14 700 B. Nicht Teil dieser Freigabe: Restore, weitere Flashvorgänge, Teil-B-Testkopie, Git-Commit, Eingriffe in `<dienst-A>` oder `<dienst-B>`, Änderungen an `D7`.

**E. Empfehlung**

Den dauerhaften Flash **noch nicht** freigeben. Vor dem Beschluss offen sind: die Strom- und Temperaturmessung im Standalone-Aufbau und die Beschlüsse zu Watchdog, Beobachtbarkeit und Rückweg. Die Punkte 1 und 2 sind mit den vorliegenden Befunden entscheidbar. Die Punkte 3 bis 5 brauchen eine Messung oder eine Entscheidung des Nutzers.

**F. Schutzregeln (eingehalten)**

- Kein Flash, kein ST-LINK- oder SWD-Zugriff in diesem Abschnitt. Kein Git-Commit. Keine Scratch-Ordner auf dem Pi.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Kandidaten, Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.48 Festlegungen für den dauerhaften Flash: Messung, Beobachtbarkeit, Watchdog (Stand 2026-12-15)

**Status: Festlegungen des Nutzers übernommen. Watchdog-Abbild gebaut und geprüft. Nichts geflasht, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, kein Eingriff in die Dienste.**

**A. Festlegungen des Nutzers**

1. **Strom und Temperatur: nicht gemessen.** Es ist keine Messung vorgesehen und keine Messtechnik verfügbar. Die Grenzen aus 2.26 (500 mA, 50 °C) bleiben **unbelegt**. Der Dauerbetrieb läuft ohne Nachweis dieser Grenzen. Das Risiko ist im Beschluss ausdrücklich festzuhalten.
2. **Beobachtbarkeit: OLED akzeptiert.** Im Standalone-Betrieb ohne USB-Verbindung zum Pi entfallen diese Ausgaben im Feld: die vollständigen Rahmenzeilen mit `rc`-Werten, die ausgeschriebene ABBRUCH-Zeile auf der UART und die Start- und Reset-Zeilen. Sichtbar bleibt, was das OLED zeigt. Das ist die Abbruchanzeige aus 2.46 (`ABBRUCH E2`, `HTS`, `Sensoren gestoppt`, `UART alle 10 s`), vom Nutzer bestätigt.
3. **Watchdog: aktivieren.** Ziel ist ein Abbild mit `EDGE_IWDG_ENABLE=ON`. Der IWDG ist nach dem Start nicht abschaltbar.

**B. Watchdog-Abbild (neu gebaut, nicht geflasht)**

| Merkmal | Wert |
|---|---|
| Build | `EDGE_PHASE2=ON`, Release, `EDGE_IWDG_ENABLE=ON`, `EDGE_IWDG_TEST_HANG_MS=0` (kein Hängertest) |
| Größe | 14 836 B (bisher 14 700 B, +136 B) |
| SHA-256 | `5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4` |
| Vektorkopf | SP `0x20020000`, Reset `0x08000481` |
| Warnungen | 0 |
| Symbolprüfung | keine verbotenen Libc-Symbole (`printf`, `malloc`, `_malloc_r`, `_write`, `_sbrk`: je 0) |
| Sektor 0 | 16 384 B, Rest **1 548 B** (bisher 1 684 B) |
| Kandidat | `~/edgenode-phase2-candidate/phase2-iwdg2000-5b1c0705.bin` |
| Temporärer Build-Ordner | gelöscht |

**C. Watchdog-Verhalten im Code**

- Timeout: `board::watchdog_start(2000u)` in `phase2_main.cpp`, Start vor der Sensorinitialisierung.
- Fütterung: `board::watchdog_kick()` in **jedem** Durchlauf der Hauptschleife, auch im ABBRUCH-Zustand. Nie in einem Sensorslot.
- Die Rahmenperiode von 3 s spielt für den Watchdog keine Rolle, weil nicht pro Rahmen gefüttert wird.
- Ein Hänger im Sensorpfad (Slot kehrt nicht zurück) stoppt die Fütterung und löst nach etwa 2 s einen Reset aus. Der Start danach läuft normal weiter, mit neuem Startlauf und Reset-Flag im Feld.

**D. Offene Punkte für den Watchdog-Abbild**

1. **Maximale Schleifenlaufzeit nicht gemessen.** Der Abstand zwischen zwei Fütterungen ist die Dauer des längsten einzelnen `app_step()`-Aufrufs. Das ist der OLED-Render (1 024 Datenbytes bei 100 kHz, Abschätzung ca. 0,1 s, ungemessen) oder ein Sensorzugriff mit begrenzten Wartezeiten. Die Reserve bis 2 000 ms ist damit rechnerisch, nicht belegt **[PLAUSIBEL]**.
2. **Kein Hängertest** für das Abbild. Der Testmodus `EDGE_IWDG_TEST_HANG_MS` ist im Phase-2-Pfad nicht vorgesehen. Ein Test braucht ein eigenes Testabbild mit eigener SHA-256 und eigener Freigabe.
3. **Reset-Schleife als Risiko.** Wenn ein Hänger bei jedem Start wieder auftritt, startet das Board im 2-s-Takt neu. Ohne UART ist das nur am OLED-Flackern erkennbar. Der ABBRUCH-Pfad fängt Sensorausfälle ab, bevor der Watchdog greift. Der Watchdog greift nur bei Hängern, die der Abbruch nicht abfängt.

**E. Gegenüberstellung der Varianten**

| Variante | Abbild | Vorteil | Nachteil |
|---|---|---|---|
| Watchdog aus | `db4d4e93…` (14 700 B) | kein Reset-Risiko, bekannter Stand | Hänger bleibt liegen, unbemerkt |
| Watchdog an | `5b1c0705…` (14 836 B) | automatische Erholung bei Hängern | Reset-Schleife möglich, Maximalzeit ungemessen, ohne Hängertest |

**F. Vor einem dauerhaften Flash des Watchdog-Abbilds (Vorschlag)**

- [ ] Messung der maximalen Schleifenlaufzeit am Board mit Zeitstempeln (eigenes Testabbild, eigene Freigabe).
- [ ] Hängertest am Board mit dem Testabbild, Reset-Verhalten dokumentiert.
- [ ] Beschluss, dass die Strom-/Temperaturgrenzen unbelegt bleiben (A.1).
- [ ] Ausdrückliche Freigabe für den dauerhaften Flash des Abbilds `5b1c0705…`, ohne Restore.

**G. Schutzregeln (eingehalten)**

- Kein Flash, kein ST-LINK- oder SWD-Zugriff. Kein Git-Commit, kein Push. Keine Scratch-Ordner auf dem Pi.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Kandidaten, Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.49 Stand für den dauerhaften Betrieb ohne Restore: Freigabepunkt und Ablauf (Stand 2026-12-15)

**Status: vorbereitet, nicht ausgeführt.** Nichts geflasht. Kein ST-LINK- oder SWD-Zugriff. Kein Git-Commit. Der Flash braucht eine eigene, ausdrückliche Freigabe, die ausdrücklich „ohne Restore“ sagt.

**A. Festgehalten**

- **OLED-Bestätigung (Teil B):** Die Anzeige `ABBRUCH E2`, `HTS`, `Sensoren gestoppt`, `10-s`-Takt wurde beobachtet und bestätigt (Nutzer, siehe 2.46 C).
- **Strom und Temperatur:** nicht gemessen, ohne Messtechnik. Die Grenzen 500 mA und 50 °C aus 2.26 sind unbelegt (siehe 2.48 A.1).
- **Beobachtbarkeit:** Im Standalone-Betrieb ohne UART ist die OLED-Anzeige die einzige Ausgabe. Die vollständigen Rahmenzeilen, die ausgeschriebene ABBRUCH-Zeile auf der UART und die Start- und Reset-Zeilen sind im Feld nicht sichtbar. Das ist akzeptiert (2.48 A.2).
- **Kein Restore:** Nach dem dauerhaften Flash folgt kein Restore. Das Restore-Abbild `495b6cf9…` bleibt auf dem Pi liegen, ist aber nicht der Rückweg. Ein späteres Neuflashen erfolgt bei Bedarf über ST-LINK mit eigener Freigabe.

**B. Abbild für den dauerhaften Betrieb (Watchdog an)**

| Merkmal | Wert |
|---|---|
| Datei | `~/edgenode-phase2-candidate/phase2-iwdg2000-5b1c0705.bin` |
| Größe | 14 836 B, Sektor 0 Rest 1 548 B |
| SHA-256 | `5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4` |
| Vektorkopf | SP `0x20020000`, Reset `0x08000481` |
| Build | `EDGE_PHASE2=ON`, Release, `EDGE_IWDG_ENABLE=ON`, `EDGE_IWDG_TEST_HANG_MS=0` |
| Neubau-Prüfung | Neubau auf dem Pi identisch (SHA und Größe), 0 Warnungen, keine verbotenen Libc-Symbole |
| Host-Tests | 116 bestanden, 0 fehlgeschlagen (ASan/UBSan und `-O2`) |
| Release-Regression | `edgenode.bin` 3 160 B, `736c657a…`, unverändert |

**Hinweis zur Fütterung und Timeout:** Die Fütterung läuft in der Hauptschleife, bei **jedem** Durchlauf, auch im ABBRUCH-Zustand (`phase2_main.cpp`). Der Timeout ist 2 000 ms. Die 3-s-Rahmenperiode hat keinen Einfluss darauf, weil nicht pro Rahmen gefüttert wird. Die maximale Dauer eines einzelnen Schleifendurchlaufs ist **nicht gemessen** (2.48 D.1).

**C. Voraussetzungen, die vor der Freigabe festzulegen sind**

Diese Punkte sind offen. Der Nutzer entscheidet, ob er sie vor dem Flash erledigen oder das Risiko ausdrücklich annimmt.

1. **Laufzeitmessung** der Hauptschleife mit Zeitstempeln am Board (eigenes Testabbild, eigene Freigabe). Ohne sie ist der 2-s-Timeout nicht belegt.
2. **Hängertest** mit einem Testabbild, das Fütterung absichtlich anhält. Ohne ihn ist das Reset-Verhalten (Neustart und Neustart-Schleife) nicht belegt.
3. **Risikoannahme**, dass Strom und Temperatur nicht gemessen wurden (A).

**D. Schritt für den dauerhaften Flash (nach ausdrücklicher Freigabe, ohne Restore)**

1. Sektor-0-Rücklese per OpenOCD (`dump_image`, 16 384 B). Erwartung SHA-256 der ersten 16 384 B: `ec647d4c…`. Abweichung: nicht flashen.
2. Hash-Gate: Die Datei `~/edgenode-phase2-candidate/phase2-iwdg2000-5b1c0705.bin` muss 14 836 B groß sein und SHA-256 `5b1c0705…` haben. Abweichung: nicht flashen.
3. Probelauf `tools/flash.sh` mit `sudo` (Kennwort als einzige Eingabezeile, `sudo -S -p ''`) **ohne** `EDGE_FLASH_EXECUTE`. Erwartung: alle Prüfungen OK, kein Halter auf dem Konsolenport oder dem ST-LINK.
4. Schreiben: `sudo env EDGE_FLASH_EXECUTE=1 tools/flash.sh <Kandidat> 5b1c0705e00b0d6e4b0c816f47251611dacb4dc2a9670280e8423de5371661b4`. Erwartung: `Programming Finished`, `Verified OK`, Reset.
5. Rücklese der ersten 14 836 B per OpenOCD. SHA-256 muss `5b1c0705…` sein. Der Rest bis 16 384 B muss `0xFF` sein (1 548 B).
6. **Kein Restore.** Die Rücklese ist nur Kontrolle, keine Rückführung.
7. Sichtprüfung durch den Nutzer am OLED nach dem Reset. Erwartung: Anzeige der vier Zeilen im 3-s-Takt, kein Dauer-Flackern (Neustart-Schleife).
8. Temp-Ordner auf dem Pi prüfen und entfernen, Belege neben dem Backup ablegen.

**E. Rückweg, wenn der Dauerbetrieb versagt**

- Ein Neuflash über ST-LINK mit eigener Freigabe und eigenem Hash-Gate. Das Restore-Abbild wird dabei nicht automatisch wiederverwendet.
- Ohne freigegebenen Zugang zum ST-LINK und ohne sudo gibt es keinen Rückweg vom Pi aus.

**F. Freigabetext (Vorlage, nicht erteilt)**

> Freigabe ausschließlich für den **dauerhaften** Flash von `phase2.bin` mit Watchdog, 14 836 B, SHA-256 `5b1c0705…`, auf Sektor 0. **Kein** Restore im Anschluss. Voraussetzung: C.1 bis C.3 sind erledigt oder vom Nutzer ausdrücklich als Risiko angenommen. Ablauf nach D.1 bis D.8. Nicht Teil dieser Freigabe: Restore, weitere Flashvorgänge, Testabbilder, Git-Commit, Push, Eingriffe in `<dienst-A>` oder `<dienst-B>`, Änderungen an `D7`.

**G. Schutzregeln (eingehalten)**

- Kein Flash, kein ST-LINK- oder SWD-Zugriff, kein Git-Commit, kein Push.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert. Kandidaten unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.50 Dauerhafter Flash von `phase2.bin` mit Watchdog, ohne Restore (Stand 2026-12-15)

**Status: durchgeführt. Das Board läuft seitdem dauerhaft mit dem Watchdog-Abbild `5b1c0705…`. Kein Restore.** Freigabe gemäß 2.49, mit Akzeptanz des Watchdog-Risikos ohne vorherige Laufzeitmessung und ohne Hängertest. Kein Git-Commit, kein Push, kein Eingriff in die Dienste.

**A. Ablauf**

| Schritt | Ergebnis |
|---|---|
| Sektor-0-Rücklese vor dem Flash | SHA-256 `ec647d4c…` (Ausgangszustand bestätigt) |
| Neubau im temporären Ordner (`EDGE_PHASE2=ON`, `EDGE_IWDG_ENABLE=ON`, `EDGE_IWDG_TEST_HANG_MS=0`) | 0 Warnungen |
| Hash-Gate | 14 836 B, SHA-256 `5b1c0705…`, identisch |
| Probelauf `tools/flash.sh` ohne Schreibfreigabe | Vektorkopf SP `0x20020000`, Reset `0x08000481`, Backup `495b6cf9…` OK, kein Halter |
| Schreiben `tools/flash.sh` mit `EDGE_FLASH_EXECUTE=1` | `Programming Finished`, **`Verified OK`**, Reset |
| Rücklese nach dem Flash (16 384 B) | erste 14 836 B SHA-256 `5b1c0705…`, Rest 1 548 B vollständig `0xFF` |
| Restore | **nicht durchgeführt** (gemäß Freigabe) |
| Temporärer Ordner auf dem Pi | gelöscht |

**B. Nicht durchgeführt (nicht Teil der Freigabe)**

- Konsolenmitschnitt nach dem Reset. Die Freigabe nennt keinen UART-Lauf, deshalb ist der Startablauf (`IWDG start status=…`, `SETUP bits=…`, Rahmenzeilen) nicht protokolliert.
- Laufzeitmessung der Hauptschleife und Hängertest (2.48 D, 2.49 C). Beide bleiben offen.
- Messung von Strom und Temperatur (2.48 A.1). Nicht gemessen, ohne Messtechnik.

**C. Betriebsprüfung**

- Die OLED-Prüfung nach dem Reset (vier Zeilen, 3-s-Takt, kein Dauer-Flackern) ist **dem Nutzer zu überlassen**. Ich habe sie nicht beobachtet.
- Hinweis: Ohne UART ist ein Neustart-Schleifen-Verhalten nur am OLED sichtbar (2.48 D.3).

**D. Zustand nach dem Flash**

- **Das Board ist nicht mehr im Restore-Zustand.** Die Angaben „Board bleibt im Restore-Zustand `ec647d4c…`“ aus den früheren Abschnitten gelten ab diesem Lauf nicht mehr.
- Auf dem Board läuft `phase2.bin` mit IWDG, Timeout 2 000 ms, Fütterung in der Hauptschleife, auch im ABBRUCH-Zustand.
- Das Restore-Abbild `495b6cf9…` (1 048 576 B) bleibt auf dem Pi unverändert. Es ist kein Rückweg.
- Der Rückweg ist ein neuer Flash über ST-LINK mit eigener Freigabe.

**E. Offene Punkte (Risiko, vom Nutzer akzeptiert)**

1. Hauptschleifen-Laufzeit nicht gemessen. Der 2-s-Timeout ist damit nicht belegt (2.48 D.1).
2. Hängertest nicht durchgeführt. Das Reset-Verhalten bei einem Hänger ist nicht belegt, eine Neustart-Schleife ist möglich (2.48 D.3).
3. Strom und Temperatur nicht gemessen. Die Grenzen 500 mA und 50 °C sind unbelegt (2.48 A.1).
4. Sichtprüfung des OLED nach dem Reset: ausstehend beim Nutzer.

**F. Pi-Stand und Schutzregeln**

- Kandidaten bleiben unverändert: `phase2-db4d4e93.bin`, `phase2-iwdg2000-5b1c0705.bin`, `phase2-testabbruch-f3c3561a.bin` in `~/edgenode-phase2-candidate/`.
- Temporärer Ordner `~/edgenode-permflash` gelöscht.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) laufen unverändert und wurden nicht angefasst.
- Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert.
- Kein Git-Commit, kein Push. `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.51 WLAN (`D7`): Ausgangslage, Blocker, Konzept für die Freischaltung (Stand 2026-12-15)

**Status: Konzept und Vorbereitung. Nicht umgesetzt, nichts gebaut, nichts geflasht.** `D7` bleibt gesperrt. Es gibt keinen Netzcode im Phase-2-Abbild. Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff, kein Commit, kein Eingriff in die Dienste.

**A. Zugangsdaten**

- Die WLAN-Zugangsdatei liegt lokal im Projektroot, als PDF. Sie ist per `.gitignore` (Regel `*.pdf`) vom Commit ausgeschlossen. Die Prüfung mit `git check-ignore` bestätigt das.
- Den Inhalt habe ich nicht gelesen und keine Werte in die Sitzung übernommen. Für dieses Konzept sind die Werte nicht nötig.
- Weder Zugangsdaten noch SSID, Kennwort oder Schlüssel stehen in diesem Abschnitt oder in einer anderen Git-Datei.

**B. Ausgangslage im Repo**

- Das Phase-2-Abbild enthält kein WLAN. In `firmware/cmake/phase2.cmake` sind nur die Sensor-, Anzeige- und Plattformquellen gelistet.
- Die WLAN-Abhängigkeiten in `docs/abhaengigkeiten.md` sind für eine Übernahme nicht freigegeben:
  - WICED SDK (WLAN-Treiber): keine LICENSE-Datei, „nur mit Herstellerlizenz“.
  - WLAN-Firmware (Binär, 213 732 B): kein Lizenzhinweis, „nicht übernehmen ohne Einzelfreigabe (ADR-08, Regel 5)“.
  - Vorkompilierte WICED-Bibliothek (492 828 B): keine Lizenzdatei, ebenfalls nur mit Einzelfreigabe.
- `D7` ist in `docs/adr/gate-entscheidungen.md` als Notiz geführt. Es ist keine Gate-Bedingung für Phase 2, solange der WLAN-Pfad nicht freigegeben ist.

**C. Blocker vor jeder Freischaltung**

| # | Blocker | Stand | Wirkung |
|---|---|---|---|
| 1 | Lizenz der WLAN-Binärdateien (ADR-08 Regel 5, G-W1) | offen | Ohne Klärung und Einzelfreigabe wird nichts eingebunden, auch nicht zum Messen |
| 2 | Sektor-0-Grenze | 16 384 B, Abbild 14 836 B, Rest 1 548 B | Die WLAN-Firmware allein (213 732 B) passt nicht. Es braucht das Vollflash-Verfahren mit eigener Prüfung (G-W3) |
| 3 | RAM mit WLAN-Stack | nicht gemessen (G-W2) | ADR-01 Kriterium 1 (64 KB) ist ungeprüft |
| 4 | Watchdog 2 000 ms | aktiv im Abbild `5b1c0705…` | WLAN-Assoziation und DHCP dauern oft Sekunden. Ein blockierender Aufruf in der Hauptschleife führt zum Reset und zur Neustart-Schleife |
| 5 | Strom mit aktivem Funk | nicht gemessen, keine Messtechnik (2.48 A.1) | Das Modul kann nach Datenblatt Spitzen bis 342 mA bei 3,3 V ziehen (Easylink, 2.25 D2). Im Standalone-Betrieb über VBUS ist das unbelegt |
| 6 | Transportsicherheit | nicht entschieden (G-W6) | Ohne Entscheidung kein Netzpfad |

**D. Technischer Plan für die Freischaltung (nach Freigabe der Blocker)**

1. **Schalter:** `EDGE_WLAN_ENABLE`, Standard `OFF`. Die WLAN-Quellen liegen in einer eigenen CMake-Datei, die nur bei `ON` eingebunden wird. Das Phase-2-Abbild bleibt bei `OFF` unverändert.
2. **Nicht blockierend:** Der WLAN-Pfad ist eine Zustandsmaschine mit den Zuständen `AUS`, `INIT`, `VERBINDEN`, `VERBUNDEN`, `WARTEN`. Jeder `app_step()`-Aufruf macht höchstens einen kurzen Schritt. Es gibt keine Warteschleife und keinen Aufruf, der länger als ein kleines Budget braucht. Das Zeitbudget pro Schritt ist festzulegen und zu messen (Vorschlag: deutlich unter 2 000 ms, Wert offen).
3. **Watchdog:** Gefüttert wird nur in der Hauptschleife (wie im Abbild `5b1c0705…`). Der WLAN-Pfad darf nicht selbst füttern, damit ein hängender Netzaufruf den Reset auslöst und nicht überdeckt wird.
4. **Abbruchverhalten:** Ein WLAN-Ausfall ändert nichts am Sensorpfad und am ABBRUCH-Pfad. Die OLED-Anzeige zeigt nur den Zustand (eine Zeile), die Sensorzeilen bleiben unverändert. Wiederverbindung mit steigendem Abstand (Backoff), keine Dauerschleife.
5. **Anzeige:** Eine zusätzliche Zeile für `WLAN` im OLED-Layout. Das Layout hat heute vier Zeilen (2.44 D). Die Zeile braucht eine Entscheidung, weil der Platz begrenzt ist.
6. **Datenweitergabe:** Nur aggregierte Werte nach 2.40 B (Snapshot, kein Zugriff auf Sensorslots). Die Netzschnittstelle selbst ist nicht Teil dieses Abschnitts. MQTT bleibt nachgelagert.

**E. Zugangsdaten sauber halten**

- **Nie im Repo:** keine Werte im Quellcode, in Dokumentation, Commit-Nachrichten, Logs oder OLED-Ausgaben. Logs melden nur „WLAN verbunden“ oder „WLAN nicht verbunden“.
- **Nie im Build:** Die Werte werden nicht in das Build-Skript oder die CMake-Konfiguration geschrieben.
- **Externe Ablage:** Die Quelle bleibt außerhalb der Versionsverwaltung. Auf dem Pi liegt sie als Datei mit Rechten `600` in einem Ordner außerhalb jedes Repos.
- **Gerätespeicher:** Die Werte kommen über eine lokale Konfigurationsschnittstelle in einen eigenen Flash-Sektor, nicht in das Abbild. Das braucht das Vollflash-Verfahren (C.2) und eine Entscheidung (siehe F.2).
- **Abbilder sind Geheimnisse:** Ein Abbild mit eingebetteten Werten gilt als Geheimnis. Es verlässt den Pi nicht und wird nicht veröffentlicht.

**F. Nächste Schritte vor einem Test- oder Flash-Lauf**

1. **Lizenzklärung WLAN (G-W1):** Entscheidung des Nutzers, Einzelfreigabe nach ADR-08 Regel 5.
2. **Provisionierung der Zugangsdaten:** Entscheidung zwischen (a) Konfiguration über eine lokale Schnittstelle in einen eigenen Flash-Sektor, und (b) Einbettung zu Testzwecken im Testabbild. Empfehlung: (a) für den Betrieb, (b) nur für einen Laborlauf mit Abbildern, die als Geheimnis behandelt werden.
3. **Speichermessung WLAN (G-W2):** Nur nach Schritt 1, weil das Verlinken der WLAN-Bibliothek die Binärdateien benutzt.
4. **Strommessung mit aktivem Funk (G-W4):** Widerspricht der Festlegung „keine Messtechnik“ aus 2.48. Der Nutzer muss das neu entscheiden, sonst bleibt der Standalone-Betrieb mit WLAN unbelegt.
5. **Watchdog-Hängertest (G-W5)** mit dem WLAN-Zustandsautomaten.
6. **Transportsicherheit (G-W6):** Entscheidung über Verschlüsselung und Authentifizierung.
7. **Flash (G-W7):** Eigene Freigabe je Aufruf. Vollflash mit Rücklese und ohne Restore nur nach ausdrücklicher Freigabe.

**G. Schutzregeln (eingehalten)**

- Keine Zugangsdaten, Kennwörter, internen IPs, Hostnamen, Benutzernamen, Dienstnamen oder PIDs in diesem Abschnitt.
- Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff. Kein Commit, kein Push.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…`, Restore-Abbild `495b6cf9…` und Kandidaten unverändert. Board bleibt bei `5b1c0705…`.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.52 Strommessung mit Funk und Provisionierung der Zugangsdaten: Festlegungen (Stand 2026-12-15)

**Status: Festlegungen des Nutzers dokumentiert. Nichts gemessen, nichts gebaut, nichts geflasht.** `D7` bleibt gesperrt.

**A. Strommessung mit aktivem Funk: nicht gemessen**

- Die Messung wird als **„nicht gemessen / ohne Messaufbau“** geführt. Grund laut Nutzer: fehlende Messtechnik und fehlende Verfügbarkeit einer Fachperson für den Aufbau.
- Bezugswert ist ausschließlich das Datenblatt des Moduls (EMW3166, Tabelle 8, 3,3-V-Seite, Easylink-Modus): **Spitze 342,20 mA**. Das ist eine Herstellerangabe und keine Messung am Board (2.25 D2, 2.26 C).
- Folgen, die bestehen bleiben:
  - Der Standalone-Betrieb über VBUS mit aktivem WLAN hat keinen belegten Strombedarf. Die 500-mA-Grenze aus 2.25 kann für den Funkbetrieb nicht geprüft werden.
  - Die Messpunkte G-W4 (2.51 F.4) sind damit **nicht erledigt**.
  - Die Wirkung des Funks auf die Erwärmung des Boards ist ebenfalls unbelegt.
- Eine Freischaltung von `D7` mit Funk im Standalone-Betrieb braucht eine **ausdrückliche Risikoentscheidung des Nutzers** ohne Messwert.

**B. Grundsatz zur Provisionierung der Zugangsdaten**

- Die Zugangsdaten aus der WLAN-Zugangsdatei (ausgeschlossen vom Repo, siehe 2.51 A) landen **niemals** in Git, in Quelltexten, in Build-Skripten, in CMake-Konfigurationen, in Commit-Nachrichten oder in Dokumentation.
- Sie landen auch **nicht im Build-Artefakt**. Ein Abbild mit eingebetteten Werten wäre ein Geheimnis, das auf dem Pi und in Kandidatenordnern liegt und bei jedem Flash mitwandert. Deshalb wird das ausgeschlossen.
- Stattdessen werden sie **über eine lokale Schnittstelle auf dem Gerät** bereitgestellt: einmal eingegeben, dauerhaft im Gerätespeicher in einem eigenen Sektor abgelegt (außerhalb des Abbilds, Sektor 0 bleibt frei von Zugangsdaten).
- Gilt auch für Laborläufe. Ein Testabbild mit eingebetteten Werten ist ausgeschlossen.
- Logs und Anzeige geben keine Werte aus, nur Status (verbunden oder nicht verbunden).

**C. Offen (Entscheidungen des Nutzers)**

1. **Schnittstelle der Provisionierung:** Die lokale Schnittstelle ist noch nicht gewählt. Ein UART-Befehl braucht einen Konsolenweg, der im Standalone-Betrieb fehlt (2.48 A.2). Tasten sind laut 2.14 nicht geklärt (Taste A, PB0 gegen PA4). Eine Wahl ist nötig, bevor Code entsteht.
2. **Speicherort im Flash:** Ein eigener Sektor außerhalb von Sektor 0. Das braucht das Schreibverfahren für mehr als 16 384 B (G-W3) und eine eigene Freigabe.
3. **Löschverhalten:** Wie und wann die Werte gelöscht oder ersetzt werden, ist nicht entschieden.

**D. Konsequenz für den Ablauf**

- Der Funkpfad bleibt gesperrt, bis (1) die Schnittstelle gewählt, (2) der Speicherort entschieden und (3) die Strom-Risikoentscheidung aus A getroffen ist.
- Bis dahin enthält kein Abbild und kein Repo-Stand Zugangsdaten.

**E. Schutzregeln (eingehalten)**

- Keine Zugangsdaten, Kennwörter, SSIDs, internen IPs, Hostnamen, Benutzernamen, Dienstnamen oder PIDs in diesem Abschnitt.
- Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff. Kein Commit, kein Push.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…`, Restore-Abbild `495b6cf9…` und Kandidaten unverändert. Board bleibt bei `5b1c0705…`.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.53 WLAN-Zustandsautomat `wifi_step()` und Schalter `EDGE_WLAN_ENABLE` (Stand 2026-12-15)

**Status: Code und Host-Tests fertig, Prüfbau auf dem Pi grün. Nicht geflasht, nicht committet, nicht gepusht. `D7` bleibt gesperrt.** Kein WLAN-Treiber im Repo.

**A. ADR-08-Ergebnis zur WLAN-Firmware und WICED**

| Komponente | Prüfergebnis | Bewertung nach ADR-08 |
|---|---|---|
| WLAN-Firmware (Binär, 213 732 B, `43362A2_bin.c`) | kein Lizenzhinweis im Blob | Regel 5: nicht übernehmen ohne Einzelfreigabe |
| WICED SDK (WLAN-Treiber, `lib/wiced_sdk/inc/`) | keine LICENSE-Datei | nur mit Herstellerlizenz |
| Vorkompilierte WICED-Bibliothek (492 828 B) | keine Lizenzdatei | Regel 5: nicht übernehmen ohne Einzelfreigabe |

- **Ergebnis:** Die Lizenz ist nicht geklärt. Die Binärdateien sind **nicht** im Repo, nicht im Build und nicht in den Testdateien.
- **Voraussetzungen für eine Einzelfreigabe (offen):** Herstellerlizenz oder schriftliche Freigabe für die Firmware und die Bibliothek, Herkunft und Prüfsumme der Dateien, Entscheidung des Nutzers nach ADR-08 Regel 5. Ohne diese Punkte gibt es keinen WLAN-Port.

**B. Umgesetzt (ohne Herstellercode)**

- `firmware/app/phase2/wifi_step.h` und `wifi_step.c`: reines C99, ohne Plattform- oder Herstellerabhängigkeit.
- Abstrakter Port `wifi_port_t` mit fünf Funktionen: `init`, `join_start`, `join_poll`, `is_up`, `leave`. Alle Funktionen kehren sofort zurück.
- Zustände: `DISABLED`, `NO_CRED`, `NO_PORT`, `INIT`, `START`, `JOINING`, `CONNECTED`, `BACKOFF`.
- Backoff nach einem Fehlschlag: 1 s, dann 2, 4, 8, 16, 32, 60 s (Deckel). Nach einem Erfolg wird er zurückgesetzt.
- Timeout für den Verbindungsaufbau: 15 s. Danach `leave()` und Backoff.
- Verbindungsverlust: Backoff, kein Neustart.
- Zeit kommt von außen (`now_ms`). Der Automat hat keine Schleife und keine Wartefunktion.

**C. Zugangsdaten**

- `wifi_set_credentials(ssid, psk)` nimmt die Werte zur Laufzeit an. Es gibt keine Standardwerte im Code. Länge: SSID 1 bis 32, Passphrase 8 bis 63 Zeichen.
- Der Automat gibt keine Werte aus und schreibt sie nicht ins Log.
- Die Provisionierung über eine lokale Schnittstelle ist nicht implementiert (2.52 C.1 offen).

**D. Schalter `EDGE_WLAN_ENABLE`**

- Standard `OFF` in `firmware/CMakeLists.txt`.
- `ON` bricht die Konfiguration mit einer Meldung ab: kein WLAN-Port freigegeben (ADR-08 Regel 5). Damit kann kein unvollständiges WLAN-Abbild entstehen.
- Die Quelle `wifi_step.c` ist **nicht** in `phase2.cmake` eingetragen. Das Phase-2-Abbild ist damit unverändert.

**E. Prüfungen (Pi, temporärer Ordner, danach gelöscht)**

| Prüfung | Ergebnis |
|---|---|
| Host-Tests `app_logic` (ASan/UBSan `-O1`, `-O2`) | 116 bestanden, 0 fehlgeschlagen, beide Läufe |
| Host-Tests `wifi_step` (ASan/UBSan `-O1`, `-O2`) | 91 bestanden, 0 fehlgeschlagen, beide Läufe |
| `wifi_step.c` für ARM Cortex-M4 (`-std=c99 -pedantic -Wall -Wextra -Werror`) | rc 0 |
| `EDGE_WLAN_ENABLE=ON` | Konfiguration bricht ab (wie vorgesehen) |
| Phase-2-Abbild, IWDG ON, WLAN OFF | 14 836 B, SHA-256 `5b1c0705…`, 0 Warnungen, unverändert |
| Release (`EDGE_PHASE2=OFF`) | `edgenode.bin` SHA-256 `736c657a…`, unverändert |

**F. Verbleibende Schritte (nicht Teil dieses Abschnitts)**

- ADR-08 Regel 5: Einzelfreigabe der WLAN-Firmware und der WICED-Bibliothek.
- Port-Implementierung auf dem Ziel: erst nach der Freigabe.
- Provisionierung der Zugangsdaten über eine gewählte lokale Schnittstelle (2.52 C.1).
- Einbindung des Automaten in die Hauptschleife und OLED-Zeile: erst zusammen mit dem Port. Bis dahin ist die Hauptschleife unverändert.
- Messung des Laufzeitbudgets und Hängertest (2.48 D, 2.51 F.5).

**G. Schutzregeln (eingehalten)**

- Keine Zugangsdaten, WLAN-Firmware oder WICED-Quellen im Repo oder in der Dokumentation.
- Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff. Kein Commit, kein Push.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…`, Restore-Abbild `495b6cf9…` und dauerhafter Stand `5b1c0705…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.54 Lizenzeinordnung: MIT-Wrapper des DevKits gegenüber proprietärer WICED-/Funk-Firmware (Stand 2026-12-15)

**Status: Recherche und Einordnung dokumentiert. Keine Binärdatei übernommen, keine Rechtsberatung. Die Entscheidung liegt beim Nutzer (ADR-08 Regel 5).** `D7` bleibt gesperrt.

**A. Lizenzlage im Repo (Quelle: `docs/abhaengigkeiten.md`)**

- NetX Duo: MIT [BEWIESEN].
- CMSIS Core: Apache-2.0 [BEWIESEN].
- eclipse-threadx/iot-devkit: MIT, nur aus den GitHub-Metadaten [PLAUSIBEL].
- WICED-SDK-Header (`lib/wiced_sdk/inc/`), WLAN-Firmware-Blob (`43362A2_bin.c`) und vorkompilierte Bibliothek (`libwiced_sdk_bin.a`): **keine Lizenzdatei** [BEWIESEN]. Ein Lizenzhinweis im Blob selbst fehlt ebenfalls [BEWIESEN].

**B. Externe Recherche (Websuche, Standardmodus, 2026-12-15)**

- Kein Lizenztext, der EMW3166 oder BCM43362 direkt nennt, wurde gefunden [UNBEKANNT].
- Die MXCHIP-Portierung des WICED-SDK nennt EMW3162, EMW3165 und EMW3166 und verweist für das SDK auf den Herstellerdownload. Die SDK-Dateien stammen demnach vom Chiphersteller, nicht von MXCHIP [PLAUSIBEL].
- Eine Lizenzdatenbank führt das „Broadcom WICED Development Kit License Agreement“ als proprietär. Der Volltext wurde nicht ausgewertet [PLAUSIBEL].
- Die Broadcom-Firmware-Lizenz aus den Linux-Firmware-Paketen (brcmfmac) erlaubt die Weitergabe unverändert und nur für Broadcom-Chips. Ob sie für die BCM43362-Datei im Repo gilt, ist offen [UNBEKANNT].
- Forumsbeiträge stellen den Lizenzstatus von WICED infrage. Das ist kein verbindlicher Befund [UNBEKANNT].

**C. Einordnung**

1. Der MIT-Teil des DevKits ist nur der Wrapper. Seine Lizenz gilt nicht für die Herstellerdateien, die er einbindet [BEWIESEN, aus A].
2. Firmware und vorkompilierte WICED-Bibliothek fallen unter ADR-08 Regel 5. Ihre Lizenzlage ist nicht geklärt.
3. **Bestätigung der Trennung über `wifi_port_t` und `wifi_step()`:** Der Automat in `wifi_step.c` enthält keinen Herstellercode und keine Herstellerdatei. Er wird ohne Herstellerdateien gebaut und getestet (91 Host-Prüfungen, Abschnitt 2.53 E). Ein späterer Port mit Herstellercode wäre eine eigene Datei, die separat freigegeben werden muss. Die Lizenzfrage betrifft damit nur den Port, nicht den Automaten. Das ist eine Eigenschaft des Entwurfs, durch Lesen des Codes und durch den Bau geprüft. Es klärt die Lizenzfrage nicht.
4. Ergebnis: Eine Lizenzaussage für EMW3166 und BCM43362 ist nicht möglich. Bis zur schriftlichen Klärung gilt: kein WLAN-Port, keine Herstellerbinärdatei im Repo.

**D. Offene Schritte (Nutzer)**

- Schriftliche Klärung beim Hersteller (MXCHIP oder Infineon/Broadcom): Weitergabe und Nutzung der WLAN-Firmware im Produkt.
- Lizenztext des tatsächlich verwendeten WICED-SDK-Pakets lesen und mit der Herkunft der Dateien abgleichen (Quelle, Version, Prüfsumme).
- Entscheidung nach ADR-08 Regel 5, erst dann Port-Implementierung (2.53 F).

**E. Schutzregeln (eingehalten)**

- Keine Zugangsdaten, Kennwörter, internen IPs, Hostnamen, Benutzernamen, Dienstnamen oder PIDs in diesem Abschnitt.
- Keine Herstellerdateien aus der Recherche übernommen. Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff. Lokaler Commit der Abschnitte 2.52 bis 2.54, kein Push.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `D7` (WLAN) gesperrt. `E-065` bis Projektende zurückgestellt. MQTT nachgelagert. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.55 Umsetzungsplan: echter WLAN-Betrieb (`D7`) und MQTT auf dem AZ3166 (Plan, Stand 2026-12-15)

**Status: reiner Plan. Nichts gebaut, nichts geflasht, nichts angebunden. `D7` bleibt gesperrt.** Ziel: ein AZ3166 mit aktivem WLAN, das Sensor- und Gerätedaten per MQTT überträgt. Der Plan ist in Stufen gegliedert. Jede Stufe hat ein Gate, das vorher geschlossen sein muss.

**A. Ausgangslage aus den Abschnitten 2.25 bis 2.54**

- Der Automat `wifi_step()` mit dem Port `wifi_port_t` existiert und ist host-getestet (91 Prüfungen). Er ist nicht in `phase2.cmake` eingetragen und nicht in der Hauptschleife.
- Der Schalter `EDGE_WLAN_ENABLE` (Standard OFF) bricht ON ab, solange kein Port freigegeben ist.
- Die WLAN-Firmware (`43362A2_bin.c`, 213 732 B), die vorkompilierte WICED-Bibliothek (`libwiced_sdk_bin.a`, 492 828 B) und der WICED-Quellcode haben keine geklärte Lizenz (2.53 A, 2.54). Sie sind nicht im Repo.
- Das aktuelle Phase-2-Abbild ist 14 836 B groß. Der Ziel-Budgetwert liegt bei 115,2 KB, die ADR-01-Schwelle bei 120 KB (2.25).
- Strom mit aktivem Funk ist nicht gemessen (2.52 A). Die Zugangsdaten-Schnittstelle ist nicht gewählt (2.52 C.1).

**B. Gates vor jeder Stufe**

| Gate | Inhalt | Wer entscheidet |
|---|---|---|
| G1 | Schriftliche Lizenzklärung für WLAN-Firmware und WICED-Bibliothek (2.54 D) und Einzelfreigabe nach ADR-08 Regel 5 | Nutzer |
| G2 | Lokale Schnittstelle für die Zugangsdaten gewählt (2.52 C.1) | Nutzer |
| G3 | Flash-Layout entschieden: Speicherort für Zugangsdaten außerhalb von Sektor 0 und ein Schreibverfahren für mehr als 16 384 B (2.52 C.2, G-W3) | Nutzer und Freigabe |
| G4 | Strom-Risikoentscheidung für Funk ohne Messwert (2.52 A) oder Messung nachgeholt | Nutzer |
| G5 | Laufzeitmessung der Hauptschleife und Dauer jedes Port-Aufrufs gemessen (2.48 D) | Messung, dann Nutzer |

**C. Zugangsdaten zur Laufzeit (`wifi_set_credentials()`)**

1. Die Eingabe läuft über die in G2 gewählte lokale Schnittstelle. Sie nimmt SSID und Passphrase an und ruft `wifi_set_credentials()` auf. Der Automat prüft die Länge (SSID 1 bis 32, Passphrase 8 bis 63 Zeichen).
2. Die Werte liegen nach der Eingabe in einem eigenen Flash-Sektor außerhalb von Sektor 0 (G3). Dort stehen sie mit Prüfsumme. Beim Start liest das Gerät sie aus.
3. Es gibt keinen Standardwert im Code, keinen Testwert im Abbild und keinen Eintrag in Repo oder Doku.
4. Logs und Anzeige geben nur den Status aus (`NO_CRED`, `CONNECTED` und so weiter), nie die Werte.
5. Ein Löschbefehl über dieselbe Schnittstelle ist vorgesehen (2.52 C.3, noch offen).

**D. Anbindung der herstellerabhängigen Schicht außerhalb des Repos (ADR-08 Regel 5)**

1. Das Repo enthält nur die Schnittstelle (`wifi_step.h`, `wifi_port_t`), den Automaten und einen Stub-Port für die Tests. Es enthält keine Herstellerdatei.
2. Der echte Port ist eine Datei `wifi_port_<ziel>.c` in einem Verzeichnis außerhalb des Repos. Der Pfad kommt aus einer CMake-Variable `EDGE_WLAN_PORT_DIR`, die nicht im Repo steht. Ohne diese Variable bleibt der Schalter OFF.
3. Der Build läuft in einem separaten Verzeichnis außerhalb des Repos. Das Build-Artefakt mit eingebundener WLAN-Firmware ist ein eigener Freigabepunkt: Es entsteht erst nach G1, und es wird nicht im Repo abgelegt.
4. Der Port setzt nur die fünf Funktionen `init`, `join_start`, `join_poll`, `is_up`, `leave` um. Jede Funktion kehrt sofort zurück und liefert einen Zustand, kein Warten.
5. **Offener Punkt:** Ob die Firmware überhaupt in das Abbild muss oder ob sie anders auf das Gerät gelangt, ist nicht geklärt [UNBEKANNT]. Diese Frage geht an G1.

**E. Speicher- und Budgetprüfung**

1. **Flash:** Die WLAN-Firmware allein (213 732 B) und die Bibliothek (492 828 B) liegen zusammen bei rund 706 KB. Das überschreitet das Budget von 120 KB deutlich. Ein Abbild mit WLAN braucht deshalb eine ausdrückliche Budgetentscheidung nach ADR-01, sonst entsteht kein Abbild. Diese Zahl ist die Grundlage für G3 und G5.
2. **RAM:** 128 KB SRAM, 8 KB Stack-Reserve. Der RAM-Bedarf des WLAN-Stacks und des MQTT-Stacks ist unbekannt [UNBEKANNT]. Er wird aus der Map-Datei nach dem Bau gemessen, nicht geschätzt.
3. **Bauprüfung:** Das Symbolskript `check_phase2_symbols.sh` und die Map-Analyse (2.35) werden um die WLAN-Symbole erweitert. Das Abbild ohne WLAN muss unverändert bleiben: `5b1c0705…` und Release `736c657a…`.

**F. Watchdog (IWDG, 2 000 ms)**

1. Die Hauptschleife füttert den Watchdog in jedem Durchlauf (2.48). Ein Port-Aufruf, der länger als die Frist blockiert, führt zum Reset. Das ist die Hauptgefahr des Plans.
2. Vorgabe: Jeder Port-Aufruf und jeder `mqtt_step()`-Aufruf muss messbar unter einer festen Obergrenze bleiben. Vorschlag: 50 ms je Aufruf, Messung in G5. Diese Zahl ist ein Vorschlag, keine Messung.
3. Der Automat ruft pro Schritt höchstens einen Port-Aufruf auf (2.53 B). Die Dauer einer Netzwerkoperation im Herstellerstack wird gemessen, bevor WLAN in der Hauptschleife aktiv wird.
4. Liegt ein Aufruf über der Grenze, wird der Port nicht eingebunden. Der Watchdog bleibt an.

**G. MQTT-Schicht `mqtt_step()`**

1. Gleiches Muster wie `wifi_step()`: nicht blockierend, ein Port-Aufruf je Schritt, Zeit von außen (`now_ms`).
2. Zustände: `OFF`, `WAIT_WIFI`, `CONNECTING`, `CONNECTED`, `BACKOFF`. Der Backoff nutzt dieselbe Staffelung wie der WLAN-Automat.
3. Der Transport-Port `mqtt_port_t` hat `connect_start`, `connect_poll`, `publish`, `is_connected`, `close`. Auch er ist ohne Herstellercode definiert und host-testbar.
4. Die MQTT-Bibliothek ist nicht gewählt [UNBEKANNT]. Eine Eigenimplementierung ist nicht vorgesehen. Die Auswahl gehört zu G1, weil sie eine eigene Lizenzprüfung braucht.
5. Nutzdaten: Nur Messwerte und Status. Keine Zugangsdaten, keine Netzwerkkennungen, keine Gerätekennungen, die auf die Umgebung schließen lassen.
6. **Broker und Transportschutz:** Broker-Adresse und TLS-Pflicht sind nicht festgelegt [UNBEKANNT]. Broker-Zugangsdaten folgen derselben Regel wie die WLAN-Zugangsdaten (Abschnitt C).
7. Das Veröffentlichungsintervall orientiert sich am Frame-Takt von 3 s. Die Rate wird erst mit der Messung in G5 festgelegt.

**H. Testplan vor jeder Hardwarestufe**

1. Host-Tests: Automat `mqtt_step()` mit Fake-Port, analog zu `test_wifi_step.c`. Dazu Tests für Ausfall, Backoff und Verbindungsverlust.
2. ARM-Kompilierung der neuen Quellen mit `-Wall -Wextra -Werror`.
3. Symbolprüfung und Map-Analyse für das Abbild mit WLAN, nur als Offline-Build.
4. Kein Test auf dem Board ohne Freigabe.

**I. Hardwarestufen (jeweils eigene Freigabe, nicht jetzt)**

| Stufe | Inhalt | Rückweg | Vorbedingung |
|---|---|---|---|
| S1 | Schnittstelle für Zugangsdaten, ohne Funk | Restore-Abbild `495b6cf9…` | G2, G3 |
| S2 | WLAN-Verbindung ohne MQTT, Messung der Port-Dauer | Abbild `5b1c0705…` | G1, G4, G5 |
| S3 | MQTT-Veröffentlichung | Abbild `5b1c0705…` | S2 erfolgreich |

- Jede Stufe braucht vorab eine Restore-Prüfung und die Freigabe des Nutzers. Der Rückweg ist im Plan beschrieben, aber nicht ausgeführt.
- Die Strommessung für S2 ist die Vorbedingung G4 (2.52 A).

**J. Entscheidungen des Nutzers (offen)**

1. Lizenz und Einzelfreigabe der WLAN-Firmware (G1).
2. Lokale Schnittstelle für die Zugangsdaten (G2) und Löschverhalten (2.52 C.3).
3. Flash-Layout und Budgetausnahme für ein Abbild mit WLAN (G3, E.1).
4. Strom-Risikoentscheidung oder Messung (G4).
5. MQTT-Bibliothek, Broker und TLS-Pflicht (G.4, G.6).
6. Obergrenze je Port-Aufruf (F.2, Vorschlag 50 ms).

**K. Schutzregeln (eingehalten)**

- Keine Zugangsdaten aus `WLAN-PALIS.pdf`, keine internen IPs, Hostnamen, Benutzernamen, Dienstnamen, PIDs oder `login.txt` in diesem Abschnitt.
- Keine Herstellerdatei im Repo. Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…`, Restore-Abbild `495b6cf9…` und Board-Abbild `5b1c0705…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `E-065` bis Projektende zurückgestellt. MQTT ist in diesem Plan geplant, aber nicht umgesetzt. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.56 MQTT-Zustandsautomat `mqtt_step()`: Grundgerüst und Host-Tests (Stand 2026-12-15)

**Status: Automat und Tests fertig, Prüfbau auf dem Pi grün. Nicht in `phase2.cmake` eingebunden, nicht in der Hauptschleife, nicht geflasht. `D7` bleibt gesperrt.** Ein Ziel-Port für WLAN oder MQTT ist nicht enthalten (siehe C).

**A. Was umgesetzt wurde**

- `firmware/app/phase2/mqtt_step.h` und `mqtt_step.c` (reines C99, ohne Herstellercode, ohne Netzwerkzugriff).
- Zustände: `OFF`, `NO_PORT`, `WAIT_NET`, `CONNECTING`, `CONNECTED`, `BACKOFF`.
- Port `mqtt_port_t` mit fünf Funktionen: `connect_start`, `connect_poll`, `is_connected`, `publish`, `close`. Jede kehrt sofort zurück.
- Ein Schritt macht höchstens einen Port-Aufruf. Der Test prüft das über zufällige Folgen (T15).
- Reconnect mit Backoff: 1 s, dann 2, 4, 8, 16, 32 s, Deckel 60 s. Gleiche Staffelung wie `wifi_step()`.
- Verbindungs-Timeout 10 s. Prüfabstand für `is_connected()` 1 s, damit die Hauptschleife nicht bei jedem Durchlauf abfragt.
- Ein Nachrichtenplatz mit höchstens 128 Byte. Eine neue Nachricht ersetzt eine noch nicht gesendete. Jeder Ersatz wird gezählt (`mqtt_dropped()`). Eine Nachricht bleibt während eines Backoffs gemerkt und wird nach dem Neuaufbau gesendet.
- Broker-Daten (Host bis 63 Zeichen, Topic bis 64 Zeichen, Port) nur zur Laufzeit über `mqtt_set_broker()`. Nur im Zustand OFF änderbar.
- Zeit kommt von außen (`now_ms`). Die Zeitdifferenzen sind überlaufsicher gerechnet (T12).

**B. Prüfungen (Pi, temporärer Ordner, danach gelöscht)**

| Prüfung | Ergebnis |
|---|---|
| Host-Tests `app_logic` (ASan/UBSan `-O1`, `-O2`) | 116 bestanden, 0 fehlgeschlagen, beide Läufe |
| Host-Tests `wifi_step` (ASan/UBSan `-O1`, `-O2`) | 91 bestanden, 0 fehlgeschlagen, beide Läufe |
| Host-Tests `mqtt_step` (ASan/UBSan `-O1`, `-O2`) | 90 bestanden, 0 fehlgeschlagen, beide Läufe |
| `mqtt_step.c` für ARM Cortex-M4 (`-std=c99 -pedantic -Wall -Wextra -Werror`) | rc 0 |
| `wifi_step.c` für ARM Cortex-M4 (gleiche Optionen) | rc 0 |

Nicht gemessen: Objektgröße und RAM-Bedarf. Die Quellen sind nicht im Phase-2-Ziel eingebunden, daher gibt es noch kein Abbild, das man vermessen könnte.

**C. Abweichung vom Auftrag: Ziel-Port nicht angelegt**

- Der Auftrag sah einen Adapter-Entwurf für `wifi_port_t` vor. Die Schnittstelle dafür steht in 2.55 D und in `wifi_step.h`.
- Eine Adapterdatei wurde **nicht** angelegt. Jede Datei, die den WICED-/Funk-Aufruf benennt, würde Herstellerwissen ins Repo bringen, das nach ADR-08 Regel 5 noch nicht freigegeben ist (2.53 A, 2.54). Der Adapter entsteht erst mit der Einzelfreigabe außerhalb des Repos.
- Dasselbe gilt für den MQTT-Transport. Die Schnittstelle `mqtt_port_t` ist definiert, der Transport ist nicht vorhanden.

**D. Verhältnis zum Watchdog und zur Flash-Grenze**

- Die Hauptschleife füttert den Watchdog (2 000 ms) in jedem Durchlauf. Beide Automaten warten nie selbst und machen pro Aufruf höchstens einen Port-Aufruf. Ob der Port selbst unter der Frist bleibt, ist nicht gemessen. Das ist Punkt G5 in 2.55 B.
- Der Vollflash-Rahmen (16 384 B Sektor 0, Rest 1 548 B bei 14 836 B Abbild) ist durch diesen Abschnitt nicht berührt. Die Automaten sind nicht eingebunden, daher ändert sich das Abbild nicht.
- Die WLAN-Firmware allein (213 732 B) und die Bibliothek (492 828 B) sprengen den Rahmen (2.55 E.1). Das bleibt eine offene Budgetentscheidung nach ADR-01.

**E. Verbleibende Schritte (nicht Teil dieses Abschnitts)**

- G1 bis G5 aus 2.55 B. Ohne sie gibt es weder Port noch Einbindung.
- Auswahl der MQTT-Bibliothek und Broker-Frage (2.55 G.4, G.6). TLS-Pflicht offen.
- Einbindung beider Automaten in die Hauptschleife und in `phase2.cmake`: erst nach dem Port und einer Messung der Port-Dauer.

**F. Schutzregeln (eingehalten)**

- Keine Zugangsdaten aus `WLAN-PALIS.pdf`, keine Broker-Adresse, keine internen IPs, Hostnamen, Benutzernamen, Dienstnamen oder PIDs in Code und Doku. Die Tests verwenden nur Platzhalter wie `broker.example`.
- Keine Herstellerdatei im Repo. Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…`, Restore-Abbild `495b6cf9…` und Board-Abbild `5b1c0705…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `E-065` bis Projektende zurückgestellt. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.57 Anbindung an die Hauptschleife, Zugangsdaten und MQTT-Konfiguration; Verbindungsschicht `net_step` (Stand 2026-12-15)

**Status: Entwurf und Schnittstelle fertig, Host-Tests grün (`net_step` 37 Prüfungen). Nicht in `phase2.cmake`, nicht in der Hauptschleife, nicht geflasht. `D7` bleibt gesperrt.** Zwei Entscheidungen fehlen noch (A.1 und D.1); ohne sie wird nichts eingebunden.

**A. Zugangsdaten und MQTT-Konfiguration: Wege an `wifi_step()` und `mqtt_step()`**

1. **Eingabeweg am Gerät: nicht gewählt.** Die Entscheidung steht offen (2.52 C.1). Die Optionen mit Folgen:

| Weg | Vorteil | Nachteil |
|---|---|---|
| a) Befehl über die vorhandene UART-Konsole | klar, testbar, Passphrase als Text | nur am PC mit Konsole. Im Standalone-Betrieb fehlt sie (2.48 A.2). Ob RX auf dem ST-LINK-VCP liegt, ist [UNBEKANNT] |
| b) Tasten mit Zeichenwahl | ohne Konsole | Passphrase bis 63 Zeichen über Tasten ist unpraktisch. Tastenbelegung nicht geklärt (2.14) |
| c) Konsole nur im Labor, Standalone ohne WLAN | niedrigstes Risiko | Standalone-WLAN bleibt aus, bis eine Lösung gewählt ist |

   **Empfehlung:** (c) für Stufe S1 (2.55 I), dazu (a) als Labor-Weg, sobald geklärt ist, ob RX am VCP liegt. Die Standalone-Frage bleibt offen.

2. **Übergabe an den Automaten:** Der Eingabeweg ruft nur `net_set_wifi_credentials(&g_net, ssid, psk)` auf. Die Funktion prüft Länge und Format (`wifi_set_credentials()`). Ungültige Werte werden abgelehnt, der alte Stand bleibt.
3. **MQTT-Konfiguration:** Broker-Host, Port und Topic über `net_set_mqtt_broker(&g_net, host, port, topic)`. Der Aufruf ist nur im Zustand OFF erlaubt (`mqtt_set_broker()`). Die Werte stammen aus demselben Speicherbereich wie die Zugangsdaten (B).
4. **Nachrichtenpuffer:** `net_queue(&g_net, payload, len)` mit höchstens 128 Byte. Die Hauptschleife legt pro Messrahmen die Nutzdaten ab. Eine nicht gesendete Nachricht wird durch die nächste ersetzt, der Zähler `mqtt_dropped()` zählt das.
5. **Nutzdaten:** Nur Messwerte und ein Status-Byte. Keine Zugangsdaten, keine Gerätekennung, die auf den Ort schließen lässt. Das Format ist noch nicht festgelegt (offener Punkt).

**B. Speicher für Zugangsdaten und Broker-Konfiguration (Flash, eigener Sektor)**

1. **Lage:** Sektor 0 (16 KB) enthält das Abbild (14 836 B) und hat 1 548 B frei. Die Zugangsdaten dürfen nicht dort liegen, weil `tools/flash.sh` bei jedem Flash Sektor 0 neu schreibt und die Daten dabei verloren gingen. Ein eigener Sektor ist nötig.
2. **Sektor:** Nach dem Referenzhandbuch des STM32F412 sind die ersten Sektoren 16 KB, 16 KB, 16 KB, 16 KB, dann 64 KB und danach 128 KB groß [PLAUSIBEL, im Datenblatt zu prüfen]. Ein Sektor von 16 KB ab `0x08004000` reicht für den Datensatz (SSID 32, Passphrase 63, Broker 63 und Topic 64, zusammen unter 256 B).
3. **Voraussetzungen:** Der Linker-Script-Bereich muss den Sektor sperren, damit das Abbild nicht hineinwächst. Das Schreibverfahren für einen zweiten Sektor existiert noch nicht. `tools/flash.sh` schreibt nur Sektor 0 (Option A). Die Erweiterung braucht eine eigene Freigabe (2.52 C.2, G-W3).
4. **Datensatz:** Magische Kennung, Version, Längen, Werte, Prüfsumme. Kein Klartext-Log, nur Status.
5. **Löschen:** Ein Löschbefehl mit denselben Freigabewegen wie das Schreiben (2.52 C.3). Nicht entschieden.

**C. Einbindung in die Hauptschleife (`phase2_main.cpp`)**

1. **Stelle:** Ein Aufruf `net_tick(&g_net, now_ms, &wifi_port, &mqtt_port)` nach `app_step()` und vor der Protokollausgabe. Die Stelle ergibt sich aus der bestehenden Reihenfolge: Watchdog füttern, höchstens ein Slot, Bus-Stopp, Rahmenprotokoll, Abbruchprotokoll.
2. **Taktung:** `net_tick()` führt höchstens alle 100 ms einen Schritt aus und abwechselnd WLAN oder MQTT. Pro Hauptschleifendurchlauf bleibt es bei höchstens einem Port-Aufruf aus der Verbindungsschicht. Das ist durch `test_net_step` T04 und T09 geprüft.
3. **Zeitquelle:** `now_ms` kommt aus der bestehenden Zeitbasis (`app_clock_port_init`). Ob sie in Millisekunden zählt und wie oft sie überläuft, ist im Code nachzuprüfen [UNBEKANNT]. Die Automaten sind überlaufsicher.
4. **Watchdog (2 000 ms):** Die Fütterung bleibt am Schleifenanfang. Die Summe aus einem Sensorslot und einem Port-Aufruf muss unter der Frist bleiben. Vorgabe und Messung in G5 (2.55 B). Solange nicht gemessen ist, bleibt `EDGE_WLAN_ENABLE` OFF.
5. **Sensorpfad:** Unverändert. `app_step()` läuft vor `net_tick()`, Sensorslots und Rahmen sind nicht verschoben. Die Verbindungsschicht verzögert einen Slot höchstens um die Dauer eines Port-Aufrufs.
6. **ABBRUCH-Pfad:** Vorschlag: Beim Wechsel in ABBRUCH wird die Verbindungsschicht einmal mit `net_disable()` abgeschaltet, ähnlich der Stilllegung von I2C1. Der Watchdog wird weiter gefüttert. Begründung: Ein Abbruch soll keine neuen Verbindungsfehler erzeugen. **Entscheidung D.1 (offen).**
7. **I2C1:** Die Verbindungsschicht nutzt keinen I2C1. ADR-02 nennt SDIO als wahrscheinlichen Bus. Das ist nicht bestätigt [UNBEKANNT]. Ein Port auf I2C1 wäre ein Konflikt mit der Sensorlinie und ist ausgeschlossen, bis geklärt ist, welcher Bus genutzt wird.

**D. Anzeige (OLED)**

1. **Vorschlag:** Eine Statuszeile, die nur Zustandswörter zeigt, zum Beispiel `WLAN: VERB` oder `MQTT: SUCHE`. Keine SSID, keine IP, keine Zugangsdaten, keine Broker-Adresse.
2. **Zustandswörter:** Aus `wifi_state_t` und `mqtt_state_t` werden feste Kurztexte gebildet. Die Zuordnung ist eine Eins-zu-eins-Tabelle, sie braucht keinen Speicher.
3. **Layout:** Ob die Zeile in der bestehenden Anzeige Platz hat, ist nicht geprüft. Die Renderfunktion in `phase2_slots.c` ist die Stelle dafür. Ohne Blick auf das Layout gibt es keine Zeile.
4. **Nach dem dauerhaften Flash:** Die Zeile erscheint erst in einem Abbild mit WLAN. Das bestehende Abbild `5b1c0705…` bleibt unverändert.

**E. Speicher und ADR-01-Abwägung (120-KB-Budget gegenüber 213 732 B WLAN-Firmware)**

| Größe | Wert | Quelle |
|---|---|---|
| Abbild heute (IWDG ON, WLAN OFF) | 14 836 B | 2.53 E |
| Budget Planung | 115,2 KB (117 965 B) | 2.25 |
| ADR-01-Schwelle Kriterium 2 | 120 KB (122 880 B) | 2.25 |
| WLAN-Firmware (`43362A2_bin.c`) | 213 732 B | 2.53 A |
| Vorkompilierte WICED-Bibliothek | 492 828 B | 2.53 A |
| Summe mit Abbild | 721 396 B (rund 705 KiB) | berechnet |
| Flash gesamt | 1 048 576 B | Datenblatt |
| RAM gesamt | 128 KB, Stack-Reserve 8 KB | 2.25 |

1. **Flash:** Die Summe passt physisch in 1 MB, sprengt aber das Budget von 120 KB um rund das Sechsfache. Ob die Bibliothek in voller Größe gelinkt wird, ist nicht geklärt [UNBEKANNT].
2. **ADR-01:** Eine Überschreitung ist nach den Regeln von ADR-01 eine Entscheidung, keine Anpassung im Code. Drei Wege:
   - (i) Budget für die Funkvariante ändern (ADR-01 wird geändert, Nutzerentscheidung).
   - (ii) Zwei Abbilder, ein Standardabbild ohne WLAN und ein Funkabbild. Das braucht eine Entscheidung über den Umgang mit zwei Abbildern.
   - (iii) WLAN nicht umsetzen. MQTT ist dann ohne Funk nicht nutzbar.
   **Empfehlung:** Vor jeder Einbindung entscheiden. Keine Anpassung des Budgets ohne ADR-Änderung.
3. **RAM:** Die beiden Automaten und die Verbindungsschicht sind eigene Strukturen ohne dynamischen Speicher. Ihre Größe ist nicht gemessen. Der Stack des Herstellerstacks ist unbekannt. Messung nach dem Bau aus der Map-Datei (2.55 E.2).

**F. Host-Tests (neu in diesem Abschnitt)**

- `firmware/app/phase2/net_step.h` und `net_step.c`: Verbindungsschicht mit 100-ms-Raster und abwechselnden Port-Aufrufen.
- `tests/host/test_net_step.c`: 10 Testfunktionen, 37 Prüfungen. Abdeckung: Raster, Wechsel, Ein- und Abschalten, Kopplung MQTT an WLAN, Verlust der Verbindung, ohne Broker bleibt MQTT aus, Zufallsfolge mit höchstens einem Port-Aufruf je Tick, Nullzeiger.
- Stand der Prüfungen (Pi, temporärer Ordner, danach gelöscht): `app_logic` 116/0, `wifi_step` 91/0, `mqtt_step` 90/0, `net_step` 37/0, jeweils in beiden Läufen (ASan/UBSan `-O1`, `-O2`). ARM Cortex-M4 für `net_step.c` rc 0.

**G. Verbleibende Schritte und Gates**

1. Entscheidung A.1 (Eingabeweg) und B.3 (Sektor und Schreibverfahren).
2. Entscheidung D.1 (Verhalten im ABBRUCH) und Layout der OLED-Zeile (D.3).
3. Entscheidung E.2 (ADR-01: Budget, zwei Abbilder oder kein WLAN).
4. G1 bis G5 aus 2.55 B (Lizenz, Eingabeweg, Speicher, Strom, Laufzeitmessung).
5. Erst danach: Port-Adapter außerhalb des Repos, Einbindung in `phase2.cmake` und `phase2_main.cpp`, Stufe S1 und S2 mit eigener Freigabe.

**H. Schutzregeln (eingehalten)**

- Keine Zugangsdaten aus `WLAN-PALIS.pdf`, keine Broker-Adresse, keine internen IPs, Hostnamen, Benutzernamen, Dienstnamen oder PIDs. Die Tests verwenden nur Platzhalter (`net-example`, `broker.example`).
- Keine Herstellerdatei im Repo. Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…`, Restore-Abbild `495b6cf9…` und Board-Abbild `5b1c0705…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `E-065` bis Projektende zurückgestellt. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.59 Anbindung an Home Assistant per MQTT Discovery (Entwurf, Stand 2026-12-15)

**Status: Entwurf. Nichts implementiert, nichts geflasht, kein Port eingebunden. `D7` bleibt gesperrt.** Die Festlegungen unten betreffen den Automaten `mqtt_step()` (2.56), die Verbindungsschicht `net_step()` (2.57) und die Anzeige. Sie erfordern drei Änderungen am bestehenden Code, die in D aufgeführt sind.

**A. Getrennte Struktur: Discovery-Config und State**

1. **Discovery-Config** (retained, einmal je Verbindungsaufbau gesendet):
   - Topic: `homeassistant/sensor/<node>/<entity>/config`, zum Beispiel `homeassistant/sensor/edge1/hts_temp/config` (42 Zeichen, unter dem Limit von `MQTT_TOPIC_MAX` 64).
   - Pflichtfelder: `name`, `uniq_id`, `stat_t` (State-Topic), `val_tpl`, `unit_of_meas`, `dev_cla`, `stat_cla`, `avty_t`, `dev`.
   - Gemessene Länge einer kompakten Config (Feld `dev` mit `ids` als Zeichenkette, `unit_of_meas` ohne Gradzeichen): **232 Byte**. Die Standardform mit `dev.name`, `dev.mdl` und `dev.mf` kommt auf **282 Byte**.
2. **State** (nicht retained, je Messrahmen):
   - Topic: `edge/<node>/state`.
   - Payload: `{"t":23.4,"h":45.6}`, gemessen **19 Byte**. Weit unter 128 Byte.
   - Die Werte sind Messwerte und Status, sonst nichts (2.57 A.5).
3. **Availability** (retained):
   - Topic: `edge/<node>/availability`, Payload `online` nach dem Verbinden, `offline` als Last Will.

**B. Retain, Last Will und Zustandsübergänge**

1. `unique_id` ist `<node>_<entity>`, zum Beispiel `edge1_hts_temp`. Die Entität bleibt in Home Assistant auch nach Neustarts eindeutig.
2. `device_class` und `state_class`: Temperatur (`temperature`, `°C`, `measurement`) und Luftfeuchte (`humidity`, `%`, `measurement`). Beschleunigung und Magnetfeld haben keine passende Standard-`device_class` und sind in der ersten Stufe nicht Teil der Discovery.
3. `stat_t`/`avty_t` verweisen auf die Topics aus A. Bei Verbindungsverlust markiert der Last Will das Gerät als `offline`, Home Assistant zeigt die Entitäten dann als nicht verfügbar.
4. **Discovery bei jedem Verbindungsaufbau erneut senden.** Retained-Nachrichten können im Broker verloren gehen. Die Wiederholung ist idempotent und kostet nur wenige Sekunden Sendezeit.
5. **Reihenfolge nach `CONNECTED`:** Availability `online`, dann die Discovery-Configs, dann der erste State. Jede Nachricht geht über einen eigenen Schritt von `mqtt_step()`.

**C. Watchdog und Takt**

1. `net_tick()` führt je Tick höchstens einen Schritt aus. Ticks sind 100 ms auseinander, WLAN und MQTT wechseln sich ab. Eine MQTT-Aktion je 200 ms ist damit die höchstmögliche Rate.
2. Eine Discovery-Serie aus drei Configs und einer Availability braucht etwa 0,8 s. Das ist kürzer als das 2 000-ms-Watchdog-Fenster und hat dort keinen Einfluss.
3. Jeder Port-Aufruf bleibt ein einzelner Aufruf. Die Dauer ist für `publish` nicht gemessen (2.55 B, G5). Die Vorgabe von 50 ms je Aufruf gilt auch hier.

**D. Drei Änderungen am bestehenden Code (nicht umgesetzt)**

1. **Nachrichtenpuffer:** `MQTT_PAYLOAD_MAX` von 128 auf mindestens 256 Byte. Die kompakte Config mit 232 Byte passt dann mit Reserve. Mehrbedarf: 128 Byte RAM je Eintrag. Der Test T03 in `test_mqtt_step.c` prüft die Grenze heute mit 128 und wird entsprechend angepasst.
2. **Warteschlange für Discovery und Availability:** Der einzelne Nachrichtenplatz verwirft jede Nachricht, die durch die nächste ersetzt wird (neueste gewinnt). Discovery-Configs dürfen nicht verloren gehen. Daher eine kleine FIFO mit vier Einträgen für Konfigurations- und Availability-Nachrichten, die nie verwirft. Der Platz für den State bleibt wie bisher "neueste gewinnt". Speicherbedarf bei 256 Byte je Eintrag: rund 1 KB RAM. Das ist im Budget (2.57 E.3) zu prüfen.
3. **Retain-Flag und Last Will in der Port-Schnittstelle:** `publish()` bekommt ein `retain`-Argument. `connect_start()` bekommt Will-Topic und Will-Payload (`offline`, retained). Die Änderung betrifft `mqtt_step.h`, die Fake-Ports in den Tests und später den Port außerhalb des Repos.

**E. Festlegungen des Nutzers, die noch fehlen**

1. **Node-Kennung:** Sie wird über den Eingabeweg (2.57 A.1) gesetzt. Sie stammt nicht aus Hostname oder MAC-Adresse, damit keine Gerätekennung im Topic steht, die auf den Standort schließt. Der Standardwert ist ein neutraler Platzhalter wie `edge1`.
2. **Broker, TLS und Benutzer:** Bis zur Festlegung läuft alles ohne TLS. Das ist nicht freigegeben und braucht eine eigene Entscheidung, bevor eine Verbindung über das Netz besteht.
3. **Anzeige der Beschleunigung und des Magnetfelds in Home Assistant:** Standardmäßig aus, weil keine passende `device_class` existiert.

**F. Schutzregeln (eingehalten)**

- Keine Zugangsdaten aus `WLAN-PALIS.pdf`, keine Broker-Adresse, keine internen IPs, Hostnamen, Benutzernamen oder Dienstnamen und PIDs in diesem Abschnitt. Die Beispiele verwenden `edge1` und `edge/`.
- Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff. Das Board bleibt bei `5b1c0705…`.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. Der Druck des `LPS22HB` ist bewusst nicht Teil der Discovery. `E-065` bis Projektende zurückgestellt. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.58 Festlegungen zu 2.57 G und Einbindung hinter `EDGE_NET_ENABLE` (Stand 2026-12-15)

**Status: Festlegungen des Nutzers übernommen. Einbindung der Verbindungsschicht in `phase2.elf` hinter dem Schalter `EDGE_NET_ENABLE` (Standard OFF), Prüfbau auf dem Pi grün. Nicht geflasht, nicht committet. `D7` bleibt gesperrt: Es gibt keinen Funk-Port.**

**A. Festlegungen des Nutzers**

1. **Zugangsdaten-Quelle:** Die Zugangsdaten aus der Projekt-PDF dürfen lokal für Entwicklung und Bereitstellung gelesen und verwendet werden. Die Datei und die Anmeldedatei bleiben ungetrackt und werden nach Projektende entfernt. In dieser Sitzung wurden die Werte **nicht gelesen**. Die Einbindung braucht sie nicht.
2. **Eingabeweg:** Empfehlung aus 2.57 A.1 übernommen: lokale Schnittstelle, keine hartcodierten Zugangsdaten im Repo. Labor über die Konsole, Standalone ohne WLAN bis zu einer weiteren Festlegung.
3. **Flash-Sektor:** Eigener Konfigurationssektor, getrennt vom Anwendungscode (Vorschlag 2.57 B.2, Sektor 1). Schreibverfahren nicht umgesetzt.
4. **ABBRUCH:** Netzwerk- und MQTT-Schritte pausieren. `i2c1_poll_disable()`, Abbruchanzeige und Watchdog-Fütterung bleiben unverändert.
5. **OLED:** Kompakte Netzstatuszeile, ohne `ACC`, `MAG` oder Abbruchausgaben zu verdrängen.
6. **ADR-01:** Das Speicherbudget für die Funkvariante wird anerkannt: WLAN-Firmware 213 732 B und Bibliothek 492 828 B, getrennt vom Basisstand `5b1c0705…`. Eine formale Änderung von ADR-01 ist damit **nicht** erledigt. Sie bleibt ein eigener Schritt.

**B. Was im Code umgesetzt ist (nur hinter `EDGE_NET_ENABLE=ON`)**

- `firmware/CMakeLists.txt`: Schalter `EDGE_NET_ENABLE` (Standard OFF). ON ohne `EDGE_PHASE2` bricht ab.
- `firmware/cmake/phase2.cmake`: Definition `EDGE_NET_ENABLE` für `phase2.elf`. Bei ON kommen `wifi_step.c`, `mqtt_step.c` und `net_step.c` dazu. Keine Herstellerdatei.
- `phase2_slots.h`: Feld `net_t net` nur bei ON. Ohne Definition gilt `EDGE_NET_ENABLE 0`.
- `phase2_slots.c`: Netzstatus in Zeile 3, bei ON: `H0A0M0 W:x M:x #n` (21 Zeichen). Die Codes sind in `net_step.h` definiert (WLAN: A aus, K kein Kennwort, P kein Port, S suche, V verbunden, B Backoff; MQTT: A aus, P kein Port, W wartet auf Netz, S verbindet, V verbunden, B Backoff). Zeilen 0, 1, 2 und der Abbruchbildschirm bleiben unverändert.
- `phase2_main.cpp`: Ein Aufruf `net_tick(&g_p.net, now, nullptr, nullptr)` je Durchlauf nach `app_step()`, nur ohne Abbruch. Die Ports sind `nullptr`, weil kein Funk-Port freigegeben ist. Damit tut der Aufruf nichts außer den Zustand zu führen.
- `tests/host/test_net_step.c`: Test T11 prüft alle Anzeigecodes (14 Prüfungen). Insgesamt 51 Prüfungen in `net_step`.

**C. Prüfbau (Pi, temporärer Ordner, danach gelöscht)**

| Prüfung | Ergebnis |
|---|---|
| Host-Tests `app_logic` (ASan/UBSan `-O1`, `-O2`) | 116 bestanden, 0 fehlgeschlagen, beide Läufe |
| Host-Tests `wifi_step` | 91 bestanden, 0 fehlgeschlagen, beide Läufe |
| Host-Tests `mqtt_step` | 90 bestanden, 0 fehlgeschlagen, beide Läufe |
| Host-Tests `net_step` | 51 bestanden, 0 fehlgeschlagen, beide Läufe |
| `phase2.elf`, `EDGE_NET_ENABLE=OFF` (IWDG ON, Release) | 0 Warnungen, Symbolprüfung sauber, **14 836 B, SHA-256 `5b1c0705…`** (identisch mit dem Board-Abbild) |
| `phase2.elf`, `EDGE_NET_ENABLE=ON` (gleiche Optionen) | 0 Warnungen, Symbolprüfung sauber, **15 992 B, SHA-256 `3ab0cde8…`**. Nur Prüfbau, nicht geflasht |

- Der Standardbau bleibt bit-identisch zum Board-Abbild. Der Schalter ändert ohne Aktivierung den Code nicht.
- Der Abbruchpfad, die Zeilen 0 bis 2 und der Abbruchbildschirm sind im Code unverändert.

**D. Offen und nicht umgesetzt**

1. **Funk-Port:** Nicht vorhanden. ADR-08 Regel 5 verlangt eine Einzelfreigabe der WLAN-Firmware und der WICED-Bibliothek. Die Festlegungen oben enthalten diese Freigabe nicht. Ohne sie gibt es keinen Port und keinen Funkbetrieb.
2. **Eingabeweg (Konsole):** Kein Parser und keine RX-Ansteuerung. Die Konsole ist nur als Ausgabe eingebunden (USART6, PA11 TX, PA12 RX im Register-Header). Der RX-Pfad muss erst auf dem Ziel gebaut und getestet werden.
3. **Flash-Sektor:** Kein Schreibverfahren, keine Linker-Reservierung. Die Umsetzung braucht eine eigene Freigabe.
4. **Anzeige:** Die Zeile ist im Prüfbau erzeugt, aber nicht auf dem Display geprüft. Die Zeile braucht eine Sichtprüfung nach einem Flash, der erst freigegeben werden muss.
5. **HA-Discovery (2.59):** Nicht umgesetzt. Die 128-Byte-Grenze, die fehlende Warteschlange, Retain und Last Will sind Änderungen an `mqtt_step` und der Port-Schnittstelle (2.59 D).
6. **Watchdog-Messung:** Die Dauer eines Port-Aufrufs und die Schleifenlaufzeit sind nicht gemessen (2.55 G5). Ohne Funk-Port gibt es dafür noch keinen Messwert.

**E. Schutzregeln (eingehalten)**

- Keine Zugangsdaten aus der Projekt-PDF gelesen, geschrieben oder in Doku oder Code abgelegt. Die Anmeldedatei wurde nicht geöffnet.
- Keine Herstellerdatei im Repo. Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff. Das Board bleibt bei `5b1c0705…`.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `E-065` bis Projektende zurückgestellt. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.60 Discovery-Umsetzung in `mqtt_step` und Gliederung des Funk-Ports `D7` (Stand 2026-12-15)

**Status: Discovery-Änderungen aus 2.59 D umgesetzt und host-getestet. Funk-Port weiterhin NICHT vorhanden. Nicht geflasht, nicht committet. `D7` bleibt gesperrt.**

**A. Umgesetzte Discovery-Änderungen (2.59 D)**

1. **Puffer:** `MQTT_PAYLOAD_MAX` von 128 auf 256 Byte. Die kompakte Discovery-Nachricht (232 Byte) passt, die Standardform (282 Byte) nicht. Der Test prüft beide Fälle (T18). Nicht gemessen: RAM-Zuwachs ist eine Abschätzung von rund 1,3 KB für die FIFO.
2. **FIFO:** Vier Einträge (Konfiguration, Availability). `mqtt_enqueue()` verwirft nichts. Ist sie voll, meldet der Aufruf -1. Der State-Platz bleibt „neueste gewinnt“ mit Zähler `dropped`.
3. **Sendereihenfolge pro Schritt:** FIFO zuerst, dann State. Genau ein Port-Aufruf pro Schritt.
4. **Retain-Flag:** `publish(ctx, topic, payload, len, retain)`. FIFO-Nachrichten senden mit `retain=1`, State mit `retain=0`.
5. **Last Will:** `connect_start()` bekommt das Availability-Topic in `b->avail`. Der Port setzt damit den Last Will `offline`, retained. Der Automat setzt beim Verbinden selbst `online` (retained) als erste FIFO-Nachricht.
6. **Verbindungszähler:** `mqtt_connects()` steigt bei jedem Verbinden. Die Anwendung reiht Discovery nach jedem Anstieg neu ein (2.59 B.4).
7. **Verlustregel:** Beim Verbinden und beim Abbruch wird die FIFO geleert. Die geleerten Einträge zählt `mqtt_lost()`. Nachrichten, die vor dem Verbinden eingereiht wurden, gehen damit verloren. Die Anwendung muss Discovery deshalb nach jedem Verbindungsaufbau neu einreihen.
8. **Topics:** Discovery-Topic 42 Zeichen, unter dem Limit 64. State-Topic `edge/<node>/state` bleibt unter 64.

**B. Prüfergebnisse (Pi, temporärer Ordner, danach gelöscht)**

| Prüfung | Ergebnis |
|---|---|
| Host `app_logic` (ASan/UBSan `-O1`, `-O2`) | 116 / 0, beide Läufe |
| Host `wifi_step` | 91 / 0, beide Läufe |
| Host `mqtt_step` (23 Funktionen, FIFO, Retain, Last Will, Zähler) | 128 / 0, beide Läufe |
| Host `net_step` | 52 / 0, beide Läufe |
| ARM Cortex-M4, `-std=c99 -pedantic -Wall -Wextra -Werror` für `mqtt_step.c`, `net_step.c`, `wifi_step.c` | rc 0 |
| `phase2.elf`, `EDGE_NET_ENABLE=OFF` | 0 Warnungen, **14 836 B, SHA-256 `5b1c0705…`**: unverändert zum Board-Abbild |
| `phase2.elf`, `EDGE_NET_ENABLE=ON` | 0 Warnungen, Symbolprüfung sauber, **16 296 B, SHA-256 `270ae19c…`**. Nur Prüfbau, nicht geflasht |

**C. Funk-Port `D7` (ADR-08 Regel 5): Was für die Einbindung nötig ist**

Die Einbindung ist ein eigener Freigabeschritt. Die folgenden Punkte müssen **alle** erfüllt sein. Solange auch nur einer fehlt, bleibt `EDGE_WLAN_ENABLE` durch die bestehende Sperre (FATAL) gesperrt.

1. **Einzelfreigabe des Nutzers** (ADR-08 Regel 5), schriftlich, mit Verweis auf diesen Abschnitt. Sie muss nennen:
   - die WLAN-Firmware `43362A2_bin.c` (213 732 B),
   - die vorkompilierte WICED-Bibliothek `libwiced_sdk_bin.a` (492 828 B),
   - die WICED-Header (`lib/wiced_sdk/inc/`),
   - den Einsatzzweck und die Weitergabe (Gerät im Projekt, keine Weitergabe von Binärdateien über das Repo).
2. **Lizenznachweis** zu jeder Datei: Herstellerlizenz oder schriftliche Freigabe, Quelle und Version des SDK-Pakets, SHA-256 der Dateien. Die Recherche in 2.54 hat keine Lizenz gefunden. Der Nachweis kommt vom Nutzer oder vom Hersteller (2.54 D).
3. **Herstellercode außerhalb des Repos.** Der Port liegt in einem Verzeichnis außerhalb von Git. Der Pfad kommt über eine CMake-Variable `EDGE_WLAN_PORT_DIR` beim Konfigurieren, nicht als fester Eintrag im Repo. Die Datei `wifi_port_<ziel>.c` implementiert `wifi_port_t` gegen den Herstellerstack. Das Repo enthält nur die Schnittstelle (`wifi_step.h`), nicht den Port.
4. **Freischaltung im Repo** erst in einem eigenen Commit, der auf die Freigabe verweist. Dazu gehört: `EDGE_WLAN_ENABLE` darf ON werden, die FATAL-Sperre entfällt. Der Commit enthält keine Herstellerdatei.
5. **Flash-Verfahren:** Das Abbild mit WLAN braucht mehr als Sektor 0. Das aktuelle `tools/flash.sh` prüft die Größe auf höchstens 16 384 B und schreibt nur Sektor 0 (Option A). Ein Abbild mit WLAN (rund 721 KB) kann damit **nicht** geflasht werden. Eine eigene Freigabe braucht ein neues Flash-Verfahren mit Sicherung und Rückweg. Dieser Punkt ist ein Gate.
6. **Speicherbudget:** Anerkannt durch den Nutzer (2.58 A.6) für die Funkvariante. Die formale Änderung von ADR-01 ist eigener Schritt.
7. **Zugangsdaten** kommen nur über den Eingabeweg (2.57 A) zur Laufzeit. Die Schnittstelle dafür ist nicht gebaut (Konsoleneingabe: RX-Ansteuerung fehlt, siehe 2.58 D.2).
8. **Messungen vor dem Betrieb:** Dauer je Port-Aufruf (Obergrenze 50 ms, Vorschlag) und Schleifenlaufzeit mit Funk (2.55 G5). Der Watchdog-Fall ist durch Messung zu belegen, nicht durch Schätzung.
9. **Strom:** Risikoentscheidung des Nutzers ohne Messwert (2.52 A, G4), oder Messung nachgeholt.

**D. Ablauf nach Freigabe (Stufen, nicht ausgeführt)**

| Stufe | Inhalt | Voraussetzung |
|---|---|---|
| F0 | Port außerhalb des Repos bauen, nur Prüfbau (ARM, Symbole, Größe) | Punkte 1 bis 3 |
| F1 | Repo-Freischaltung (Punkt 4) und Prüfbau mit Port | Punkt 4 |
| F2 | Flash-Verfahren für > 16 KB, nur Probelauf ohne Schreiben | Punkt 5 |
| F3 | Flash eines Testabbilds mit Sicherung und Rückweg | Punkte 5 und 8, eigene Freigabe |
| F4 | Netzbetrieb: WLAN, dann MQTT mit Discovery | erfolgreicher F3, eigene Freigabe |

**E. Schutzregeln (eingehalten)**

- Keine Zugangsdaten, Kennwörter, SSIDs, Broker-Adressen, internen IPs, Hostnamen, Benutzernamen, Dienstnamen oder PIDs in diesem Abschnitt oder in den Quelldateien. Die Tests verwenden `net-example`, `broker.example`, `edge1`.
- Keine Herstellerdatei im Repo. Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff. Das Board bleibt bei `5b1c0705…`.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `E-065` bis Projektende zurückgestellt. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.61 Einzelfreigabe nach ADR-08 Regel 5, Lizenznachweis, ADR-01-Einordnung und Flash-Verfahren für Abbilder über 16 KB (Stand 2026-12-15)

**Status: Freigabe dokumentiert. Lizenznachweis unvollständig (Prüfsummen fehlen). Flash-Verfahren entworfen, nicht ausgeführt. Nicht geflasht, nicht committet. Kein Port im Repo. `D7` bleibt gesperrt, bis der Port außerhalb des Repos existiert und die Gates aus 2.61 F geschlossen sind.**

**A. Einzelfreigabe nach ADR-08 Regel 5 (erteilt durch den Nutzer, 2026-12-15)**

- **Gegenstand:** die drei herstellerabhängigen Dateien: WLAN-Firmware (213 732 B), vorkompilierte WICED-Bibliothek (492 828 B) und die zugehörige Lizenzdatei.
- **Umfang:** ausschließlich außerhalb des Git-Repositories. Die Einbindung erfolgt über `EDGE_WLAN_PORT_DIR`. Die Dateien dürfen nicht in das Repo.
- **Nicht umfasst:** Flash, Restore, ST-LINK- oder SWD-Zugriff. Die Freigabe ist keine Freigabe für Betrieb oder Weitergabe. Die Einbindung braucht danach weitere Schritte (F0 bis F4, Abschnitt 2.60 D).
- **Dokumentation:** Die Freigabe steht hier. Den Wortlaut der Freigabe selbst führt der Nutzer. Das Repo enthält keine Klartext-Zugangsdaten und keine Anmeldeinformationen.

**B. Lizenznachweis (Pflichtfelder nach 2.60 C.2)**

| Datei | Quelle | Version | SHA-256 | Lizenz |
|---|---|---|---|---|
| WLAN-Firmware `43362A2_bin.c` (213 732 B) | vom Nutzer zu nennen | vom Nutzer zu nennen | **nicht berechnet** | Lizenzdatei: vom Nutzer zu liefern |
| WICED-Bibliothek `libwiced_sdk_bin.a` (492 828 B) | vom Nutzer zu nennen | vom Nutzer zu nennen | **nicht berechnet** | Lizenzdatei: vom Nutzer zu liefern |
| Lizenzdatei (Hersteller) | vom Nutzer zu nennen | vom Nutzer zu nennen | **nicht berechnet** | Inhalt: vom Nutzer zu liefern |

- Die Dateien liegen nicht im Arbeitsverzeichnis. Deshalb habe ich keine Prüfsummen berechnet und keine Dateien gesucht. Die Angaben bleiben offen [UNBEKANNT], bis sie vorliegen.
- **Vor F0 notwendig:** die Prüfsummen und die Quelle jeder Datei, damit der Port gegen genau diese Dateien gebaut wird. Eine Abweichung in Größe oder Prüfsumme bricht den Prüfbau ab.
- Die Lizenz muss den Einsatz im Projekt und die fehlende Weitergabe abdecken. Diese Bewertung liegt beim Nutzer, nicht bei dieser Dokumentation.

**C. Anbindung des Port-Adapters über `EDGE_WLAN_PORT_DIR`**

1. Der Port `wifi_port_<ziel>.c` und die Herstellerdateien liegen in einem Verzeichnis außerhalb des Git-Repos. Der Pfad wird beim Konfigurieren über `EDGE_WLAN_PORT_DIR` angegeben, nicht im Repo.
2. Das Repo enthält nur `wifi_step.h`, `wifi_step.c` und die Schnittstelle. Es enthält keinen Herstellercode und keinen Pfad zu Herstellerdateien.
3. Die bestehende Sperre `EDGE_WLAN_ENABLE` (FATAL) bleibt bis zu einem eigenen Commit (2.60 C.4). Dieser Commit verweist auf die Freigabe aus A, enthält aber keine Herstellerdatei.
4. Der Build läuft in einem Arbeitsverzeichnis außerhalb des Repos. Ein Abbild mit Funk entsteht dort, nicht im Repo.

**D. Korrektur: ADR-01 und die 120-KB-Zahl**

Die Zahlen aus 2.57 E und 2.58 A.6 waren falsch eingeordnet:

1. **ADR-01 Kriterium 2 ist ein RAM-Kriterium.** Es lautet: Netzwerk, Audio, KWS und Anwendung zusammen überschreiten 128 KB SRAM minus 8 KB Stack-Reserve (ADR-01, Revisionskriterien). Die 120 KB sind also SRAM, kein Flash.
2. **Das Planungsbudget 115,2 KB** (2.25) ist ebenfalls ein SRAM-Budget (128 KB minus 12,8 KB). Es gilt nicht für das Flash-Abbild.
3. **Flash:** Der Flash hat 1 MB (Backup `495b6cf9…`, 1 048 576 B). Ein Abbild von rund 721 KB liegt physisch darin. Es ist durch kein ADR-01-Kriterium begrenzt.
4. **Die echte ADR-01-Frage liegt im RAM:** WICED-Treiber und NetX Duo in den 128 KB SRAM. Diese Messung fehlt noch (ADR-01 Messstufen S3 und S4). Sie ist die Grundlage für eine Revision von ADR-01, nicht die Flash-Größe.
5. **Formale Anpassung:** Die Anpassung von ADR-01 wird hier festgehalten, aber nicht in der ADR-Datei umgesetzt. Vorschlag für den Wortlaut: „ADR-01 Kriterium 1 und 2 gelten für SRAM. Die Flash-Belegung durch WLAN-Firmware und Bibliothek (rund 721 KB von 1 MB) ist kein Revisionskriterium. Sie ist Gegenstand von ADR-06 (Flashweg) und ADR-08 (Lizenz).“ Die Änderung selbst ist ein eigener Schritt, den der Nutzer bestätigt.
6. Die Aussagen in 2.57 E und 2.58 A.6 sind mit dieser Korrektur zu lesen. Die Freigabe der Speicherbelegung nach 2.58 A.6 bezieht sich damit auf den Flash, nicht auf ADR-01.

**E. Flash-Verfahren für Abbilder über 16 384 B (Entwurf, nicht ausgeführt)**

1. **Ausgangslage:** `tools/flash.sh` prüft die Größe auf höchstens 16 384 B und schreibt nur Sektor 0 (ADR-06, Option A). Ein Abbild über 16 KB wird damit abgelehnt. Das ist kein Fehler, sondern Schutz.
2. **Adressbereich:** Das Abbild beginnt bei `0x08000000`. Bei 721 396 B (Summe aus Abbild 14 836 B, WLAN-Firmware 213 732 B und Bibliothek 492 828 B, ohne Linker-Overhead) endet es bei `0x080B01F4`. Die tatsächliche Größe steht erst nach dem Linken (F0). Die Sektorgrenzen müssen aus dem Referenzhandbuch RM0402 übernommen werden [UNBEKANNT, nicht im Repo geprüft].
3. **Schreibweg:** Der ADR-06-Befehl `program <bin> 0x08000000 verify reset exit` über OpenOCD (kombinierte Konfigurationsdatei, ADR-06 Punkt 4). Laut ADR-06 löscht er nur die Sektoren, die das Abbild belegt. Der Schreibweg ist nicht am Board erprobt.
4. **Änderung von `tools/flash.sh`:** Die 16-KB-Grenze wird nur für ein neues Verfahren angehoben. Neue Obergrenze: der Bereich bis zur Konfigurationsregion (Punkt 6). Die Prüfungen bleiben: SHA-256 des Abbilds, Vektor und Startadresse, Holder-Check für `ttyACM` und ST-LINK, Backup-Prüfsumme. Das braucht einen Nachtrag zu ADR-06 und eine eigene Freigabe.
5. **Vorbedingungen vor dem Schreiben:** RDP-Level 0 bestätigt (ADR-06, „Aktueller Stand“). Vollbackup `495b6cf9…` geprüft. Probelauf mit `EDGE_FLASH_EXECUTE` nicht gesetzt.
6. **Konfigurationsregion (korrigiert gegenüber 2.57 B.2):** Der Sektor 1 (`0x08004000`) liegt **innerhalb** des WLAN-Abbilds und scheidet damit aus. Die Zugangsdaten brauchen eine Region **oberhalb** von `0x080B01F4`, sektorgrenzengerecht, mit Linker-Reservierung und ASSERT, dass das Abbild sie nicht erreicht. Die Lage wird aus RM0402 bestimmt [UNBEKANNT].
7. **Format nach ADR-07:** Version, Länge, CRC und zwei Kopien oder ein Commit-Marker. Ein unterbrochener Schreibvorgang darf die Konfiguration nicht unbrauchbar machen. Der Speicherort im externen SPI-Flash (ADR-07, Option 2) ist [PLAUSIBEL] und zu prüfen. Er ist keine Vorbedingung.
8. **Rückweg:** `tools/restore-backup.sh --full` mit dem Vollbackup `495b6cf9…`. ADR-06 sagt, dass dieser Pfad nicht am Board erprobt ist. Vor dem ersten echten Schreiben ist er auf einer Testkopie zu prüfen (2.46 Teil B ist das Vorbild).

**F. Watchdog (IWDG, 2 000 ms) und Strom**

1. **Schreiben durch den Debugger (Punkt E.3):** Das Schreiben läuft über OpenOCD, während der Kern angehalten ist. Der IWDG der Firmware läuft in dieser Zeit nicht. Die Zeit für Löschen und Programmieren ist für das Watchdog-Fenster unerheblich. Der Watchdog wird erst nach dem Neustart aktiv und dann von der Hauptschleife gefüttert.
2. **Schreiben aus der Firmware (Zugangsdaten):** Hier gilt das 2 000-ms-Fenster. Während Löschen und Programmieren läuft der Kern nicht und kann nicht füttern. Die Lösch- und Schreibzeiten des Herstellers sind nicht gemessen und stehen nicht im Repo [UNBEKANNT]. Deshalb gilt: Ein Schreiben aus der Firmware nur in einem Konfigurationsmodus vor dem Start des Watchdogs, oder mit Ausführung aus dem RAM und gemessener Dauer unter 2 000 ms. Die Entscheidung liegt bei F3.
3. **Hauptschleife:** Port-Aufrufe bleiben unter 50 ms je Aufruf (Vorschlag 2.55 B, G5). Diese Obergrenze ist nicht gemessen.
4. **Strom:** Es gibt keine Messung (2.52 A). Vorschlag zur Entscheidung des Nutzers: Vor F3 (Testabbild) wird der Stromverbrauch mit Funk gemessen. Bis dahin läuft der Funkbetrieb nur am Labornetzteil mit Messprotokoll, nicht standalone. Diese Festlegung ist **offen** und braucht die Zustimmung des Nutzers.

**G. Gates vor einer Einbindung**

| Gate | Inhalt | Status |
|---|---|---|
| G-A | Einzelfreigabe ADR-08 Regel 5 | **erteilt** (Abschnitt A) |
| G-B | Lizenznachweis mit Quelle, Version, SHA-256 | **offen** (Abschnitt B) |
| G-C | Port außerhalb des Repos, Prüfbau gegen die Dateien aus G-B | **offen** |
| G-D | ADR-01 Wortlaut, ADR-06-Nachtrag für das Flash-Verfahren | **offen** (Abschnitte D.5, E.4) |
| G-E | Konfigurationsregion oberhalb des Abbilds, Linker-Reservierung | **offen** (E.6) |
| G-F | Schreibweg für Zugangsdaten: Konfigurationsmodus oder RAM-Ausführung, gemessen | **offen** (F.2) |
| G-G | Strommessung oder Entscheidung des Nutzers | **offen** (F.4) |
| G-H | Rückweg auf Testkopie geprüft | **offen** (E.8) |

**H. Prüfbau und Ergebnis (Pi, temporärer Ordner, danach gelöscht; keine Codeänderung in diesem Abschnitt)**

| Prüfung | Ergebnis |
|---|---|
| Host `app_logic` (ASan/UBSan `-O1`, `-O2`) | 116 / 0, beide Läufe |
| Host `wifi_step` | 91 / 0, beide Läufe |
| Host `mqtt_step` | 128 / 0, beide Läufe |
| Host `net_step` | 52 / 0, beide Läufe |
| ARM Cortex-M4, `-std=c99 -pedantic -Wall -Wextra -Werror`, `mqtt_step.c`, `net_step.c`, `wifi_step.c` | rc 0 |
| `phase2.elf`, `EDGE_NET_ENABLE=OFF` | 0 Warnungen, **14 836 B, `5b1c0705…`** unverändert |
| `phase2.elf`, `EDGE_NET_ENABLE=ON` | 0 Warnungen, **16 296 B, `270ae19c…`**, nur Prüfbau |

**I. Schutzregeln (eingehalten)**

- Keine Klartext-Zugangsdaten aus `WLAN-PALIS.pdf` gelesen, geschrieben oder in dieser Dokumentation. Die Datei `login.txt` wurde nur gelesen, um das SSH-Kennwort für den Pi-Zugang in eine Shell-Variable zu übernehmen. Der Wert wurde nicht ausgegeben und nicht gespeichert. Die Datei `WLAN-PALIS.pdf` wurde nicht geöffnet. Beide bleiben ungetrackt und werden nach Projektende entfernt.
- Keine Herstellerdatei im Repo. Keine Prüfsumme errechnet, weil die Dateien nicht vorliegen.
- Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff. Das Board bleibt bei `5b1c0705…`.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `E-065` bis Projektende zurückgestellt. Kennwort-Rotation bis nach Projektende vorgemerkt.

### 2.62 Stand der Gates G-B bis G-H nach Prüfung (Stand 2026-12-15)

**Status: G-E geschlossen (Festlegung, Sektor-Nummern noch gegen RM0402 zu bestätigen). G-B, G-C, G-F, G-G, G-H offen, jeweils mit Grund. Port-Einbindung nicht möglich, solange die Dateien fehlen. `D7` bleibt gesperrt.**

**A. Flash-Layout des STM32F412 (G-E)**

- Die Quelle nennt für den STM32F412 1 MB Hauptspeicher mit 4 Sektoren zu 16 KB, 1 Sektor zu 64 KB und 7 Sektoren zu 128 KB (insgesamt 12 Sektoren). Quelle: Referenzhandbuch RM0402, Tabelle „Flash Module Organization“ (Abschnitt „Embedded Flash Memory“, über manualslib und stm32.dirba.io verfügbar). [BEWIESEN als Quellenaussage, nicht am Dokument selbst geprüft.]
- Die Sektornummern 0 bis 11 sind abgeleitet: Sektoren 0 bis 3 zu 16 KB, Sektor 4 zu 64 KB, Sektoren 5 bis 11 zu 128 KB [PLAUSIBEL, muss gegen RM0402 bestätigt werden].
- Das Vollbackup des Chips hat 1 048 576 B. Das bestätigt 1 MB für dieses Board unabhängig von der Quelle.

| Bereich | Adresse | Belegung |
|---|---|---|
| Sektor 0 bis 3 | `0x08000000`–`0x0800FFFF` | Basisabbild (Sektor 0), Rest frei |
| Sektor 4 | `0x08010000`–`0x0801FFFF` | frei |
| Sektor 5 bis 8 | `0x08020000`–`0x0809FFFF` | WLAN-Abbild |
| Sektor 9 | `0x080A0000`–`0x080BFFFF` | WLAN-Abbild, Ende bei `0x080B01F4` |
| **Sektor 10** | `0x080C0000`–`0x080DFFFF` | **Konfiguration, Kopie A** |
| **Sektor 11** | `0x080E0000`–`0x080FFFFF` | **Konfiguration, Kopie B** |

- Das ersetzt den Vorschlag „Sektor 1“ aus 2.57 B.2 und die Korrektur in 2.61 E.6. Sektor 1 liegt im WLAN-Abbild.
- Zwei Kopien nach ADR-07, jeweils mit Version, Länge und CRC. Ein Schreibvorgang betrifft nur eine Kopie.
- Der ADR-06-Befehl `program` löscht nur die Sektoren, die das Abbild belegt (Sektor 0 bis 9). Die Sektoren 10 und 11 bleiben unberührt, solange das Abbild unter `0x080C0000` bleibt. Das muss die Linker-Reservierung und ein ASSERT sicherstellen.

**B. Offene Gates**

| Gate | Stand | Grund |
|---|---|---|
| G-B Lizenznachweis (Quelle, Version, SHA-256) | **offen** | Die drei Dateien liegen nicht im Arbeitsverzeichnis. Ohne sie gibt es keine Prüfsumme. Ich habe nicht danach gesucht. Die Lizenzdatei-Inhalte kann nur der Nutzer bewerten. |
| G-C Port außerhalb des Repos | **offen** | Der Port braucht die Herstellerschnittstelle aus den Dateien aus G-B. Ohne sie kann kein Port gebaut werden. Der Prüfbau ist deshalb nicht möglich. |
| G-D ADR-01-Wortlaut, ADR-06-Nachtrag | **offen** | Textvorschlag ist in 2.61 D.5 und E.4. Die Übernahme in die ADR-Dateien braucht die Zustimmung des Nutzers. |
| G-E Konfigurationsbereich | **geschlossen mit Vorbehalt** | Sektoren 10 und 11 (Abschnitt A). Sektornummern gegen RM0402 bestätigen. |
| G-F Schreibweg mit 2 000-ms-Watchdog | **offen** | Schreiben über den Debugger läuft bei angehaltenem Kern. Für das Schreiben aus der Firmware fehlen gemessene Lösch- und Schreibzeiten. Ohne Messung am Chip kein Entscheid. |
| G-G Strommessung / Labornetzteil | **offen** | Entscheidung des Nutzers. Mein Vorschlag steht in 2.61 F.4. |
| G-H Rückweg auf Testkopie | **offen** | Braucht einen Schreibvorgang auf dem Board. Der ist ohne Freigabe nicht zulässig. |

**C. Was für echten WLAN- und MQTT-Betrieb fehlt**

1. Die drei Dateien (WLAN-Firmware, WICED-Bibliothek, Lizenzdatei) mit Pfad oder Herkunft. Dann kann ich Größen und SHA-256 prüfen, ohne sie in das Repo zu übernehmen.
2. Ein Port-Adapter gegen diese Schnittstelle. Ohne die Dateien kann ich ihn nicht schreiben und nicht prüfen.
3. Eine Freigabe für Flash und Rückweg auf dem Board. Ohne sie gibt es keinen WLAN-Betrieb auf dem Gerät. Das ist die harte Grenze dieser Sitzung.
4. Die Strom-Entscheidung (G-G).
5. Für die Konfiguration über Konsole (Eingabeweg, 2.57 A.1): die RX-Ansteuerung auf dem Ziel, die fehlt. Ich kann die Parser-Logik host-testen, die Ansteuerung nur auf dem Board.

**D. Schutzregeln (eingehalten)**

- Keine Zugangsdaten aus `WLAN-PALIS.pdf` gelesen oder geschrieben. Die Datei wurde nicht geöffnet.
- Keine Herstellerdatei im Repo. Kein Flash, kein Restore, kein ST-LINK- oder SWD-Zugriff.
- `<dienst-A>` (PID `<PID-A>`) und `<dienst-B>` (PID `<PID-B>`) nicht angefasst.
- Release-Abbild `736c657a…` und Restore-Abbild `495b6cf9…` unverändert. Board-Abbild `5b1c0705…` unverändert.
- `LPS22HB`, `NAU88C10`, `STSAFE-A100` unberührt. `E-065` bis Projektende zurückgestellt. Kennwort-Rotation bis nach Projektende vorgemerkt.

**E. Nachtrag: Herstellerdateien gefunden, Größenannahme korrigiert (Stand 2026-12-15)**

- **Herkunft:** `eclipse-threadx/iot-devkit`, Commit `4d8a667098ad…`, `MXChip/AZ3166/lib/wiced_sdk/` (wie in REF-004 dokumentiert). Nur außerhalb des Repos abgelegt. [BEWIESEN]
- **Firmware:** `binary_build/src/43362A2_bin.c`, Datei 995 463 B, SHA-256 `68cebdc6…`. Das C-Array darin hat 213 732 B, SHA-256 der Array-Bytes `bdda2ad3…`. Eine Suche nach der Dateigröße 213 732 B konnte sie deshalb nicht finden. [BEWIESEN]
- **Bibliothek:** `lib/libwiced_sdk_bin.a`, 492 828 B, SHA-256 `7da9d6fc…`. [BEWIESEN]
- **Korrektur der Größe:** Die Bibliothek enthält die Firmware (`43362A2_bin.c.obj`) und die NVRAM-Daten (`wifi_nvram_image`) bereits. `arm-none-eabi-size` ergibt 290 250 B Code und Konstanten, 128 B Daten und 5 736 B BSS. Die bisherige Summe 721 396 B (2.61 E) zählt die Firmware doppelt und rechnet mit der Archivgröße. Sie gilt nicht mehr. ThreadX, NetX Duo und die Anwendung kommen hinzu. [BEWIESEN für die Bibliothek, Gesamtabbild offen]
- **Lizenz:** Das Repo steht unter MIT. Für `wiced_sdk` gibt es keinen eigenen Herstellerlizenztext. G-B ist bei Herkunft, Version und SHA-256 erfüllt, beim Lizenztext offen. [BEWIESEN (Fehlen)]
- **Abhängigkeiten:** Die Bibliothek braucht ThreadX und NetX Duo. [BEWIESEN]

### 2.63 Zugangsdaten, WLAN-Anmeldung, lwIP und MQTT auf dem Host (Stand 2026-12-16)

**Status: gebaut und auf dem Host geprüft. Nicht auf dem Board, nicht im Standardabbild.** Gesamtstand und Grenzen: `HOST_ABSCHLUSS.md`.

| Offener Punkt | Jetzt |
|---|---|
| 2.52 C.1 Eingabeweg | Laborweg entschieden: Konsole ohne Echo (2.58). Auswertung fertig (`firmware/app/config/config_console.c`), Empfang auf dem Board fehlt |
| 2.52 C.2 Speicherort | Sektoren 10 und 11, Ablauf fertig (ADR-07 Nachtrag), Flashzugriff für das Board fehlt |
| 2.52 C.3 Löschen | `loeschen ja` leert beide Kopien. Ein ersetztes Kennwort bleibt nicht in der alten Kopie |
| 2.53, 2.56 Ports für WLAN und MQTT | umgesetzt: `firmware/net/edge_net.c` verbindet Treiber, lwIP und die Automaten |
| 2.62 C.2 Port gegen die WICED-Bibliothek | entfällt. Der eigene Treiber ersetzt die Bibliothek. Firmware und NVRAM des Chips bleiben nötig (Gate G-B) |
| G-F, G-G, Strommessung, Board-Läufe | unverändert offen |

### 2.64 Geräteseite des Netzbetriebs in `phase2.elf`, nur Host (Stand 2026-12-16)

SDIO mit DMA, Flashzugriff, Konsolenempfang, Zufallsgenerator und Anzeige der Sperre sind geschrieben und hinter `EDGE_NET_PORT` (Standard OFF) in `phase2.elf` eingebaut. Beschreibung, Flash-Aufteilung und offene Punkte: `firmware/sys/README.md`.

- **Belegt auf dem Host:** Logik der portablen Teile gegen Simulatoren, reproduzierbarer Bau, unveränderte Abbilder bei ausgeschaltetem Netz-Port.
- **Nicht belegt:** jedes Verhalten auf dem Board. Nicht geflasht.
- **Gates:** G-B unverändert offen, keine Herstellerdatei im Repository oder Abbild. G-F unverändert offen bis zur Messung.
