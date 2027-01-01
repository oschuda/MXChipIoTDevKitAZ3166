# Fragen zum Schaltplan (MXChip AZ3166)

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Die Fragen zu Display, Sensorbus, Tasten und LEDs sind beantwortet, teils durch den Schaltplan, teils am Board. Ergebnisse: [hardware.md](hardware.md). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-15. Zweck: Abgleich der Pin- und Bus-Annahmen im Firmware-Projekt mit dem Schaltplan. Alle Annahmen stammen bisher aus SDK-Quellcode oder Datenblättern, nicht aus dem Schaltplan.

Bitte je Frage antworten mit: Pin/Port (z. B. PB8), Quelle (Schaltplan-Seite, Netzname, Stecker) und ob die Angabe bestätigt ist.

## 1. OLED (SSD1306, 128x64)

1. Welcher Bus-Typ ist das Display angeschlossen: 4-Draht-SPI (Hardware-SPI), Software-SPI über GPIO oder I²C?
2. Welche Pins/Ports tragen die Signale?
   - DC (Data/Command)
   - CS (Chip Select)
   - SCLK (Takt)
   - SDIN (Daten)
   - RST (Reset): Ist RST beschaltet, oder entfällt es (Pull-up/-down, feste Verbindung)?
3. Ist die Zuordnung auf dem Board über einen Stecker oder fest verdrahtet? Bitte Stecker-Bezeichnung und Pinnummern nennen.
4. Der SDK-Header `oled.h` setzt die Pins standardmäßig auf `MICO_GPIO_NONE`. Gibt es eine Board-Konfiguration, die sie setzt, und welche?

## 2. Sensorbus (I²C1 und Sensoren)

5. Sind PB8 (SCL) und PB9 (SDA) die Leitungen von I²C1, die an die Sensoren gehen? Bitte bestätigen oder korrigieren.
6. Welche Taktrate ist auf dem Bus vorgesehen: Standard 100 kHz oder Fast-Mode 400 kHz? Die Dokumentation nennt Fast-Mode, der Mess-Port nutzt 100 kHz. Die Frage ist offen, bis der Schaltplan oder der Sensorbus-Aufbau das festlegt.
7. Welche Sensoren hängen tatsächlich am Bus?
   - HTS221 (Temperatur/Feuchte): 7-Bit-Adresse 0x5F nach Datenblatt
   - LSM6DSL (Beschleunigung/Gyro): 0x6A
   - LIS2MDL (Magnetfeld): 0x1E
   - LPS22HB (Druck): 0x5C. Für Phase 2 nicht eingebunden, nur zur Vollständigkeit.
   - NAU88C10 (Audio-Codec): 0x1A
8. Wie sind die Adress-Pins der Sensoren beschaltet (SA0, SDO, SA1 o. ä.)? Gibt es Pull-up/-down, die die Adresse festlegen?
9. Gibt es eine Abweichung zwischen SDK-Quellcode (Adressen, Pins) und Schaltplan? Falls ja, bitte benennen.

## 3. Pin-Abgrenzung und Kollisionen

10. D5 / PC13 ist als Benutzer-LED (LED3) belegt. Bestätigt der Schaltplan diese Zuordnung, und ist PC13 damit für andere Funktionen gesperrt?
11. D7 bzw. der WLAN-Pfad (WICED): Welche Pins belegt der WLAN-Chip? Gibt es Leitungen, die mit OLED, Sensorbus oder Benutzer-LED kollidieren?
12. D4 (PB10) und D14/D15 (PB9/PB8): Sind diese Pins frei oder anderweitig belegt (Audio, Taster, Erweiterungsstecker)?
13. Gibt es weitere Leitungen, die mit der Firmware-Planung kollidieren könnten, etwa USB, UART-Konsole oder ST-LINK-SWD?

## 4. Abschluss

14. Gibt es eine Revision des Boards, zu der diese Angaben gelten? Bitte Revision und Datum des Schaltplans nennen.

