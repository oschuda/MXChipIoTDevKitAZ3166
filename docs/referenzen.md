# Referenzen und übernommene Erkenntnisse

> **Vermerk 2027-01-01:** Die Quellenaussagen gelten weiter. Aussagen zum geplanten Aufbau mit ThreadX, NetX Duo und WICED sind überholt: Gebaut wurde ohne Betriebssystem, mit eigenem WLAN-Treiber und lwIP. Aktuelle Liste der Quellen und Lizenzen: [abhaengigkeiten.md](abhaengigkeiten.md).

Stand: 2026-12-14. Quellen: GitHub-Repositories über `gh`, nur lesend. Es wird kein Quelltext übernommen. Fakten werden mit Herkunft dokumentiert. Die Analyse ist mit den genannten Ausnahmen vollständig (siehe Abschnitt 3).

Pflichtfelder je Erkenntnis: Herkunft (Repo, Datei), technische Bedeutung, Lizenz, eigene Umsetzung.

## 1. Überblick

| Referenz | Quelle | Lizenz (Lizenzdatei geprüft) | Analysiert | Status |
|---|---|---|---|---|
| Eclipse ThreadX IoT DevKit | `eclipse-threadx/iot-devkit` | MIT (Microsoft, Eclipse Foundation) | Ja, WLAN, Sensoren, Netzwerkkonfiguration | [BEWIESEN] |
| Eclipse ThreadX SampleX | `eclipse-threadx/samplex` | MIT (Eclipse ThreadX contributors) | Ja, Struktur, MQTT-Modul, Anwendungsaufteilung | [BEWIESEN] |
| Microsoft DevKit SDK | `microsoft/devkit-sdk` | MIT | Ja, Audio, NAU88C10, Digitalmikrofon | [BEWIESEN] |
| Microsoft ELL Keyword Spotting | `microsoft/ELL` | MIT (Lizenzdatei vollständig geprüft) | Ja, MFCC-Parameter im Tutorial | [BEWIESEN] |
| Eclipse SDV ThreadX ECU Blueprint | aktuell nicht lokalisiert | [UNBEKANNT] | nein | [UNBEKANNT] |
| Zephyr AZ3166 | `zephyrproject-rtos/zephyr`, `boards/mxchip/az3166_iotdevkit` | Apache-2.0 | Ja, Board-Definition | [BEWIESEN] |
| NetX Duo | `eclipse-threadx/netxduo` | MIT | Konfiguration über Referenzcode | [BEWIESEN] |
| ThreadX | `eclipse-threadx/threadx` | MIT | nur Lizenz | [BEWIESEN] |

## 2. Erkenntnisse

### REF-001: Pinbelegung und Bus-Topologie (Zephyr)

- **Herkunft:** Zephyr, `boards/mxchip/az3166_iotdevkit/az3166_iotdevkit.dts` (Apache-2.0)
- **Bedeutung:** Pins und Adressen der Sensoren, OLED, LEDs, Taster. Vollständige Tabelle in `docs/hardware.md`, Abschnitt 5.
- **Korrektur:** Die Zephyr-Definition enthält `spi1` auf PB13/PB14/PB15. Das ist nach dem Audio-Treiber (REF-007) **I²S2** für den Codec, nicht der WLAN-Bus.
- **Eigene Umsetzung:** eigene Pin-Konstanten und HAL-Schicht, auf Basis der Datenblätter.
- **Status:** [BEWIESEN] als Quellenaussage, Hardware [PLAUSIBEL] bis Schaltplan-Abgleich.

### REF-002: Taktbaum

- **Herkunft:** Zephyr, `.dts`: HSE 26 MHz, PLL M=13, N=96, P=2, Systemtakt 96 MHz
- **Bedeutung:** Klärt den Widerspruch 96 MHz (Zephyr) gegen 100 MHz (CNX Software). Gilt: 96 MHz.
- **Status:** [BEWIESEN] als Quellenaussage

### REF-003: WLAN-Stack läuft auf dem MCU (WICED und NetX Duo)

- **Herkunft:** `eclipse-threadx/iot-devkit`, `MXChip/AZ3166/app/wwd_networking.c` und `.h`, `lib/wiced_sdk/inc/wiced_sdk.h`
- **Bedeutung:** TCP/IP-Stack ist NetX Duo auf dem STM32, WLAN-Treiber ist WICED. Kein Socket-Offloading. Die Annahme aus dem Entwurf ist widerlegt.
- **Konfiguration (aus `wwd_networking.c`):**
  - IP-Stack: 2048 Byte
  - TX-Pool: 16 Pakete, RX-Pool: 12 Pakete, Paketgröße `WICED_LINK_MTU`
  - ARP-Cache: 512 Byte
  - DNS-Einträge: 6
  - DHCP-Wartezeit: 30 s
  - Ländercode: `WICED_COUNTRY_WORLD_WIDE_XX`
