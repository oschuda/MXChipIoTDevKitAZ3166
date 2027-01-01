# Hardware

Stand 2027-01-01, Firmware 0.13.0. Alle Aussagen mit Status. Wo Schaltplan und Board sich widersprechen, gilt die Messung am Board.

## 1. Rechner zum Bauen und Prüfen

Raspberry Pi Compute Module 4, Ubuntu 25.04 (64 Bit, `aarch64`), 8 GB RAM. Er baut das Abbild, führt die Host-Tests aus und betreibt den Testbroker. Werkzeugversionen: [abhaengigkeiten.md](abhaengigkeiten.md), Abschnitt 3. Das Board hängt per USB an einem Windows-PC.

Bis Dezember 2026 diente ein Raspberry Pi 3B+ als Entwicklungsrechner. Seine Inventur steht im Anhang.

## 2. MXChip AZ3166 (Zielboard)

| Komponente | Angabe | Status |
|---|---|---|
| MCU | STM32F412RG, ARM Cortex-M4F. Takt widersprüchlich: 96 MHz (Zephyr-Doku), 100 MHz (CNX Software). **Die Firmware läuft mit 16 MHz (interner Takt HSI)**, die PLL ist nicht eingeschaltet. Auf den Schaltplan-Blättern kommt F412 nicht vor. Der dort gezeigte STM32F103 ist der Debugger (Block „DAP Link“), siehe Abschnitt 7 | [PLAUSIBEL] |
| SRAM | 256 KB ab 0x20000000 (RM0402 Rev 7, 2.3; E-062) | [BEWIESEN] als Dokumentaussage |
| Internes Flash | 1 MB ab `0x08000000`. Aufteilung: [firmware/sys/README.md](../firmware/sys/README.md) | [BEWIESEN] am Board (Abzug über 1 048 576 Byte) |
| WLAN-Modul | **EMW3166** (MXCHIP, 802.11 b/g/n). Funkchip BCM43362 an SDIO mit 4 Datenleitungen, Reset an PA9. TCP/IP und WPA2-Anmeldung laufen auf dem Prozessor, der Chip übernimmt nur Funk und Verschlüsselung | [BEWIESEN] am Board (E-080) |
| Temperatur/Feuchte | HTS221 (U7), Schaltplan Blatt 3 | [BEWIESEN] Bestückung (Sichtprüfung) |
| Druck | LPS22HB (U6), ab Firmware 0.12.0 in Benutzung | [BEWIESEN] Bestückung (Sichtprüfung) |
| Beschleunigung/Gyro | LSM6DSL (U4), Schaltplan Blatt 3 | [BEWIESEN] Bestückung (Sichtprüfung) |
| Magnetometer | LIS2MDL (U5), Schaltplan-Label. Datenblatt DS12144 Rev. 6 passt zum Treiber. Der Baustein am Board ist per WHO_AM_I-Lesetest noch nicht bestätigt | [PLAUSIBEL] Label und Datenblatt, Board offen |
| Audio-Codec | NAU88C10 | [PLAUSIBEL] (Projektvorgabe) |
| Mikrofonpfad | Analoges Mikrofon am Codec NAU88C10 (Eingänge MIC+ und MIC−, Speisung aus MICBIAS), Schaltplan Blatt 2. Die Daten kommen über I²S2 | [BEWIESEN] Netzebene, am Board nicht geprüft |
| Display | 128 × 64 OLED an I²C1, Adresse 0x3C. Der eigene Treiber für den SSD1306 arbeitet damit | [BEWIESEN] am Board |
| Onboard-Debugger / Flashweg | ST-LINK/V2.1 mit Laufwerk und serieller Schnittstelle. Aufspielen durch Kopieren von `phase2.bin` auf das Laufwerk oder über SWD | [BEWIESEN] am Board |
| Externer Flash | an QUADSPI: CS PC11, Takt PB1, Daten PA6, PA7, PC4, PC5. Enthält ab Werk eine Firmware des WLAN-Chips. Die Firmware liest ihn nur | [BEWIESEN] am Board (E-089), Größe 2 MB nur laut Datenblatt |