Nicht Teil dieser Fragen: Flash, Freigaben und Eingriffe am Board sind davon getrennt zu behandeln. Bis die Antworten vorliegen, bleiben `ssd1306_port.h` und die Produktions-Port-Schicht offen.

## 5. Vorläufige Antworten aus dem Pinout-Blatt (Stand 2026-12-15)

Quelle: `docs/quellen/pdf/az3166-pin-breakout.pdf`, SHA-256 `e66753e92494a1b167951b843098d25e4e5b6c8f1717ac04e9335f528cc8e5b7`. Das Blatt zeigt Stiftleiste, STM32-Pin, AZ3166-Funktion (Spalte „Reserved“) und Erweiterung. Es ist **kein Schaltplan**. Netznamen, Schaltplanseiten, Strap-/Pull-Widerstände und Stecker-Zuordnung fehlen darin. Die Angaben sind daher als „Pinout-Blatt, Schaltplan offen“ zu führen.

| Frage | Pinout-Blatt (Pin, STM32-Pin, Funktion) | Status |
|---|---|---|
| 5 (PB8/PB9 = I2C1) | Pin 33 PB8 „I2C1_SCL“, Pin 34 PB9 „I2C1_SDA“ | Pinout bestätigt, Schaltplan offen |
| 10 (PC13 = Benutzer-LED) | Pin 14 PC13 „User LED“ | Pinout bestätigt, Schaltplan offen. Hinweis: Die Layout-Ausgabe nennt „LED2“, das SDK „LED3“. Die Bezeichnung ist vor der Dokumentation zu klären. |
| 12 (PB10 frei?) | Pin 15 PB10 „IR LED“ | **Nicht frei.** PB10 ist die IR-LED. Der SDK-Verweis D4 = PB10 steht damit in Konflikt, und eine Nutzung von PB10 für den LSM6DSL-Interrupt wäre eine Kollision. Muss im Schaltplan bestätigt werden. |
| 11 (WLAN, D7) | Pin 18 PB2 „Wi-Fi LED“ | Nur die LED ist benannt. Der WLAN-Chip-Pinsatz (WICED) fehlt. |
| 13 (UART/Debug) | Pin 11 PB6 „GPIO/UART_TXD“, Pin 19 PB7 „GPIO/UART_RXD“ | Pinout zeigt die Konsolen-UART auf PB6/PB7. Ein zweiter UART für E-071 ist damit nicht frei. |
| 3, 12, 13 (weitere belegte Pins) | PA4 „Button A“ (Pin 7), PA10 „Button B“ (Pin 17), PB4 „Red LED“ (Pin 8), PB3 „Green LED“ (Pin 9), PC7 „Blue LED“ (Pin 16), PA5 „GPIO/ADC“ (Pin 6), PB0 „GPIO/ADC“ (Pin 2), PB13–PB15, PC6 „I2S“ (Pins 23–26) | Belegt. Die Pins sind für die Firmware-Planung als gesperrt zu führen. |
| 1–4 (OLED: Bus-Typ, DC, CS, SCLK, SDIN, RST, Stecker) | nicht enthalten | offen |
| 6–9 (Taktrate, Sensoradressen, Strap-Pins, Abweichungen) | nicht enthalten | offen |
| 14 (Revision, Datum) | nicht enthalten | offen |

**Ergebnis für die Port-Schichten:**
- I²C1 auf PB8/PB9 ist durch das Pinout-Blatt gestützt, nicht durch den Schaltplan. `docs/hardware.md` bleibt bis zum Schaltplanabgleich unverändert.
- OLED-Pins bleiben unbelegt. `ssd1306_port.h` bleibt offen.
- PB10 (D4) ist durch die IR-LED belegt. Die SDK-Annahme D4 = PB10 für den LSM6DSL-Interrupt braucht eine Prüfung, bevor ein Port darauf aufbaut.
- PB6/PB7 sind die Konsolen-UART. Die Diagnosekanäle aus E-071 (zweiter UART) sind damit nicht ohne Weiteres frei.