- **Status:** [BEWIESEN]

### REF-004: Binärabhängigkeiten im WLAN-Pfad

- **Herkunft:** `eclipse-threadx/iot-devkit`, `MXChip/AZ3166/lib/wiced_sdk/binary_build/src/43362A2_bin.c` (C-Array, 213 732 Byte, WLAN-Firmware) und `lib/wiced_sdk/lib/libwiced_sdk_bin.a` (492 828 Byte, vorkompilierte Bibliothek)
- **Lizenz:** Im Blob-Kopf **kein Lizenz- oder Copyright-Hinweis** gefunden. Im Verzeichnis `lib/wiced_sdk/` **keine LICENSE-Datei**. Lizenz damit **[UNBEKANNT]**.
- **Bedeutung:** Der WLAN-Betrieb hängt von diesen Dateien ab. Ohne Lizenz nicht übernehmbar (ADR-08, Regel 5).
- **Status:** [BEWIESEN] (Vorhandensein und fehlender Lizenzhinweis), Lizenz [UNBEKANNT]

### REF-005: Bus zum WLAN-Chip

- **Herkunft:** `wiced_sdk.h`, Fehlercodes `SDIO_BUS_UP_FAIL`, `SDIO_RX_FAIL`, `BUS_READ_REGISTER_ERROR`
- **Bedeutung:** Der Bus zum WLAN-Chip ist **vermutlich SDIO**. Die Zephyr-SPI-Pins sind I²S (REF-001, REF-007), daher entfällt der Widerspruch.
- **Status:** [PLAUSIBEL] (durch Fehlercodes gestützt, nicht durch Schaltplan belegt)

### REF-006: Sensor-Treiber (ST-Bibliothek)

- **Herkunft:** `eclipse-threadx/iot-devkit`, `MXChip/AZ3166/lib/mxchip_bsp/stm_sensor/` (Registerdateien für HTS221, LPS22HB, LSM6DSL, LIS2MDL) und `ssd1306/`
- **Bedeutung:** Registerzugriff für alle Klima-, Bewegungs- und Magnetsensoren sowie das OLED. Die Registerdefinitionen dienen als Datenblatt-Referenz.
- **Lizenz:** Der Header der ST-Dateien ist BSD-3-Clause-artig (Namensnennungsklausel, siehe REF-007 für denselben Header-Typ). Pro Datei prüfen, bevor eine Datei übernommen wird.
- **Eigene Umsetzung:** eigene Treiber nach den Datenblättern.
- **Status:** [BEWIESEN] (Dateien vorhanden), Lizenz pro Datei [PLAUSIBEL]

### REF-007: NAU88C10-Audiotreiber und Mikrofon

- **Herkunft:** `microsoft/devkit-sdk`, `AZ3166/src/libraries/Audio/src/`
  - `nau88c10.c` und `.h`: Codec-Treiber
  - `stm32412g_discovery_audio.c` und `.h`: Board-Schicht
  - `stm32f4xx_hal_msp.c`: Pinzuordnung
  - `stm32412g_discovery_audio.h`: Definitionen
  - Beispiel `examples/VoiceRecord/`
- **NAU88C10-Anbindung:**
  - I²C-Steuerbus I²C1 (PB8/PB9, siehe REF-001)
  - Adresse: 8-Bit Schreiben `0x34`, Lesen `0x35`, entspricht 7-Bit `0x1A` (Makro `AUDIO_I2C_WRITE_ADDRESS` in `stm32412g_discovery.h`)
  - Daten: I²S2 mit WS PB12, CK PB13, SD PB15, ext_SD PB14, MCLK PC6
  - DMA: DMA1 Stream 4
  - Unterstützte Abtastraten im Treiber: 8, 11.025, 16, 22.05, 32, 44.1, 48, 96, 192 kHz
