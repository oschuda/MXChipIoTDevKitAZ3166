# Projektplan: HomeSphere.EdgeNode

Eigenständige C++-Firmware für das MXChip IoT DevKit AZ3166

**Stand:** 2027-01-02, Firmware 0.14.0
**Status:** Sensoren, Anzeige, WLAN, MQTT und Modbus TCP laufen am Board. Freigegeben für Messwerte und Anzeige im geprüften Umfang (Stufe A, bei 0.14.0 als Ausnahme, [README](README.md#status)).
**Zielplattform:** MXChip AZ3166 (STM32F412RG, ARM Cortex-M4F, 256 KB RAM, 1 MB Flash)
**Entwicklungshost:** Raspberry Pi CM4, Ubuntu 25.04 (64 Bit), bis Dezember 2026 ein Raspberry Pi 3B+ ([docs/hardware.md](docs/hardware.md))
**Zielbetrieb:** Autonom über WLAN, lokale Kommunikation, keine Cloud-Abhängigkeit

---

## Heutiger Stand

| Phase | Stand |
|---|---|
| 0 Bestandsaufnahme, 1 Grundgerüst | abgeschlossen |
| 2 Hardwaretreiber | Klima, Luftdruck, Beschleunigung, Drehrate, Magnetfeld, Display, Tasten und LEDs laufen am Board. Audio-Codec, Infrarot und Motor nicht begonnen |
| 3 Sensoranwendung | Messen und Anzeigen laufen. Taupunkt, Filter, Grenzwerte und Ereignisse nicht umgesetzt |
| 4 WLAN und MQTT | abgeschlossen: eigener WLAN-Treiber, lwIP, MQTT. Zusätzlich Modbus TCP, IPv6 zuschaltbar, Fernneustart und Sendeleistung aus der Ferne |
| 5 Audio und Sprache | zurückgestellt |
| 6 Integration | HomeSphere liest Modbus. Dauerlauf 11 Stunden bestanden, die geplanten 72 Stunden mit Netzausfällen stehen aus |
| 7 Erweiterungen | zwei Gassensoren eingebaut, am Board ungeprüft |

**Abweichungen vom Plan unten**

| Entscheidung | Geplant | Umgesetzt |
|---|---|---|
| AD-01 Laufzeitmodell | ThreadX ab Messstufe S3 | ohne Betriebssystem |
| AD-02 WLAN | Treiber des Herstellers (WICED) | eigener Treiber und eigene WPA2-Anmeldung |
| AD-03 MQTT | eigene Minimalumsetzung | MQTT-Client von lwIP mit drei eigenen Korrekturen |
| AD-06 Flashweg | ST-LINK vom Pi | Kopieren auf das USB-Laufwerk, SWD nur für Entwickler |
| AD-07 Konfiguration | offen | interner Flash, Sektoren 10 und 11, zwei Kopien |
| AD-08 Lizenz | offen | MIT für den eigenen Code |
| Topics (Abschnitt 8.1) | ein Topic je Messwert, Telemetrie mit QoS 1 | gemeinsames Topic `telemetry` mit QoS 0, Meldungen mit Retain mit QoS 1 ([docs/mqtt-anbindung.md](docs/mqtt-anbindung.md)) |

Speicher: [docs/speicherbudget.md](docs/speicherbudget.md). Belege: [docs/evidenz.md](docs/evidenz.md). Offene Lizenzfragen: [OFFENE-PUNKTE.md](docs/compliance/dependency-independence/OFFENE-PUNKTE.md).

> **Ab hier steht der Ausgangsplan vom 2026-12-14.** Er bleibt zum Vergleich stehen. Ziele, Anforderungen und Prüfregeln gelten weiter. Bei Technik, Terminen und Rechner gilt die Übersicht oben.

---

## 0. Änderungen gegenüber dem Ausgangsentwurf

| Punkt | Ausgangsentwurf | Jetzt | Auswirkung |
|---|---|---|---|
| Entwicklungshost | Raspberry Pi CM4 | Raspberry Pi 3B+ (`<Entwicklungshost-IP>`) | Weniger RAM (1 GB), nur USB 2.0, kein eMMC. Inventur: Ubuntu 22.04.5 mit 32-Bit-Userland (`armv7l`), nicht ARM64. Build-Zeiten steigen, Toolchain muss für `armhf` geprüft werden. |
| Rolle des Pi | nur Build-Host | Build-Host, Flash-Station und Test-Umgebung (MQTT-Broker, Log-Empfänger) | Der Pi ist ein Netzwerkknoten im Labor-LAN. Die Firmware bleibt davon unabhängig. |

**Annahmen, die zu bestätigen sind:**

- A1: Der Pi 3B+ ist in Betrieb und per SSH erreichbar. Ob er auch als MQTT-Broker dienen soll, ist offen (Abschnitt 13).
- A2: Das AZ3166 ist per USB am Pi angeschlossen (vom Nutzer bestätigt). Auf dem Pi laufen bereits zwei Python-Anwendungen. Diese bleiben unangetastet (siehe Abschnitt 0a).

---

## 0a. Schutzregeln für den Raspberry Pi

Auf dem Pi laufen zwei bestehende Python-Anwendungen. Sie dürfen nicht verändert werden. Dafür gelten folgende Regeln:

1. **Keine Änderungen an den bestehenden Anwendungen:** kein Code, keine Konfiguration, keine Abhängigkeiten, keine Virtualenvs.
2. **Keine Prozesse beenden oder neu starten:** kein `kill`, kein `systemctl stop/restart/disable` für fremde Dienste, kein Reboot.
3. **Eigene Arbeitsumgebung:** Alles Eigene liegt in einem separaten Verzeichnis (z. B. `~/edgenode/`) mit eigenem Benutzer- oder Projektbereich.
4. **Keine systemweiten Installationen ohne Freigabe:** kein `apt upgrade`, keine globalen `pip`-Installationen. Die Toolchain wird vor der Installation vorgeschlagen und freigegeben.
5. **Ressourcen:** Vor jedem Build werden freier RAM und Speicherplatz geprüft. Builds laufen mit begrenzter Parallelität, damit die Python-Anwendungen nicht ausgebremst werden (1 GB RAM insgesamt).
6. **Netzwerk:** Keine Änderung an Netzwerkkonfiguration oder IP (`<Entwicklungshost-IP>`). Keine Belegung bestehender Ports. Ein eigener MQTT-Broker läuft nur nach Abstimmung, wenn Port 1883 frei ist.
7. **USB und Flashen:** Vor jedem Flash- oder Seriell-Zugriff wird geprüft, ob eine der Python-Anwendungen das AZ3166 (`/dev/ttyACM*` o. ä.) nutzt. Ist das der Fall, wird nicht zugegriffen, sondern mit dem Nutzer abgestimmt.
8. **Phase 0 nur lesend:** Die erste Bestandsaufnahme des Pi erfolgt ausschließlich lesend (Prozesse, Dienste, Ports, USB-Geräte, Speicher, Python-Umgebungen). Ergebnisse werden in `docs/hardware.md` festgehalten.

---

## 1. Projektziel

Entwicklung einer modularen, performanten und eigenständigen Firmware für das MXChip AZ3166. Das Board soll als universeller Edge Node arbeiten:

- Klima- und Umweltsensor
- Sprachgesteuerter Informationsknoten
- Bewegungs- und Lageerkennung
- Lokaler Netzwerk- und MQTT-Knoten
- Status- und Diagnosegerät
- Später erweiterbarer Sensor- und Ereignislieferant für Evolved HomeSphere

**Harte Vorgaben:**

- Keine Azure- oder anderen Cloud-Abhängigkeit
- Nach erfolgreicher Konfiguration arbeitet das Board ohne dauerhaft angeschlossenen Entwicklungsrechner

**Nicht-Ziele der ersten Version:**

- Freie Spracherkennung (nur feste Kommandoliste)
- Aktorsteuerung über Sprache (nur Informations- und Diagnosefunktionen)
- Mehrere Boards als verteilte Edge Nodes (Phase 7)

---

## 2. Referenzprojekte

Die vorhandenen Projekte werden nur als technische Referenz untersucht. Es wird keine fremde Implementierung übernommen.

| Referenz | Zu extrahierende Erkenntnisse |
|---|---|
| Eclipse ThreadX IoT DevKit | Boardinitialisierung, WLAN-Anbindung, Sensorzugriff, MQTT-Verhalten |
| Eclipse ThreadX SampleX | Modulare Architektur, BSP-Abstraktion, Trennung Hardware/Anwendung |
| Microsoft DevKit SDK | Register- und Hardwareinformationen, Sensor- und Audiosteuerung |
| Microsoft ELL Keyword Spotting | Lokale Spracherkennung, Audioverarbeitung, MFCC, Modellintegration |
| Eclipse SDV ThreadX ECU Blueprint | MQTT-Kommunikation, Ereignisübertragung, Geräteintegration |
| Zephyr AZ3166 | Boardbeschreibung, HAL-Struktur, dokumentierte Einschränkungen |

**Dokumentationspflicht je übernommener Erkenntnis** (Datei `docs/referenzen.md`):

- Herkunft (Projekt, Datei, Version/Commit)
- Technische Bedeutung
- Lizenz
- Eigene Umsetzung

Externe Komponenten (Betriebssystem, WLAN-Treiber, Netzwerkstack) werden separat bewertet. Ihre Nutzung ist eine Architekturentscheidung (Abschnitt 4), keine Folge der Referenzanalyse.

---

## 3. Zielarchitektur

### 3.1 Schichten

```
+--------------------------------------------------------------+
| Application   Sensor | Voice | Motion | Display | Device Mgmt |
|               Diagnostics                                    |
+--------------------------------------------------------------+
| Communication WLAN-Management | MQTT | Telemetrie | Config  |
+--------------------------------------------------------------+
| Core          Event Dispatcher | State | Config | Zeit       |
|               Health | Fehler | Diagnoseprotokoll | Watchdog  |
+--------------------------------------------------------------+
| HAL           HTS221 | LPS22HB | LSM6DSL | LIS2MDL | NAU88C10  |
|               OLED | LEDs | Tasten | IR | Motor | WLAN-Modul  |
+--------------------------------------------------------------+
| Plattform     STM32F412RG Startup, Takt, Timer, DMA, GPIO      |
+--------------------------------------------------------------+
```

**Regeln:**

- Anwendungen greifen nur über definierte Schnittstellen auf HAL und Core zu.
- Der Core kennt keine Hardware-Details.
- Jeder HAL-Treiber hat eine Schnittstelle, eigene Diagnostik und Fehlerzustände.

### 3.2 Ereignisfluss

Sensor, Taster, Sprache und Netzwerk erzeugen Ereignisse im Event Dispatcher. Anwendungen und der MQTT-Adapter konsumieren sie. Es gibt keine direkten Aufrufe zwischen Sensorik und Netzwerk.

---

## 4. Architekturentscheidungen (in Phase 0 zu treffen)

| ID | Frage | Optionen | Empfehlung für Prüfung | Status |
|---|---|---|---|---|
| AD-01 | Laufzeitmodell | Bare-Metal mit Superloop/Scheduler, ThreadX, Zephyr | Entschieden 2026-12-14: Option A (ThreadX mit NetX Duo) unter Vorbehalt. Phase 1 bare-metal, ThreadX ab Messstufe S3. Messstufen S1 bis S4, Reserve 10 % (Bezugsgröße offen), Revisionskriterien unverändert. Details: `docs/adr/ADR-01-laufzeitmodell.md`, `docs/adr/gate-entscheidungen.md`. | Entschieden (Nutzer 2026-12-14), Messung offen |
| AD-02 | WLAN-Anbindung | Socket-API des WLAN-Moduls, eigener Netzwerkstack | Socket-API des Moduls prüfen. Der AZ3166 nutzt das WLAN-Modul EMW3166 (nicht EMW3080, siehe docs/hardware.md). Socket-Offloading ist widerlegt: WLAN-Treiber und TCP/IP-Stack laufen auf dem MCU (E-014). Diese Annahme ist durch den Referenzcode widerlegt (E-014): WLAN-Treiber und Stack laufen auf dem MCU und belegen SRAM. | [PLAUSIBEL] (zu prüfen am Schaltplan und an der SDK-Quelle) |
| AD-03 | MQTT-Client | Eigene Minimalimplementierung (MQTT 3.1.1), fremde Bibliothek | Eigene Minimalimplementierung mit festen Puffern, nur QoS 0/1, kein TLS (lokaler Betrieb). | [UNBEKANNT] |
| AD-04 | Keyword Spotting | Modell aus ELL-Referenz, eigenes Modell mit deutschen Keywords | Eigenes Modell. ELL nur als Referenz für Pipeline und MFCC. | [UNBEKANNT] |
| AD-05 | Build-Toolchain | `gcc-arm-none-eabi` aus Ubuntu-Paketen, fixe Version | Paketversion festhalten und im Build-Skript prüfen. | [UNBEKANNT] |
| AD-06 | Flashweg | ST-Link (Onboard), USB-DFU (STM32CubeProgrammer / dfu-util), OpenOCD | Erst im Machbarkeitstest ermitteln, welcher Weg vom Pi aus funktioniert. | [UNBEKANNT] |
| AD-07 | Konfigurationsspeicher | Internes Flash, externes SPI-Flash | Speicherort im Schaltplan prüfen. Konfiguration mit Versionsnummer und CRC. | [UNBEKANNT] |
| AD-08 | Lizenzprüfung | Pro Komponente | Jede externe Komponente bekommt einen Eintrag in `docs/abhaengigkeiten.md` mit Lizenz. | [UNBEKANNT] |

Jede Entscheidung wird als kurzes ADR in `docs/adr/` festgehalten (Kontext, Optionen, Entscheidung, Konsequenzen).

---

## 5. Speicherbudget (Vorläufig)

**Harte Grenze: 256 KB SRAM.** WLAN-Pufferung, Betriebssystem bzw. Scheduler, Audioaufnahme und Sprachmodell konkurrieren um denselben Speicher.

| Verbraucher | Berechnung | Richtwert | Status |
|---|---|---|---|
| Stack (Haupt- und ISR) | festzulegen | 8–16 KB | [UNBEKANNT] |
| WLAN-Modul-Puffer (SPI/Treiber) | Herstellerangabe prüfen | ? | [UNBEKANNT] |
| MQTT-Sende-/Empfangspuffer | 2 × 1 KB | 2 KB | [PLAUSIBEL] |
| OLED-Framebuffer (128 × 64, 1 Bit/Pixel) | 128 × 64 / 8 | 1 KB | [BEWIESEN] (Rechnung) |
| Audio-Ringpuffer 16 kHz, 16 Bit mono, 1 s | 16000 × 2 B | 32 KB | [PLAUSIBEL] (Abtastrate zu wählen) |
| Audio-Frames (20 ms, Doppelpuffer) | 320 × 2 B × 2 | 1,3 KB | [PLAUSIBEL] |
| KWS-Merkmals- und Arbeitspuffer | Modellabhängig | ? | [UNBEKANNT] |
| Sensor-Historie (z. B. 60 Werte × 5 Größen) | Messwerte in Struktur | < 2 KB | [PLAUSIBEL] |
| Diagnose-/Logpuffer (Ringpuffer) | festzulegen | 4 KB | [UNBEKANNT] |

**Konsequenz:** Ein Ringpuffer von 2 s Audio würde 64 KB belegen, also etwa ein Viertel des SRAM. Puffergrößen werden in Phase 0 gemessen und nicht geschätzt.

**Flash (1 MB intern):** Firmware, Sprachmodell und Konfiguration müssen hineinpassen. Der Platzbedarf des Modells ist [UNBEKANNT].

---

## 6. Sprachsteuerung

### 6.1 Kommandogruppe (vorläufig)

| Sprachbefehl | Funktion |
|---|---|
| „Hallo Sensor“ | Aktivierungswort |
| „Temperatur“ | Temperatur ausgeben |
| „Luftfeuchtigkeit“ | Luftfeuchtigkeit ausgeben |
| „Luftdruck“ | Luftdruck ausgeben |
| „Status“ | Gerätestatus ausgeben |
| „WLAN“ | WLAN-Status ausgeben |
| „Stumm“ | Sprachausgabe deaktivieren |

Die endgültige Liste wird nach dem Machbarkeitstest festgelegt.

### 6.2 Pipeline

1. Mikrofon initialisieren (Pfad über Codec NAU88C10 bzw. Schaltplan prüfen, [UNBEKANNT])
2. Aufnahme mit fester Abtastrate
3. Pufferverwaltung ohne dynamische Allokation
4. Vorverarbeitung und Merkmalsextraktion (MFCC)
5. Keyword-Spotting-Modell
6. Erkannte Befehle werden zu Ereignissen
7. Rückmeldung über OLED und Audioausgabe

### 6.3 Kritischer Punkt: Deutsche Keywords

Das ELL-Beispiel arbeitet mit englischen Keywords. Ein deutsches Modell muss neu erstellt werden:

- **Datenbasis:** Eigene Aufnahmen der Keywords mit mehreren Sprechern, dazu Gegenbeispiele (andere Wörter, Stille, Hintergrund). Freie deutsche Sprachdatensätze (z. B. Common Voice, CC0) können als Negativdaten dienen. Lizenz vor Nutzung prüfen.
- **Training:** Auf einem PC, nicht auf dem Pi.
- **Abnahme:** Erkennungsrate und Fehlalarmrate an echten Aufnahmen auf dem Board gemessen, nicht nur am PC.

---

## 7. Sensorik und lokale Intelligenz

**Klima:** Temperatur, relative Luftfeuchtigkeit, Luftdruck, Taupunkt (Magnus-Formel), Änderungsraten, Grenzwert- und Dauererkennung.

**Bewegung:** Beschleunigung, Lageänderung, Bewegungsereignis, Erschütterungsereignis. Schwellen werden anhand realer Aufnahmen festgelegt.

**Gerätegesundheit:** Sensorfehler, WLAN-Ausfall, MQTT-Status, Neustarts (mit Grund), Speicherverbrauch (Stack-Watermark), Laufzeit, Betriebszustand.

Berechnungen erfolgen auf dem Board. HomeSphere erhält Rohdaten und bereits erkannte Ereignisse.

---

## 8. MQTT und HomeSphere-Integration

### 8.1 Topics

```text
homesphere/edge/<device-id>/telemetry/temperature
homesphere/edge/<device-id>/telemetry/humidity
homesphere/edge/<device-id>/telemetry/pressure
homesphere/edge/<device-id>/telemetry/motion
homesphere/edge/<device-id>/event/voice
homesphere/edge/<device-id>/status
homesphere/edge/<device-id>/availability
```

`<device-id>` wird aus der eindeutigen Geräteidentität abgeleitet (z. B. MAC-Adresse des WLAN-Moduls, [UNBEKANNT] ob auslesbar).

### 8.2 Anforderungen

- QoS 1 für Telemetrie und Ereignisse
- Retained Availability (`online` / `offline`)
- Last Will and Testament auf `availability`
- Wiederverbindung mit wachsendem Backoff
- Versioniertes Nachrichtenformat (Feld `"v": 1`)
- Keine Blockierung von Sensor- oder Audiopfad durch Netzwerk
- Keine Cloud-Verbindung

### 8.3 Adapter

Die HomeSphere-Integration erfolgt ausschließlich über einen externen Adapter auf Seite HomeSphere. Das neutrale Domain- und Capability-Modell von HomeSphere bleibt unabhängig von dieser Firmware.

---

## 9. Display und Bedienung

**OLED-Ansichten:** Startbildschirm, Temperatur/Luftfeuchtigkeit, Luftdruck/Taupunkt, WLAN-Status, MQTT-Status, Sprachsteuerung, letzter Befehl, Fehler/Diagnose.

**Tasten:** Ansichtswechsel und Bestätigung, damit das Gerät ohne Sprachsteuerung bedienbar ist.

**LEDs:** Einfache Statusanzeige (Betrieb, WLAN, MQTT, Fehler).

---

## 10. Phasen

Jede Phase endet mit einer **technischen Abnahme**. Ein Offline-Test gilt nicht als Nachweis für Hardwarefunktion.

Größenordnung: S = wenige Tage, M = etwa 1–2 Wochen, L = mehrere Wochen (Annahme für eine Person in Teilzeit, zu validieren).

### Phase 0 – Technische Bestandsaufnahme (M)

**Arbeitspakete:**

1. Pi 3B+ lesend inventarisieren: laufende Prozesse und Dienste, belegte Ports, angeschlossene USB-Geräte, freier RAM und Speicher, vorhandene Python-Umgebungen. Die beiden bestehenden Anwendungen werden dokumentiert, aber nicht verändert (Abschnitt 0a).
2. Hardwaredokumentation sammeln (Datenblätter, Schaltplan AZ3166).
3. Referenzprojekte analysieren, Ergebnisse in `docs/referenzen.md`.
4. Lizenzen und Abhängigkeiten bewerten, `docs/abhaengigkeiten.md`.
5. WLAN- und USB-Architektur untersuchen (Modul, Socket-API, Flashweg).
6. Speicherbudget mit Messwerten aus Testcode erstellen.
7. Audio und KWS bewerten (Mikrofonpfad, Abtastrate, Modellgröße).
8. ADRs AD-01 bis AD-08 entscheiden.

**Abnahmekriterium:** Belastbare Architekturentscheidung liegt als ADR-Satz vor, Speicherbudget ist gemessen, offene Punkte sind mit Status geführt.

### Phase 1 – Build-Umgebung und Grundgerüst (M)

**Arbeitspakete:**

1. Build-Skript auf dem Pi (ARM-GCC, CMake/Ninja, Versionen fixiert). Toolchain-Installation erst nach Freigabe (Abschnitt 0a, Regel 4).
2. Minimales Firmware-Projekt: Startup, Takt, Systick, Logging über seriell.
3. Flash-Skript vom Pi, reproduzierbar. Vor dem Flashen wird geprüft, dass keine bestehende Anwendung das AZ3166 belegt (Regel 7).
4. Watchdog und Fehlerdiagnostik (Reset-Grund auslesen).
5. Build-Reproduzierbarkeit prüfen (zwei Builds, gleiches Binärbild).

**Abnahmekriterium:** Eigene Firmware startet reproduzierbar auf dem AZ3166, Logausgabe per USB-Seriell ist sichtbar.

### Phase 2 – Hardwaretreiber (L)

**Status (Nutzerentscheidung 2026-12-15):** freigegeben. Phase-1-Abnahme erfolgt (E-071 nach geändertem Kriterium). Die Zurückstellung von E-065 bis Projektabschluss trägt die Freigabe. Vor jeder Firmware-Änderung am Board: D8 (ST-Treiber-Lizenzen) und Speicherbudget 115,2 KB prüfen. Details: `docs/phase2-vorbereitung.md`, `docs/adr/gate-entscheidungen.md`.

**Arbeitspakete:** Je Komponente ein Treiber mit Schnittstelle und Diagnose:

1. HTS221, LPS22HB (I²C-Adressen und Kalibrierung)
2. LSM6DSL, LIS2MDL
3. OLED (Initialisierung, Framebuffer, Zeichenfunktion)
4. LEDs, Tasten (Entprellung)
5. NAU88C10 (Codec, Mikrofonpfad)
6. IR-Sender, Motor-Ausgang (nur Grundfunktion, keine Anwendung)

**Abnahmekriterium:** Alle benötigten Komponenten sind am echten Board ansprechbar. Jeder Treiber liefert Diagnosewerte.

### Phase 3 – Sensoranwendung (M)

**Arbeitspakete:** Messwerterfassung, Filterung (z. B. Mittelwert/Median), Taupunkt, Änderungsraten, Grenzwerte, interne Ereignisse, lokale OLED-Anzeige.

**Abnahmekriterium:** Das Board arbeitet als autonomer Sensor ohne Netzwerk. Messwerte und Ereignisse sind auf dem Display zu sehen, die Filterlogik ist mit aufgezeichneten Referenzdaten getestet.

### Phase 4 – WLAN und MQTT (L)

**Arbeitspakete:**

1. WLAN-Konfiguration (lokale Konfigurationsschnittstelle, gespeichert im Flash)
2. Verbindungsmanagement mit Zustandsmaschine und Wiederverbindung
3. Minimaler MQTT-Client (AD-03)
4. Telemetrie und Ereignisse mit Versionsfeld
5. Availability und Last Will
6. Test gegen Mosquitto auf dem Pi (Netzwerkausfall simulieren: Access Point aus, Broker aus)

**Abnahmekriterium:** Das Board überträgt Sensordaten zuverlässig an den lokalen Broker und erholt sich nach Netzwerkausfällen ohne Neustart.

### Phase 5 – Audio und Sprachsteuerung (L)

**Arbeitspakete:**

1. Mikrofonaufnahme mit fester Abtastrate
2. Audio-Pipeline mit festen Puffern
3. MFCC-Merkmalsextraktion
4. Datensammlung deutscher Keywords (Abschnitt 6.3)
5. Modelltraining am PC, Konvertierung für den MCU
6. Befehlsauswertung und Ereignisse
7. Lokale Rückmeldung über OLED und Audio

**Abnahmekriterium:** Die vereinbarten deutschen Befehle werden auf dem echten Board mit festgelegter Erkennungs- und Fehlalarmrate erkannt. Messung unter Ruhe- und Hintergrundgeräusch.

### Phase 6 – Integration und Optimierung (M)

**Arbeitspakete:**

1. HomeSphere-Adapter auf Seite HomeSphere (MQTT-Konsument)
2. CPU- und RAM-Messung (Stack-Watermark, Heap-Freigabe)
3. Flash-Verbrauch und Reaktionszeiten
4. Dauerlauftest (mindestens 72 Stunden, mit Netzwerkausfällen)
5. Wiederanlauf-Tests (Stromausfall, Watchdog-Reset)

**Abnahmekriterium:** Stabiler autonomer Betrieb ist nachgewiesen, mit Messprotokoll.

### Phase 7 – Erweiterungen (nachrangig)

Erst nach erfolgreichem Abschluss der Kernfunktionen:

- IR-Fernbedienungsfunktionen (benötigt Autorisierung, siehe Abschnitt 11)
- Zusätzliche Sprachbefehle
- Komplexere Bewegungsereignisse
- Weitere Sensortypen
- Lokale Diagnoseoberfläche
- Mehrere AZ3166 als verteilte Edge Nodes

---

## 11. Qualitäts- und Sicherheitsanforderungen

- Clean-Room-Implementierung
- Keine Azure-Abhängigkeit, keine Cloud-Kommunikation
- Keine ungeprüften Bibliotheken
- Keine dynamische Speicherallokation in zeitkritischen Pfaden, soweit vermeidbar
- Begrenzte, dokumentierte Puffergrößen
- Keine blockierende Netzwerkkommunikation in Sensor- und Audiopfaden
- Fehlerzustände explizit behandeln, keine stillen Datenverluste
- Reproduzierbare Builds
- Messbare Performance
- Externe Abhängigkeiten dokumentiert
- Sprachbefehle lösen in Version 1 nur Informations- und Diagnosefunktionen aus. Aktorsteuerung erfordert eine gesonderte Autorisierung und Sicherheitsbetrachtung.
- Netzwerk: Zugangsdaten nur lokal im Flash, nicht im Quellcode. MQTT in Version 1 ohne TLS, nur im lokalen Netz.

---

## 12. Evidenz und Teststrategie

### 12.1 Statuskennzeichnung

| Status | Bedeutung |
|---|---|
| `[BEWIESEN]` | Durch Build, Test oder reale Hardwaremessung nachgewiesen |
| `[PLAUSIBEL]` | Technisch begründet, noch nicht ausreichend getestet |
| `[UNBEKANNT]` | Offene Frage ohne ausreichende Evidenz |

### 12.2 Testarten

| Art | Beispiel | Aussagekraft für Hardware |
|---|---|---|
| Synthetische Testdaten | Künstliche Sensorwerte, Sinuswellen | Keine |
| Aufgezeichnete Referenzdaten | Mitschnitte realer Sensoren, Aufnahmen | Begrenzt |
| Simulation | Host-Build mit Mock-HAL | Keine |
| Echte Hardwareausführung | Board im Betrieb, Messprotokoll | Ja |

### 12.3 Evidenzregister

Pro Ergebnis wird ein Eintrag in `docs/evidenz.md` geführt:

| ID | Aussage | Testart | Status | Nachweis (Datum, Commit, Log) |
|---|---|---|---|---|
| E-001 | … | … | … | … |

---

## 13. Risiken

| Risiko | Wahrscheinlichkeit | Auswirkung | Gegenmaßnahme |
|---|---|---|---|
| RAM reicht nicht für WLAN + Audio + KWS | Mittel | Hoch | Frühes Speicherbudget (Phase 0), Puffergrößen messen, Audio ggf. reduzieren |
| WLAN-Modul instabil bei Dauerbetrieb | Mittel | Hoch | Wiederverbindungslogik, Dauerlauftest in Phase 6 |
| Deutsches KWS-Modell erreicht keine ausreichende Erkennungsrate | Hoch | Mittel | Sprachmodul ist entkoppelt. Kernfunktion bleibt ohne Sprache nutzbar. Datensammlung früh starten. |
| Flashweg vom Pi nicht zuverlässig | Mittel | Mittel | AD-06 früh klären, Fallback über Windows-Host dokumentieren |
| SD-Karte des Pi fällt aus | Mittel | Mittel | Regelmäßige Backups des Build-Images, Build-Ausgaben versioniert sichern |
| Pi 3B+ zu langsam für Build oder Training | Niedrig bis mittel | Niedrig | Training auf dem PC, Pi nur für Build und Flash |
| Lizenz einer Komponente unklar | Niedrig | Hoch | AD-08 vor Phase 2 abschließen |
| Eingriff in bestehende Python-Anwendungen oder Belegung des USB-Ports | Mittel | Hoch | Schutzregeln (Abschnitt 0a), lesende Inventur vor jedem Schritt, Abstimmung bei Konflikten |

---

## 14. Offene Fragen für die Freigabe

1. **Bestehende Python-Anwendungen:** Name, Zweck, genutzte Ports und ob eine davon das AZ3166 per USB nutzt. Diese Liste wird für die lesende Inventur (Phase 0) und die Belegungsprüfung benötigt.
2. **MQTT-Broker:** Läuft auf dem Pi bereits ein Broker, oder nutzt eine der Anwendungen Port 1883? Ein eigener Broker wird nur nach Abstimmung gestartet.
3. **Ubuntu-Version:** Beantwortet durch Inventur: Ubuntu 22.04.5, 32-Bit-Userland. Freigabe nötig für Toolchain-Installation und ob ein 64-Bit-Wechsel gewünscht ist.
4. **Schreibrechte:** In welchem Verzeichnis und mit welchem Benutzer darf das eigene Projekt auf dem Pi liegen?
5. **Trainingsdaten:** Gibt es Personen, die für die Keyword-Aufnahmen zur Verfügung stehen (Richtwert: 5 bis 10 Sprecher)?
6. **Zeitrahmen:** Gibt es einen Zieltermin für Phase 4 (WLAN/MQTT) oder Phase 5 (Sprache)?
7. **Lizenz:** Gibt es Vorgaben für die Lizenz des eigenen Codes?

---

## 15. Dokumentstruktur im Repository

```text
MXChipFirmware/
├── PROJEKTPLAN.md              (dieses Dokument)
├── docs/
│   ├── adr/                    Architekturentscheidungen
│   ├── referenzen.md           Übernommene Erkenntnisse mit Herkunft
│   ├── abhaengigkeiten.md      Externe Komponenten mit Lizenz
│   ├── speicherbudget.md       RAM/Flash mit Messwerten
│   ├── evidenz.md              Evidenzregister
│   └── hardware.md             Pinbelegung, Schaltplan-Auszüge
├── firmware/                   Quellcode (noch nicht angelegt)
├── tools/                      Build- und Flash-Skripte
└── tests/                      Host-Tests und Hardware-Testprotokolle
```

**Git:** Keine Commits, Pushes oder Branchwechsel ohne ausdrückliche Freigabe. Die technische Untersuchung verändert zunächst keinen bestehenden Produktcode.

---

## 16. Erwartetes Endergebnis

Eine eigenständige C++-Firmware, die das MXChip AZ3166 als lokal arbeitenden Edge Node betreibt. Das Gerät kann:

1. Umwelt- und Bewegungsdaten erfassen
2. Daten lokal auswerten
3. Deutsche Sprachbefehle lokal erkennen (Version mit Sprachmodul)
4. Informationen über Display und Audio ausgeben
5. Über WLAN mit lokalen Diensten kommunizieren
6. MQTT-Nachrichten an HomeSphere übertragen
7. Bei Ausfall von HomeSphere eigenständig weiterarbeiten

**Priorität:** Zuerst eine robuste Sensor- und Netzwerkplattform. Sprachsteuerung ist ein eigenständiges, anschließend integrierbares Modul und nicht Voraussetzung für den Nutzen des Boards.