## 6. Auswertung der Schaltplan-Blätter EVK3166MS (Textextraktion)

Quellen (Projektroot, nur Text ausgewertet, keine Bildprüfung):
- `docs/quellen/pdf/[DFR0512]EVK3166MS_SCH_1.pdf`, SHA-256 `5add2ed878e9cde975a96e15c1c8ccf7d0d145cbbb32dc3044d8437ec837cd06` (MCU, USB, DAP-Link, Stiftleiste P1)
- `docs/quellen/pdf/[DFR0512]EVK3166MS_SCH_2.pdf`, SHA-256 `20bf85d35931c89d7b640a343b554e723478fa9a3eab542909e274d2a1c87119` (Audio-Codec NAU88C10, WLAN-Modul EMW3166, OLED, IR, Lautsprecher)
- `docs/quellen/pdf/[DFR0512]EVK3166MS_SCH_3.pdf`, SHA-256 `4748b962010df053057be291cd42f869a5a3cfed9def141f60dededd54ca5f6a` (Sensoren, Sicherheitschip, LEDs, Tasten)

Titelblock: EVK3166MS, Version V0.1, Datum 2017-04-01, 3 Blätter, Shanghai MXCHIP Info Tech.

**Wichtig: Die Auswertung beruht auf Netznamen im Text. Verbindungen (Drähte) und Pegel (Pull-up/-down) sind darin nicht sichtbar. Jede Zuordnung braucht eine Sichtprüfung der Blätter.**

### 6.1 Widersprüche zur Projektannahme (vor jeder Umsetzung klären)

1. **MCU-Typ:** Blatt 1 nennt die Haupt-MCU `STM32F103CBT6` (U1, mit einem Block „DAP Link“). Das Projekt und die Herstellerangaben nennen `STM32F412RG` für den AZ3166. Es ist nicht belegt, ob dieses Blatt den Zielprozessor des Projekts zeigt. Möglich ist, dass der F103 nur der Debugger ist und der F412 im WLAN-/Modul-Teil liegt. Das ist durch das Blatt nicht geklärt und blockiert die Pin-Übernahme.
2. **Benutzer-LED:** Der Schaltplan nennt `PC13/LED2` und `PC0/LED3`. Der SDK-Verweis (LED3 = PC13) und das Pinout-Blatt (PC13 = User LED) passen dazu nicht. Die Bezeichnung LED3 zeigt auf PC0.
3. **OLED-Schnittstelle:** Am OLED-Anschluss liegen D0–D7, R/W, E/RD, D/C, CS, RESET und BS0–BS2. Das sieht nach einem parallelen 8-Bit-Bus aus, nicht nach 4-Draht-SPI. Die Projektannahme (DC, CS, SCLK, SDIN) ist damit unsicher. Die MCU-seitigen Pins zu den Leitungen sind im Text nicht zugeordnet.

### 6.2 Antworten zu den 14 Fragen

