# Phase 0: Abschlussbericht

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Phase 0 ist längst durchlaufen, die offenen Punkte von damals sind erledigt oder überholt. Heutiger Stand: [README](../README.md) und [Evidenzregister](evidenz.md). Der Text bleibt als Nachweis unverändert.

**Stand:** 2026-12-14
**Ergebnis:** Phase 0 ist **nicht vollständig abgenommen**. Die Architekturentscheidung für den Kern ist getroffen. Offen sind die Speichermessung, die Lizenz der WLAN-Binärdateien und die Hardwareprüfung auf dem Board.

Statuskennzeichnung nach `PROJEKTPLAN.md`, Abschnitt 12.

## 1. Abnahmekriterium

> Eine belastbare technische Architekturentscheidung liegt vor.

**Bewertung: teilweise erfüllt.**

- Erfüllt: Laufzeitmodell (ThreadX + NetX Duo, mit Vorbehalt), MQTT-Client (NetX-Duo-MQTT zu prüfen), Toolchain (ADR-05), Mikrofonpfad, Sensorbus, Audio-Bus.
- Offen: Die Speichermessung bestätigt oder verwirft ADR-01. Die Lizenz der WLAN-Binärdateien entscheidet über Phase 4.

## 2. Arbeitspakete

| AP | Inhalt | Ergebnis | Status |
|---|---|---|---|
| 1 | Pi lesend inventarisieren | Durchgeführt am 2026-12-14. Ubuntu 22.04.5, 32-Bit-Userland, 917 MB RAM, 19 GB frei, zwei Python-Anwendungen, ST-LINK am USB. Keine Änderung am Pi. | [BEWIESEN] |
| 2 | Hardwaredokumentation | Pins, Busse und Adressen aus Zephyr und devkit-sdk. Board-Verifikation und Schaltplan offen. | [PLAUSIBEL] |
| 3 | Referenzprojekte analysieren | Analysiert: ThreadX (iot-devkit), SampleX, devkit-sdk, ELL, Zephyr, NetX Duo. Nicht auffindbar: SDV ECU Blueprint. | [BEWIESEN] mit Ausnahme von REF-010 |
| 4 | Lizenzen bewerten | Geprüft: ThreadX, NetX Duo, SampleX, ELL, devkit-sdk, iot-devkit (MIT), CMSIS (Apache-2.0), Zephyr (Apache-2.0). Offen: WLAN-Firmware und WICED-Bibliothek (keine Lizenz). | teilweise [BEWIESEN] |
| 5 | WLAN- und USB-Architektur untersuchen | WLAN-Architektur: Host-Stack auf dem MCU (E-014). Bus vermutlich SDIO (E-023). USB: ST-LINK am Pi erkannt (E-007). Flashweg (OpenOCD) nicht getestet. | teilweise |
| 6 | Speicherbudget erstellen | Rechnung für Netzwerk (≈ 47 KB), Audio und KWS. **Keine Messung.** | **nicht erfüllt** (Messung in Phase 1) |
| 7 | Audio und KWS bewerten | Mikrofon: PDM über DFSDM1 (E-020). Parameter aus ELL (E-026). Deutsches Modell nicht vorhanden. | teilweise |
| 8 | ADRs entscheidungsreif | ADR-05 entschieden. ADR-01 und ADR-03 freigegeben. ADR-02, -04, -06, -07, -08 als Vorschlag mit Freigabefragen. | teilweise |

## 3. Freigaben des Nutzers (2026-12-14)

| ADR | Entscheidung |
|---|---|
| ADR-01 | ThreadX und NetX Duo, unter Vorbehalt der realen Speichermessung. Fallback: Bare-Metal mit schlankem Stack. |
| ADR-03 | NetX-Duo-MQTT zuerst prüfen. Eigener Minimal-Client als Alternative. |
| ADR-08 | WLAN-Binärdateien werden nicht übernommen. Nur isolierte Quellenanalyse. Jede Integration braucht Einzelfreigabe. |
| Toolchain | Paketumfang freigegeben. Installation durch den Nutzer. |

## 4. Offene Punkte für die Phase-0-Abnahme

| Nr. | Punkt | Auswirkung | Nachweis, der fehlt |
|---|---|---|---|
| O-1 | Speichermessung (Stacks, NetX-Pools, WICED-Puffer) | ADR-01 kann kippen | `.map`-Datei und Laufzeitmessung auf dem Board |
| O-2 | Lizenz WLAN-Firmware und WICED-Bibliothek | Phase 4 blockiert | Herstellerlizenz |
| O-3 | SDIO-Bestätigung für WLAN | Pins für Phase 4 | Schaltplan oder Datenblatt DS0047EN |
| O-4 | Belegung `/dev/ttyACM0` durch `<dienst-A>` (PID 736) | Flashen und Debug blockiert | Nutzerbestätigung |
| O-5 | Toolchain-Installation | Build und Flash blockiert | Ausführung durch Nutzer, danach `command -v` |
| O-6 | Flashweg mit OpenOCD | ADR-06 bestätigen | Test am Board (Phase 1) |
| O-7 | Referenz SDV ECU Blueprint | REF-010 | Name oder Ort vom Nutzer bestätigen |
| O-8 | Konkrete Werte `NXD_MQTT_*`, `MQTT_CLIENT_STACK_SIZE` | ADR-03 Speicherbedarf | Lesen aus `cloud_config.h` und Header |
| O-9 | Lizenzen einzelner ST-Treiber | Übernahme eigener Treiber | Datei-Header prüfen |
| O-10 | Lizenz des eigenen Codes | Projektstart | Festlegung im ADR-08 |
| O-11 | Deutsches KWS-Modell | Phase 5 | Datenerhebung |

## 5. Übergang in Phase 1

**Voraussetzungen:**

1. Toolchain auf dem Pi installiert, Versionen mit `command -v` und `--version` bestätigt (O-5).
2. Belegung von `/dev/ttyACM0` geklärt (O-4).
3. Freigabe für den ersten Flash-Test mit OpenOCD (O-6).

**Phase-1-Abnahme** verlangt Hardware. Ein Build ohne Board reicht nicht.

**Empfehlung:** Phase 1 beginnen, sobald 1 bis 3 erfüllt sind. Die Speichermessung (O-1) ist Teil von Phase 1.

## 6. Hinweis

Das Passwort in `login.txt` im Projektroot liegt weiterhin als Klartext vor. Die Datei sollte aus dem Repository entfernt werden.