- **Berichtigt 2026-12-31:** Der folgende Punkt gilt für das ST-Board STM32F412G-Discovery, nicht für das AZ3166. Dort hängt ein analoges Mikrofon am NAU88C10 (Schaltplan Blatt 2), und die Aufnahme läuft im SDK über I²S2 (`HAL_I2SEx_TransmitReceive_DMA`).
- **Digitalmikrofon (MP34DT01, PDM):**
  - Takt: PC2 (DFSDM1 CKOUT)
  - Daten: PB1 (DFSDM1 DMIC)
  - Auswertung über den Digitalfilter DFSDM1, Kanal 0. Der Mikrofonpfad ist also **nicht** über den Codec-ADC.
  - Im Treiber: Dezimation je nach Abtastrate. Bei 16 kHz 128 Oversampling, Taktteiler 24.
- **Bedeutung:** Der Mikrofonpfad ist damit geklärt (offene Frage aus dem Entwurf).
- **Lizenz:** MIT (Repository). Die Header der ST-Dateien tragen den STMicroelectronics-BSD-Hinweis.
- **Eigene Umsetzung:** Eigener Treiber für NAU88C10 und DFSDM. Die SDK-Dateien dienen als Datenblatt-Referenz.
- **Status:** [BEWIESEN] (Pins, Adresse und Abtastraten aus dem Quellcode). Auf dem Board [UNBEKANNT].

### REF-008: Keyword Spotting (ELL, Tutorial)

- **Herkunft:** `microsoft/ELL`, `docs/tutorials/Training-audio-keyword-spotter-with-pytorch/index.md`, `tools/utilities/pythonlibs/audio/` (`featurizer.py`, `microphone.py`)
- **MFCC-Parameter aus dem Tutorial-Befehl:**
  - Abtastrate 16 000 Hz (Tutorial begründet die Wahl mit kleinen Zielgeräten)
  - Fenstergröße 512 Samples (32 ms)
  - Hamming-Fenster
  - Mel-Filterbank: 80 Bänder, FFT 512
  - Logarithmus, Auto-Skalierung
- **Trainingsdaten im Tutorial:** Featurizer-Ausgabe 80 Werte pro Frame, Zeitfenster 40 Frames, Schrittweite 40 Frames. Das ergibt 40 × 32 ms = 1,28 s pro Entscheidung.
- **Datensatz im Tutorial:** Google Speech Commands (30 englische Schlüsselwörter). Nicht für Deutsch geeignet.
- **Lizenz:** MIT (Lizenzdatei vollständig gelesen, `LICENSE.txt`). GitHub meldete zuvor „NOASSERTION“, weil die Datei nicht als Standardtext erkannt wurde.
- **Eigene Umsetzung:** Parameter als Startpunkt. Modell eigenständig auf deutschen Keywords.
- **Status:** [BEWIESEN] (Tutorial-Befehl und Lizenz). Das Modell auf dem MCU ist [UNBEKANNT].

### REF-009: Eclipse ThreadX SampleX (Anwendungsstruktur, MQTT)

- **Herkunft:** `eclipse-threadx/samplex`, `MXChip/AZ3166/app/` (Module `arcade`, `common`, `mqtt`, `starter`, `telemetry`), `MXChip/AZ3166/lib/` (`mxchip_bsp`, `netxduo`, `stm32cubef4`, `threadx`, `wiced_sdk`)
- **Bedeutung:**
  - SampleX ist eine neu strukturierte Fassung des iot-devkit (Repository-Beschreibung).
  - Die Anwendung ist in Module getrennt: MQTT, Telemetrie, Anzeige, SNTP, Netzwerk. Das entspricht unserer Schichtung (`PROJEKTPLAN.md`, Abschnitt 3).
  - Das MQTT-Modul nutzt den **NetX-Duo-MQTT-Client** (`NXD_MQTT_CLIENT`). Puffer sind statisch: `message_buffer` mit `NXD_MQTT_MAX_MESSAGE_LENGTH`, `topic_buffer` mit `NXD_MQTT_MAX_TOPIC_NAME_LENGTH`. Dies bestätigt ADR-03, Option 2.
  - Thread-Stack der Hauptanwendung 4096 Byte (`ECLIPSETX_THREAD_STACK_SIZE`), Byte-Pool 1024 Byte.
- **Lizenz:** MIT (Lizenzdatei gelesen)
- **Eigene Umsetzung:** Schichtung übernehmen, Code nicht.
- **Status:** [BEWIESEN]
- **Offen:** Werte von `NXD_MQTT_MAX_MESSAGE_LENGTH` und `MQTT_CLIENT_STACK_SIZE` (in `cloud_config.h` oder Headern, nicht gelesen).

### REF-010: Eclipse SDV ThreadX ECU Blueprint