| Frage | Befund aus dem Schaltplan | Status |
|---|---|---|
| 1 (OLED-Bus-Typ) | Parallelbus-Signale (D0–D7, E/RD, R/W, D/C, CS, RESET, BS0–BS2) am OLED-Anschluss. Bus-Modus über BS0–BS2 nicht gelesen. | Verdacht Parallelbus, offen |
| 2 (OLED-Pins) | Nur Anschlussseite bekannt. MCU-Netze für D/C, CS, RESET nicht zugeordnet. SCLK und SDIN in diesem OLED-Bild nicht vorhanden. | offen |
| 3 (Stecker) | OLED als eigener Anschlussblock (PIOLED01–30, `COOLED`). Stecker-Nummern nicht eindeutig. | offen |
| 4 (`MICO_GPIO_NONE`) | nicht geprüft, kein Blatt betrifft das SDK-Header | offen |
| 5 (PB8/PB9 = I2C1) | Netznamen `PB8/I2C1_SCL`, `PB9/I2C1_SDA` auf allen drei Blättern. Verbraucher: NAU88C10 (Blatt 2), HTS221, LPS22HB, LSM6DSL, LIS2MDL, STSAFE-A100 (Blatt 3). | auf Netzebene bestätigt, MCU-Zuordnung in Blatt 1 siehe 6.1, Punkt 1 |
| 6 (Taktrate) | im Schaltplan nicht angegeben. Pull-ups R34/R35/R36/R37 (je 10 kΩ) vorhanden, die Netzzuordnung im Text nicht eindeutig. | offen |
| 7 (Sensoren am Bus) | bestückt: HTS221 (U7), LSM6DSL (U4), LIS2MDL (U5), LPS22HB (U6), NAU88C10 (U3, Audio), STSAFE-A100 (U8, Sicherheitschip, im Projekt nicht vorgesehen). | bestätigt (Bestückung), Adressen offen |
| 8 (Adress-Pins) | SDO/SA0-Pins vorhanden (LSM6DSL, LPS22HB, HTS221). Pegel (GND/VDD) im Text nicht erkennbar. | offen |
| 9 (Abweichungen) | siehe 6.1 (MCU-Typ, LED-Bezeichnung, OLED-Bus). STSAFE-A100 auf dem Bus ist im Projekt nicht berücksichtigt. | Abweichungen benannt |
| 10 (PC13 / LED) | `PC13/LED2` (Netz `LED2`). `PC0/LED3`. | LED2 = PC13 bestätigt, LED3-Zuordnung widerspricht SDK |
| 11 (WLAN, D7) | WLAN-Modul EMW3166 mit eigener Pinliste (u. a. PB2 LED1, PB6/PB7 Host-UART, PB10 IR, PC6/PC7 Debug-UART, PA12 BOOT, PB0 STATUS, PA15 ELink). D7 als Netzname nicht gefunden. | Modul-Pinliste gelesen, D7-Zuordnung offen |
| 12 (PB10 / D4, D14/D15) | `PB10/IR`: IR-LED D6 über Q1 (S8050). PB8/PB9 wie Frage 5. | PB10 belegt (IR), bestätigt |
| 13 (UART, USB, SWD) | Host-UART `PB6/USER_TXD`, `PB7/USER_RXD`. Debug-UART `PA11/DBG_TXD`, `PA12/DBG_RXD` am DAP-Link. SWD `SWDIO`, `SWCLK`. | belegt, bestätigt auf Netzebene |
| 14 (Revision, Datum) | EVK3166MS, V0.1, 2017-04-01, 3 Blätter | bestätigt, Gültigkeit für das Projektboard offen |

### 6.3 Weitere Befunde
- Die Sensoren sind auf dem Blatt 3 einzeln bestückt, der Projektstatus (LPS22HB nicht eingebunden) bleibt davon unberührt.
- Der Sicherheitschip STSAFE-A100 hängt am selben I²C1-Bus. Adresse und Zugriff sind im Projekt nicht geregelt. Das ist vor dem Bus-Port zu klären.
- Die RGB-LED läuft über PWM1 (PB3), PWM2 (PB4), PWM3 (PC7). Das deckt sich mit dem Pinout-Blatt.

### 6.4 Konsequenz
- `docs/hardware.md` wird **noch nicht** geändert. Vor dem Nachziehen braucht es: (a) die Bildprüfung der drei Blätter, (b) die Klärung MCU F103 gegen F412, (c) die LED2/LED3-Zuordnung, (d) die OLED-Busart.
- Der I²C1-Mess-Port (PB8/PB9) ist auf Netzebene bestätigt. Für den Produktionsport fehlt die Klärung unter (b).
- `ssd1306_port.h` bleibt offen. Die Busart ist durch den Parallel-Verdacht unbestätigt.

### 6.5 Prüfung eingefügter Antwort-Entwürfe (Stand 2026-12-15)