## 3. Offene Hardwarefragen

- Ist das Magnetometer wirklich ein LIS2MDL? Es antwortet unter 0x1E und liefert Werte, seine Kennung (WHO_AM_I) wertet die Firmware nicht aus.
- Wie gut stimmt die Helligkeit der drei Farben der RGB-LED? Blau und Orange erscheinen am Board richtig, damit passt die Zuordnung der Pins.
- Mikrofon, Audio-Codec, Infrarot-LED und Sicherheitschip sind nicht in Betrieb.

## 5. Pinbelegung (aus Zephyr-Board-Definition, REF-001)

Quelle: Zephyr `az3166_iotdevkit.dts` (Apache-2.0). Status: [BEWIESEN] als Quellenaussage, [PLAUSIBEL] für die Hardware bis zum Schaltplan-Abgleich.

| Funktion | Pin / Bus | Gerät / Adresse | Status |
|---|---|---|---|
| Konsole (UART) | USART6, TX PA11, RX PA12, AF8, 115200 Bd (REF-013) | Verdrahtung zum ST-LINK-VCP `/dev/ttyACM0` laut Zephyr-Doku (REF-014) | [BEWIESEN] Pins und AF8 (Quellcode), [PLAUSIBEL] Verdrahtung |
| UART1 (nicht benutzt) | TX PB6, RX PB7, 115200 Bd | Verwendung offen | [PLAUSIBEL] |
| I²C1 | SCL PB8, SDA PB9. Im Betrieb 100 kHz, Fast-Mode laut Quelle rechts | Sensorbus (siehe unten) | [BEWIESEN] als SDK-Quellenaussage: `PinNames.h` (`I2C_SCL = MBED_GPIO_17 = PB_8`, `I2C_SDA = MBED_GPIO_18 = PB_9`), `BoardInit.ino` (`DevI2C(D14, D15)`, `D14 = MBED_GPIO_18`, `D15 = MBED_GPIO_17`). Schaltplan-Sichtprüfung (Abschnitt 7): Netzebene bestätigt. Die Firmware betreibt den Bus mit 100 kHz, alle Sensoren und das Display antworten [BEWIESEN] am Board. |
| – Sensorbus, Zuordnung | Arduino-Sample `BoardInit.ino` hängt LSM6DSL am externen I²C (`DevI2C(D14, D15)`) mit `D4` und `D5` | `D4 = PB_10`: auf dem Schaltplan **IR-LED** (Widerspruch, siehe Abschnitt 7). `D5 = PC_13`: auf dem Schaltplan **LED2**. Die SDK-Angabe „LED3“ für PC_13 ist **falsch**, LED3 liegt an PC0. | [WIDERSPRUCH] zum Schaltplan. Die Sensorbelegung ist in Abschnitt 7 beschrieben. |
| – LIS2MDL (Magnetometer) | I²C 0x1E | | [PLAUSIBEL], siehe Zeile Magnetometer |
| – SSD1306 (OLED 128 × 64) | Schaltplan (Blatt 2): D0 an PB8/I2C1_SCL, D1 an PB9/I2C1_SDA, RESET am MCU-Reset (kein GPIO), D2 am SDA-Netz, übrige Datenleitungen und D/C, CS, R/W, E/RD am Massenetz. BS0 und BS2 an GND, BS1 an VDD. Nach Datenblatt SSD1306 Rev 1.1, Tabelle 7-1 (`docs/quellen/pdf/SSD1306.pdf`, S. 14), ist BS0=0, BS1=1, BS2=0 der I²C-Modus. I²C-Adresse 0x3C, weil SA0 (D/C#) an GND liegt. Bus und Pins damit belegt, siehe Abschnitt 7. `oled.h` (VGM128064, MXCHIP) nutzt 4-Draht-GPIO über die Makros `OLED_SPI_DC`, `OLED_SPI_CS`, `OLED_SPI_SCK`, `OLED_SPI_DIN`. Deren Vorgabe ist `MICO_GPIO_NONE`, die Zuordnung steht nicht im SDK-Ausschnitt (geprüft: `mico_board.h`, `mico_board_conf.h`, `PinNames.h`, `PeripheralPins_Extra.h`, `objects.h`, `pins_arduino.h`, `OledDisplay.cpp`). `RST` ist in `oled.h` leer (`OLED_RST_Clr()` ohne Befehl). Die frühere Angabe „I²C 0x3C, Reset PA8“ stammt aus dem Upstream-Beispiel und ist nicht belegt. | | [BEWIESEN] Sichtprüfung Schaltplan + Datenblatt (Bus I²C, Adresse 0x3C). Die Zuordnung zu `oled.h` (SPI-Makros) ist damit obsolet. Die Port-Schicht muss I²C nutzen. |
| – LPS22HB (Druck) | I²C 0x5C, SA0 an GND (Schaltplan Blatt 3) | | [BEWIESEN] Sichtprüfung Schaltplan, Adresse über Pin-Beschaltung. Ab Firmware 0.12.0 eingebunden. |
| – HTS221 (Temperatur, Feuchte) | I²C 0x5F, feste Adresse, CS an VDD (Schaltplan Blatt 3) | | [BEWIESEN] Sichtprüfung Schaltplan |
| – LSM6DSL (Beschleunigung, Gyro) | I²C 0x6A, SA0 an GND, CS an VDD (Schaltplan Blatt 3) | | [BEWIESEN] Sichtprüfung Schaltplan |
| I²S2 (Zephyr führt es als `spi1`) | WS PB12, CK PB13, SD PB15, ext_SD PB14, MCLK PC6 | NAU88C10 (Audio-Codec), REF-007 | [BEWIESEN] als Quellenaussage |
| NAU88C10 (Audio-Codec), I²C | Adresse 7-Bit `0x1A` (8-Bit W `0x34`, R `0x35`), Bus I²C1 | `microsoft/devkit-sdk`, REF-007 | [BEWIESEN] als Quellenaussage |
| Digitalmikrofon MP34DT01 (PDM) | **Auf dem AZ3166 nicht vorhanden.** **Berichtigt 2026-12-31:** Die Angabe (PC2, PB1, DFSDM1) stammt aus einer Datei für das Entwicklungsboard STM32F412G-Discovery von ST, die im DevKit-SDK beiliegt. PB1 ist hier nur der Takt des externen Flash | | [BEWIESEN] Schaltplan Blatt 2 |
| WLAN-Chip (EMW3166) | SDIO mit 4 Datenleitungen und DMA, Reset PA9 | `sys_sdio_stm32.c` | [BEWIESEN] am Board (E-080) |
| LED Grün | PB3 (PWM1, Schaltplan RGB-Block) | | [BEWIESEN] Sichtprüfung Schaltplan |
| LED Rot | PB4 (PWM2, Schaltplan RGB-Block) | | [BEWIESEN] Sichtprüfung Schaltplan |
| LED Blau | PC7 (PWM3, Schaltplan RGB-Block) | | [BEWIESEN] Sichtprüfung Schaltplan |
| LED Wi-Fi | PB2 (Schaltplan „LED1“, grün D3), ab Firmware 0.14.0 WLAN-Anzeige | | [BEWIESEN] Sichtprüfung Schaltplan |
| LED Azure | PC0 (Schaltplan „LED3“, blau D4), leuchtet bei hohem Pegel, ab Firmware 0.14.0 MQTT-Anzeige. Die SDK-Angabe PA15 ist falsch, dort liegt **ELink** | | [BEWIESEN] am Board, 2027-01-01 |
| LED User | PC13 (Schaltplan „LED2“, gelb D5) | | [BEWIESEN] Sichtprüfung Schaltplan. Die frühere Angabe „LED3“ ist falsch. |
| Taster A | **PA4**, aktiv low. Am Board gemessen (2026-12-31): Beim Drücken geht PA4 auf 0, PB0 bleibt auf 1. Das Pinout-Blatt stimmt, der Schaltplan (PB0/KEY2, K2) nicht ([sensoren-tasten.md](sensoren-tasten.md)) | | [BEWIESEN] am Board |
| Taster B | PA10, aktiv low, Pull-up | | [BEWIESEN] am Board (2026-12-31) |
| PWM-LEDs | TIM3 CH1 (PB4, rot), TIM2 CH2 (PB3, grün), TIM3 CH2 (PC7, blau) | Ab Firmware 0.5.0 als PWM in Benutzung, siehe [leds.md](leds.md). PB3 und PB4 sind nach dem Reset JTAG-Pins, SWD bleibt frei. | [BEWIESEN] im Registermodell, Polarität und Farbzuordnung am Board offen |
| Taktbaum | Zephyr: HSE 26 MHz, PLL M=13 N=96 P=2, 96 MHz. **Unsere Firmware: HSI 16 MHz ohne PLL** | | [BEWIESEN] als Quellenaussage und im Quelltext |
| Flash | Ursprung 0x08000000, 1024 KB (Referenz-Linker, REF-012) | | [BEWIESEN] als Quellenaussage |
| SRAM | 256 KB laut RM0402; der Linker nutzt vorerst 128 KB (wie Referenz-Linker, REF-012). Obere 128 KB ungetestet | | [BEWIESEN] (RM0402), Board [UNBEKANNT] |
| CCMRAM | Der Referenz-Linker nennt 64 KB ab 0x10000000. Das RM0402 kennt für den F412 kein CCM. Nicht verwenden | | Widerspruch, gilt als nicht vorhanden |
| RTC | LSI | | [PLAUSIBEL] |

## 7. Schaltplan-Sichtprüfung (Stand 2026-12-15)

**Beleggrad:** Die Angaben stammen aus der Sichtprüfung der Schaltplan-Bilder `docs/quellen/pdf/[DFR0512]EVK3166MS_SCH_1/2/3.pdf` (Titel EVK3166MS, V0.1, 2017-04-01). Die Sichtprüfung ersetzt keine Prüfung am Board. Vor Ort hat niemand Zugriff auf einen separaten Schaltplan. Die Angaben sind daher als Sichtbefund mit Quelle markiert.

**Blattübersicht:**
- Blatt 1: DAP-Link-Debugger (STM32F103CBT6, USB, SWD, 8-MHz-Quarz), Stiftleiste P1 mit Netznamen, Stromversorgung.
- Blatt 2: WLAN-Modul EMW3166, Audio-Codec NAU88C10, OLED 128 × 64, IR-LED.
- Blatt 3: Sensoren, Sicherheitschip STSAFE-A100, RGB-LED, LEDs, Tasten.

**Befunde:**

| Punkt | Befund | Beleggrad |
|---|---|---|
| Zielprozessor | Der STM32F103 ist der Debugger. Der Zielprozessor steckt im EMW3166-Modul. Sein Typ (F412) steht auf den Blättern nicht. | [UNBEKANNT] Typ, [BEWIESEN] Debugger-Rolle |
| I²C1 | `PB8/I2C1_SCL` und `PB9/I2C1_SDA` auf allen drei Blättern. Verbraucher: LSM6DSL, LPS22HB, HTS221, LIS2MDL, STSAFE-A100, NAU88C10 | [BEWIESEN] Netzebene |
| I²C1-Pull-ups | R34 und R35 (je 10 kΩ) von VDD auf SCL/SDA am HTS221-Block | [BEWIESEN] Sichtprüfung |
| I²C1-Taktrate | nicht auf dem Blatt genannt | [UNBEKANNT] |
| Sensor-Adressen | LSM6DSL 0x6A (SA0 an GND), LPS22HB 0x5C (SA0 an GND), HTS221 0x5F (fest), LIS2MDL 0x1E (fest). CS-Pins an VDD, I²C-Modus. | [BEWIESEN] Sichtprüfung |
| LIS2MDL oder LIS3MDL | Schaltplan-Label LIS2MDL. Das Datenblatt im Projekt war LIS3MDL und ist gelöscht. Das LIS2MDL-Datenblatt (DS12144 Rev. 6, Adresse 0x1E, WHO_AM_I 0x40) passt zum Treiber. Ob der Baustein am Board ein LIS2MDL ist, zeigt nur der WHO_AM_I-Lesetest am Board. | [PLAUSIBEL] Label und Datenblatt, Board offen |
| OLED-Anschluss | D0 an `PB8/I2C1_SCL`, D1 an `PB9/I2C1_SDA`. D2 am SDA-Netz. D3–D7, D/C, R/W, E/RD, CS am Massenetz. | [BEWIESEN] Sichtprüfung |
| OLED-Reset | `RESET` am MCU-Reset. Kein GPIO. „PA8 als Reset“ ist **widerlegt**. | [BEWIESEN] Sichtprüfung |
| OLED-Modus und I²C-Adresse | BS0 und BS2 an GND, BS1 an VDD: nach SSD1306 Rev 1.1, Tabelle 7-1, I²C-Modus. Adresse 0x3C (SA0 = D/C# an GND, Datenblatt Abschnitt 8.1.5). Der Controller ist damit belegt, sofern der Baustein ein SSD1306 ist. Ob die Modulplatine einen SSD1306 trägt, zeigt die Bildprüfung nicht. | [BEWIESEN] Datenblatt und Schaltplan. Der Controller-Typ des Moduls bleibt Annahme. |
| LED1 (Wi-Fi) | PB2 | [BEWIESEN] Sichtprüfung |
| LED2 (User) | PC13, gelb (D5) | [BEWIESEN] Sichtprüfung |
| LED3 | PC0, blau (D4). Die SDK-Angabe „LED3 = PC13“ ist falsch. | [BEWIESEN] Sichtprüfung |
| Taster A/B | Taster A = PB0 (KEY2, K2), Taster B = PA10 (KEY3, K3) | Taster B am Board bestätigt. Taster A liegt am Board an PA4, nicht an PB0 `[BEWIESEN]` |
| D4 | PB10 ist die IR-LED über Transistor Q1 (S8050) | [BEWIESEN] Sichtprüfung. D4 als Interrupt für LSM6DSL ist damit ein Konflikt. |
| PA15 | ELink (Blatt 2), keine LED | [BEWIESEN] Sichtprüfung. Die frühere Angabe „LED Azure PA15“ ist **falsch**. |
| Debug-UART | `PA11/DBG_TXD`, `PA12/DBG_RXD` am DAP-Link | [BEWIESEN] Netzebene |
| Host-UART | `PB6/USER_TXD`, `PB7/USER_RXD` auf der Stiftleiste | [BEWIESEN] Netzebene |
| Revision | EVK3166MS, V0.1, 2017-04-01 | [BEWIESEN] Titelblock. Gültigkeit für das Projektboard offen |

**Seitdem am Board geklärt:** Das Display arbeitet als SSD1306 an I²C. Taster A liegt an PA4, nicht an PB0. Der Bus läuft mit 100 kHz. Offene Punkte stehen in Abschnitt 3.

## 6. Quellen (Suchergebnisse und Repositories, Stand 2026-12-14)

- [Zephyr-Doku AZ3166 IoT DevKit](https://docs.zephyrproject.org/latest/boards/mxchip/az3166_iotdevkit/doc/index.html): STM32F412, 96 MHz, Sensoren, WLAN nicht unterstützt
- [CNX Software zum AZ3166](https://www.cnx-software.com/2017/06/25/mxchip-az3166-iot-developer-kit-is-designed-to-work-with-microsoft-azure/): Takt 100 MHz, BCM43362
- [Mouser EMW3166 Datenblatt (DS0047EN)](https://www.mouser.com/datasheet/2/744/DS0047EN_EMW3166-1223059.pdf): WLAN-Modul
- [Seeed-Datenblatt 102990944](https://files.seeedstudio.com/Bazaar/product_pdf/102990944.pdf): Board-Angaben
- [Zephyr AZ3166 Board-Definition](https://github.com/zephyrproject-rtos/zephyr/tree/main/boards/mxchip/az3166_iotdevkit): Pins, Takt, Sensoren (Apache-2.0)
- [eclipse-threadx/iot-devkit](https://github.com/eclipse-threadx/iot-devkit): WLAN-Stack, Sensor-Treiber (MIT), Binärdateien ohne Lizenztext
- [microsoft/devkit-sdk](https://github.com/microsoft/devkit-sdk): NAU88C10-Treiber, Audio-Beispiel (MIT)

Hinweis: Seeed führt das Board als eingestellt. Ersatzteile sind möglicherweise knapp.

## Anhang: früherer Entwicklungsrechner Raspberry Pi 3B+ (Stand 2026-12-14, nicht mehr im Einsatz)

**Status der Inventur: DURCHGEFÜHRT am 2026-12-14**, lesend, Benutzer `<host-user>` (ohne sudo, Passwort-Login).

| Punkt | Wert | Status |
|---|---|---|
| Hostname | `<Entwicklungshost-Name>` | [BEWIESEN] |
| Betriebssystem | Ubuntu 22.04.5 LTS (Jammy) | [BEWIESEN] |
| Kernel / Architektur | `5.15.0-1110-raspi`, `armv7l` (32-Bit-Userland) | [BEWIESEN] |
| Uptime | 41 Tage | [BEWIESEN] |
| RAM | 917 MB gesamt, 107 MB frei, 630 MB verfügbar | [BEWIESEN] |
| Swap | 2 GB, 66 MB belegt | [BEWIESEN] |
| Speicher `/` | 29 GB gesamt, 19 GB frei (eMMC/SD `mmcblk0p2`) | [BEWIESEN] |
| Laufende Python-Anwendungen | siehe unten | [BEWIESEN] |
| Belegte Netzwerkports | 22, 161, 1022, 3493, 3494, 5000, 5080, 5353, 5443, 8125, 19999, 4317, 50001 (UDP) und weitere lokale Dienste; **1883 frei** | [BEWIESEN] |
| USB-Geräte | APC-USV, **ST-LINK/V2.1 (0483:374b)**, zwei USB-Hubs | [BEWIESEN] |
| Serielle Schnittstelle | `/dev/ttyACM0` (root:dialout), vorhanden | [BEWIESEN] |
| Belegung `/dev/ttyACM0` durch Prozess | keiner sichtbar. Prozesse anderer Benutzer sind nicht einsehbar, daher nicht vollständig belegt | [PLAUSIBEL] |
| Build-/Flash-Werkzeuge | `arm-none-eabi-gcc`, `cmake`, `ninja`, `openocd`, `st-flash`, `dfu-util`, `mosquitto`: **alle nicht installiert** | [BEWIESEN] |
| Sudo | ohne Passwort nicht möglich. Installationen brauchen Freigabe und sudo-Zugang | [BEWIESEN] |

### Bestehende Python-Anwendungen (nicht verändert)

| PID | Benutzer | Laufzeit | Kommando | Hinweis |
|---|---|---|---|---|
| 736 | <dienst-A-user> | 41 Tage | `/usr/bin/python3 /home/<dienst-A-user>/<dienst-A>/app.py` | Verzeichnis nicht lesbar für `<host-user>`. USB-Nutzung unbekannt |
| 24394 | <dienst-B> | 39 Tage | `/opt/<dienst-B>/.venv/bin/python /opt/<dienst-B>/app.py --port 5080` | Lauscht auf TCP 5080. Nutzt USV (APC 051d:0002) |

Zusätzlich laufen Systemdienste (`networkd-dispatcher`, `unattended-upgrade-shutdown`) und netdata, NUT (3493), SNMP (161).

**Wichtig:** Die Python-Anwendung `<dienst-A>` gehört dem Benutzer `<dienst-A-user>`. Ob sie `/dev/ttyACM0` nutzt, ist offen, da ihr Verzeichnis nicht lesbar ist. Vor einem Flash- oder Seriell-Zugriff muss geklärt werden, wer den ST-Link nutzt.

### Schutzregeln (Auszug aus PROJEKTPLAN.md, Abschnitt 0a)

- Nur lesende Befehle.
- Keine Änderungen an Anwendungen, Diensten, Virtualenvs, Paketen, Netzwerk, Ports oder USB.
- Kein kill, kein systemctl restart/stop, kein Reboot.