- **Status:** [UNBEKANNT] / aktuell nicht lokalisiert. Unter `eclipse-sdv-blueprints` nicht gefunden. Der Nutzer reicht den Namen bei Bedarf nach. Bis dahin keine weitere Suche. Die Erkenntnisse aus iot-devkit, SampleX, devkit-sdk, ELL und Zephyr reichen für den Start von Phase 1.

### REF-011: NetX Duo und ThreadX (Lizenz)

- **Herkunft:** `eclipse-threadx/netxduo` (MIT, Microsoft 2024 – present), `eclipse-threadx/threadx` (MIT).
- **Bedeutung:** Die Komponenten, die ADR-01 Option A einsetzen würde, sind unter MIT verfügbar.
- **Status:** [BEWIESEN] (Lizenzdatei gelesen)

### REF-012: Linker-Skript, Speicherkarte und Vektortabelle

- **Herkunft:** `eclipse-threadx/iot-devkit`, `MXChip/AZ3166/app/startup/MXChip_AZ3166.ld`, `startup_stm32f412rx.s`
- **Speicherkarte:**
  - Flash: Ursprung 0x08000000, Länge 1024 KB
  - RAM (RAM): Ursprung 0x20000000, Länge **128 KB**
  - CCMRAM: Ursprung 0x10000000, Länge 64 KB
  - `_Min_Stack_Size` 0x200, `_Min_Heap_Size` 0
- **Vektortabelle:** 16 Cortex-M4-Einträge, danach 96 STM32-IRQs (IRQ n an Position 16 + n). Belegung übernommen als Fakt und im eigenen Startup umgesetzt (`firmware/platform/stm32f412rg/startup.c`).
- **Bedeutung:** Die Flash-Adresse 0x08000000 ist aus dem Referenz-Linker belegt. Ein Bootloader-Versatz wird dort nicht verwendet.
- **Korrektur:** Die Annahme 256 KB SRAM wird im Referenzcode nicht genutzt. Das Projekt nutzt 128 KB (Phase-1-Linker).
- **Lizenz:** MIT (Repository). Die Gerätebeschreibung und die Vektor-Namen sind Fakten.
- **Status:** [BEWIESEN] als Quellenaussage

### REF-013: Konsole USART6 und Pinbelegung (SDK-HAL)

- **Herkunft:** `eclipse-threadx/iot-devkit`, `MXChip/AZ3166/app/board_init.c` (Funktion `UART_Console_Init`), `MXChip/AZ3166/app/stm32cubef4/stm32f4xx_hal_msp.c` (Zeilen 129 bis 146)
- **Bedeutung:**
  - Konsole ist `USART6`, 115200 Bd, 8N1, ohne Flusssteuerung, Sender und Empfänger, Oversampling 16.
  - MSP: `GPIO_PIN_11 | GPIO_PIN_12` (PA11, PA12), `GPIO_AF8_USART6`.
- **Status:** [BEWIESEN] als Quellenaussage

### REF-014: Konsole auf `/dev/ttyACM0` (Zephyr-Doku)

- **Herkunft:** `zephyrproject-rtos/zephyr`, `boards/mxchip/az3166_iotdevkit/doc/index.rst`
- **Aussage:** Zum Mitlesen der Ausgabe wird `minicom -D <tty_device> -b 115200` genannt. Als Beispiel für das Gerät steht `/dev/ttyACM0`. Der Flash-Befehl ist `west flash` über die Standard-Runner.
- **Bedeutung:** Die Konsole liegt auf einem USB-ACM-Gerät, vermutlich dem ST-LINK-VCP. Das bestätigt die Richtung, aber nicht die Verdrahtung. [PLAUSIBEL]
- **Zusätzliche Aussage:** Das Modul EMW3166 hat laut Doku 256 KB SRAM und 1 MB + 2 MB SPI-Flash.
- **Status:** [BEWIESEN] (Aussage der Doku), Verdrahtung [PLAUSIBEL]

## 3. Nicht analysiert oder offen

- Eclipse SDV ThreadX ECU Blueprint (REF-010): nicht auffindbar.
- Zahlenwerte der MQTT-Konstanten in SampleX.
- `WICED_LINK_MTU` (Header der WICED-Bibliothek, nicht im Repository-Quellcode gefunden).
- Lizenz der WLAN-Firmware und der WICED-Bibliothek (REF-004). Ohne Herstellerquelle nicht klärbar.
- Lizenzdateien einzelner ST-Treiber im Repository (REF-006).