Ein Antwort-Entwurf wurde gegen die Schaltplan-Texte geprüft. Nur Aussagen mit Netzbeleg gelten als bestätigt. Aussagen aus Zephyr-Device-Trees oder aus Annahmen gelten nicht als Schaltplanbeleg. Zephyr wurde in dieser Prüfung nicht abgerufen.

| Aussage im Entwurf | Prüfung im Schaltplan-Text | Ergebnis |
|---|---|---|
| OLED ist I²C, nicht SPI oder parallel | Am OLED-Anschluss liegen D0–D7, R/W, E/RD, D/C, CS, RESET, BS0–BS2. Die BS-Verdrahtung steht nicht im Text. | **nicht bestätigt**. Bleibt offen, bis die BS-Pins und D0–D7 im Bild geprüft sind |
| OLED-Reset an PA8 | PA8 erscheint nur als Pin-Eintrag (Blatt 1), ohne Netznamen. Ein RST-Netz zu PA8 fehlt. | **nicht belegt** |
| OLED-Adresse 0x3C | nicht im Schaltplan | **nicht belegt** (Quelle wäre Zephyr oder Datenblatt) |
| I²C-Takt 400 kHz (Fast-Mode) | nicht im Schaltplan. Die Angabe stammt aus Zephyr. | **nicht belegt** |
| Applikations-MCU ist STM32F412 im EMW3166-Modul | Das Wort F412 kommt im Schaltplan nicht vor. Die MCU-Angabe auf Blatt 1 ist F103. | **nicht belegt, Widerspruch zu 6.1, Punkt 1** |
| LED3 = PA15 | PC0 trägt den Netznamen LED3 (Blatt 1 und 2). PA15 ist `ELink` (Blatt 2). | **falsch** |
| PC13 = User LED, LED2 | PC13 trägt den Netznamen LED2 (Blatt 1, 2, 3). | **Netzbeleg für LED2**, die Bezeichnung „User LED“ aus dem Pinout bleibt offen |
| I²C1 PB8/PB9 auf Sensoren und NAU88C10 | Netznamen auf allen drei Blättern | **bestätigt auf Netzebene** |
| PB10 = IR-LED | Netzname `PB10/IR` mit D6 (Blatt 2) | **bestätigt** |
| PB6/PB7 Host-UART, PA11/PA12 Debug-UART, SWD | Netznamen vorhanden | **bestätigt auf Netzebene** |
| Revision V0.1, 2017-04-01 | Titelblock | **bestätigt** |
| Pull-ups R34/R35 (10 kΩ) auf dem Bus | Netzzuordnung nicht eindeutig | **offen** |

**Konsequenz:**
- `ssd1306_port.h` bleibt offen. Ein Entwurf mit I²C, PA8-Reset und Adresse 0x3C ist nicht belegt.
- Der Mess-Port (PB8/PB9, 100 kHz) bleibt ein Mess-Port. Die Taktrate ist offen.
- Für die Klärung braucht es die Bildprüfung der Blätter, vor allem der OLED-Block mit BS0–BS2 und D0–D7 sowie die RST-Verbindung.

### 6.6 Sichtprüfung der Blätter (Bild, Stand 2026-12-15)

Die Blätter wurden mit Poppler (`pdftoppm`, 300 dpi, Ausschnitte) gerendert und am Bild geprüft. Die Ablesung ist Sichtprüfung und ersetzt keine Freigabe durch die Person mit Schaltplan-Zugriff.

**OLED-Block (Blatt 2):**
- `D0` (Pin 18) an `PB8/I2C1_SCL`. `D1` (Pin 19) an `PB9/I2C1_SDA`. `D2` (Pin 20) am SDA-Netz.
- `D3`–`D7`, `D/C`, `R/W`, `E/RD` und `CS` liegen am Massenetz.
- `BS0` (Pin 10) und `BS2` (Pin 12) an GND, `BS1` (Pin 11) an VDD. Die Stufe BS2..BS0 = 010 gilt nach diesem Bild. Welcher Modus das ist, steht im Datenblatt des Controllers. Das Datenblatt liegt nicht vor.
- `RESET` (Pin 14) am Netz `RESET`, also am MCU-Reset. Das ist kein eigener GPIO. Die Annahme „PA8 als Reset“ ist damit **widerlegt**.
- Ergebnis: Die Verdrahtung spricht für I²C (D0 = SCL, D1 = SDA). Der Modus ist über BS und das Controller-Datenblatt zu bestätigen. Die I²C-Adresse steht nicht auf dem Blatt.

**Sensoren (Blatt 3):**
- LSM6DSL (U4): `SDO/SA0` (Pin 1) an GND. Adresse 0x6A bestätigt. `CS` (Pin 12) an VDD (I²C-Modus).
- LIS2MDL (U5): feste Adresse 0x1E. `CS` (Pin 3) an VDD (I²C-Modus).
- LPS22HB (U6): `SDO/SA0` (Pin 5) an GND. Adresse 0x5C bestätigt. `CS` (Pin 6) an VDD (I²C-Modus). Der Sensor ist bestückt, im Projekt nicht eingebunden.
- HTS221 (U7): feste Adresse 0x5F. `CS` (Pin 6) an VDD (I²C-Modus).
- STSAFE-A100 (U8): am Bus, `RESET` am MCU-Reset-Netz. Die Adresse steht nicht auf dem Blatt.
- Pull-ups `R34` und `R35` (je 10 kΩ) liegen zwischen VDD und SCL/SDA des I²C1-Bus. Das ist die Pull-up-Beschaltung. Die Taktrate steht nicht auf dem Blatt.

**LEDs (Blatt 3, Block LEDs):**
- `PB2/LED1` an grüne LED D3.
- `PC0/LED3` an blaue LED D4.
- `PC13/LED2` an gelbe LED D5.
- Ergebnis: Die Benutzer-LED mit PC13 heißt auf dem Schaltplan **LED2**. Die SDK-Angabe „LED3 = PC13“ ist **falsch**. LED3 liegt an PC0.

**Tasten (Blatt 3, Block KEYs):**
- `PB0/KEY2` (K2) und `PA10/KEY3` (K3).
- Das Pinout-Blatt nennt `Button A` = PA4. Der Schaltplan zeigt für den Taster am PB0-Netz `KEY2`. PA4 liegt laut Schaltplan am ADC2-Netz. Das **widerspricht dem Pinout-Blatt**. Button B = PA10 stimmt.

**MCU-Frage (Blatt 1):**
- Der STM32F103CBT6 (U1) sitzt im Block „DAP Link“ mit eigenem USB (mUSB), SWD-Header P2 und 8-MHz-Quarz. Das ist der **Debugger**, nicht der Zielprozessor.
- Der Zielprozessor liegt im EMW3166-Modul (Blatt 2). Auf den Blättern steht sein Typ nicht. Die Angabe „STM32F412RG“ ist damit **nicht durch den Schaltplan belegt** und auch nicht widerlegt.

**Korrekturen zu 6.1 und 6.5:**
- 6.1 Punkt 1 (MCU-Typ): Der F103 ist der Debugger. Der Widerspruch löst sich damit auf. Der Typ des Zielprozessors bleibt offen.
- 6.1 Punkt 2 (LED): Bestätigt als Widerspruch. `PC13` = LED2 (gelb), `PC0` = LED3 (blau).
- 6.5 „PA8 als Reset“: widerlegt (siehe OLED).
- 6.5 „LED3 = PA15“: falsch. LED3 = PC0. PA15 ist ELink.

**Offene Punkte nach Bildprüfung:**
- OLED-Betriebsmodus: BS-Stufe im Controller-Datenblatt bestätigen. OLED-I²C-Adresse bestimmen (Datenblatt).
- Typ des Zielprozessors im EMW3166-Modul (Modul-Datenblatt oder Modul-Pinliste).
- Taste A (PA4 im Pinout gegen PB0/KEY2 im Schaltplan) klären.
- Taktrate des Bus (Fast-Mode oder 100 kHz) ist nicht auf dem Blatt. Vorgabe offen.

### 6.7 Prüfung des Datenblatts LIS3MDL gegen den Treiber LIS2MDL (Stand 2026-12-15)

Geprüft: das LIS3MDL-Datenblatt (SHA-256 `25a64d1f…`, inzwischen gelöscht) gegen `firmware/third_party/st-mems/lis2mdl_reg.h/.c` und die Mess-Konstante in `tests/measure/sensor_bus_i2c1_meas.c`.

| Merkmal | LIS3MDL (Datenblatt) | LIS2MDL (Treiber im Repo, Schaltplan-Label U5) |
|---|---|---|
| I²C-Adresse 7 Bit | 0x1C oder 0x1E (SDO/SA1) | 0x1E (8 Bit 0x3D) |
| WHO_AM_I-Register | 0x0F, Wert 0x3D | 0x4F, Wert 0x40 |
| Steuerregister CFG_REG_A | CTRL_REG1 bei 0x20 | `LIS2MDL_CFG_REG_A` bei 0x60 |
| Registerlayout | anders | anders |

**Ergebnis:**
- Der Treiber im Repo ist für den **LIS2MDL** geschrieben. Er ist **nicht** für den LIS3MDL geeignet. Die Register und das WHO_AM_I unterscheiden sich.
- Das Datenblatt im Projekt ist für den **LIS3MDL**. Der Schaltplan (Blatt 3, U5) und das Bild des Bausteins nennen den **LIS2MDL**. Das Datenblatt beschreibt also nicht den verbauten Baustein.
- Die Adresse 0x1E in der Mess-Konstante stimmt mit dem LIS2MDL überein. Der LIS3MDL hat sie ebenfalls als möglichen Wert, aber mit anderem Registerlayout.
- Der Schaltplan nennt nur das Label. Ein Label ist kein Bauteilnachweis. Ob der Baustein wirklich ein LIS2MDL ist, zeigt erst das WHO_AM_I am Board: 0x40 für LIS2MDL, 0x3D für LIS3MDL. Dieser Test braucht Hardware und ist **nicht** Teil dieser statischen Prüfung.

**Konsequenz:**
- Das LIS2MDL-Datenblatt fehlt im Projekt. Es sollte besorgt und mit Herkunftsnachweis unter `docs/quellen/pdf/` abgelegt werden.
- Der LIS3MDL-Eintrag im Quellenverzeichnis ist als **falsches Datenblatt** zu kennzeichnen oder zu entfernen. Das entscheidet die Person, die das Projekt pflegt.
- Der Treiber bleibt unverändert. Eine Umstellung auf LIS3MDL wäre nur bei nachgewiesenem Bauteil nötig und ist nicht vorgesehen.

**Nachtrag LIS2MDL-Datenblatt (2026-12-15):**
- Datei: `docs/quellen/pdf/LIS2MDL.pdf`, SHA-256 `53d3461a5c8064ab94bc2da9c76a17b117a241055fb7ab59b4220f40f1666566`, 1 954 461 Byte.
- Herkunft: `https://www.st.com/resource/en/datasheet/lis2mdl.pdf` (STMicroelectronics, Abruf 2026-12-15).
- Inhalt bestätigt: Titel LIS2MDL, WHO_AM_I-Register bei 4Fh. Der Treiber im Repo passt zu diesem Datenblatt.
- Dokument: DS12144 Rev. 6. Slave-Adresse `0011110b` (0x1E). WHO_AM_I `0100 0000` (0x40). Beides stimmt mit dem Treiber `lis2mdl_reg` überein.
- Das Board ist damit noch nicht geprüft. Der Nachweis, dass der verbaute Baustein ein LIS2MDL ist, braucht den WHO_AM_I-Lesetest am Board (Hardware, eigene Freigabe).
