# HomeSphere.EdgeNode

**Deutsch** · [English](README.en.md)

Bare-Metal-Firmware (C/C++) für das MXChip AZ3166 (STM32F412RG, WLAN-Chip BCM43362). Ziel: ein Edge-Node, der Sensoren (HTS221, LSM6DSL, LIS2MDL, LPS22HB), ein OLED mit eigenem Treiber (Controller SSD1306) und einen eigenen WLAN-Treiber mit lwIP und MQTT betreibt, ohne Cloud-Abhängigkeit, ohne Betriebssystem und ohne STM32-HAL.

Stand der Arbeit, Entscheidungen und Messungen: `PROJEKTPLAN.md` und `docs/`.

## Status

**Firmware 0.14.0, Stufe A als Ausnahme: freigegeben für Messwerte und Anzeige, nur im geprüften Umfang.** Das heißt: IPv4, MQTT und Modbus TCP, ohne IPv6 und ohne Gassensoren, geprüft an einem Board. Maßstab und Messwerte stehen in [docs/modbus.md](docs/modbus.md). Keine Stufe gilt für sicherheitsrelevante Steuerungen.

- **Warum Ausnahme:** Im langen Lauf mit 0.14.0 (18,5 Stunden) kamen an einem Abend vier Messwerte verspätet, mit Lücken von je 4,6 s. Der Maßstab erlaubt höchstens eine Lücke in 8 Stunden. Vermutete Ursache ist ein volles WLAN, gemessen wurde das nicht. Es gab keinen Ausfall und keinen Fehler bei 133 039 Modbus-Anfragen.
- 0.14.0 ergänzt die Statusanzeige über die LEDs ([docs/leds.md](docs/leds.md)). 0.13.0 erfüllt den Maßstab ohne Ausnahme und ist Commit `4cc679f`.
- 0.13.0 mit zuschaltbarem IPv6 ist am Host und in einem Kurztest am Board geprüft, dort nur mit `fe80::`-Adressen ([docs/ipv6.md](docs/ipv6.md)).
- 0.12.0 mit Luftdruck, Drehrate, Empfangspegel, Tasten und Displayseiten ist am Host und in einem Kurztest am Board geprüft ([docs/sensoren-tasten.md](docs/sensoren-tasten.md)).
- 0.11.0 mit fernverstellbarer Sendeleistung ist am Host und in einem Kurztest am Board geprüft, der Rückfall nur am Host ([docs/sendeleistung.md](docs/sendeleistung.md)).
- Mit 0.10.0 geprüft: 1 Stunde unter Last ohne Ausfall (Weg A), Kurzlauf mit Weg B. Mit 0.9.0 liefen 9 Stunden ohne Ausfall des WLAN-Chips, mit zwei Abmeldungen durch den Router.
- Langer Lauf mit 0.13.0: 11 Stunden unter Last, keine Lücke in den Messwerten, kein Ausfall, 79 234 Modbus-Anfragen ohne Fehler. IPv6 war dabei aus, Gassensoren waren nicht angeschlossen.
- Der Höchststand der Netzpuffer stieg in beiden langen Läufen nach der ersten Stunde noch an, höchstens auf 2 664 von 8 192 Byte. Der Anstieg ist nachgestellt: verspätete und wiederholte Pakete, kein Hinweis auf ein Speicherleck.
- Nicht von Stufe A umfasst, nur für Demo und Test: IPv6, Fernneustart und fernverstellbare Sendeleistung. Gassensoren sind am Board ungeprüft.
- Der Wechsel des Gruppenschlüssels ist nur am Host gegen `hostapd` geprüft, nicht am Board. Die dritte Nachricht der WPA2-Anmeldung braucht 9,3 ms.
- Nur WPA2 mit AES. IPv4 immer, IPv6 zuschaltbar für Ping und Modbus. MQTT läuft über IPv4.

## Unterschied zum Microsoft IoT DevKit

Das SDK von Microsoft für dieses Board ist ein Baukasten für eigene Arduino-Programme mit Azure-Anbindung und seit April 2023 archiviert. Dieses Projekt ist eine fertige Firmware für das lokale Netz.

| | IoT DevKit SDK | HomeSphere.EdgeNode |
|---|---|---|
| Ziel der Daten | vor allem Azure IoT Hub | eigener MQTT-Broker, Home Assistant, Steuerungen |
| Protokolle | MQTT, HTTP, WebSocket, TCP, UDP | MQTT und Modbus TCP, auch gleichzeitig |
| Unterbau | Arduino auf Mbed OS | ohne Betriebssystem, eigener WLAN-Treiber |
| Verschlüsselung (TLS) | ja | nein |
| Update über Funk | ja, über Azure | nein, nur per USB |
| Audio, Infrarot, Sicherheitschip | ja | nein |

Ausführlich, mit Quellen: [docs/vergleich-iot-devkit.md](docs/vergleich-iot-devkit.md). Dieses Projekt steht in keiner Verbindung zu Microsoft oder MXCHIP.

## Lizenz

Der **eigene Code** steht unter der **MIT-Lizenz**: siehe `LICENSE` (Copyright (c) 2026 Erik Denzler, Evolved Digital).

Die MIT-Lizenz gilt **nicht** für:

- **Fremdkomponenten** in `firmware/third_party/` (lwIP, ST-Treiber) und die Laufzeitteile der Werkzeugkette im Abbild: Lizenztexte und Herkunft in `THIRD-PARTY-NOTICES`.
- **Firmware des WLAN-Chips:** liegt weder im Repository noch im Abbild.

### WLAN-Chip: woher seine Firmware kommt

- **Werksbestand (Weg A):** Ist keine Chip-Firmware aufgespielt, nutzt das Board die Version 5.90.230.10 aus seinem eigenen externen Flash.
- **Selbst aufgespielt (Weg B):** Version 5.90.230.24 aus einer Bibliothek von Mbed OS, die Sie selbst herunterladen. Sie geht vor. Anleitung, Prüfsummen und offene Lizenzfragen: `docs/compliance/chip-firmware-extern.md`.
- **Kalibrierdaten:** liest die Firmware aus dem Flash des eigenen AZ3166 (Sektor 8).
- **Alles nur bei passender Prüfsumme.** Fehlt ein Inhalt oder weicht er ab, etwa bei einer anderen Boardrevision, bleibt der Funk aus. Geprüft ist das an einem Board.
- **Vor einer kommerziellen Weitergabe** Lizenz und Funkzulassung juristisch prüfen lassen. Dieses Projekt sagt für fremde Teile keine Rechte zu.

Teile des Codes wurden KI-gestützt erzeugt. Architektur, Spezifikation, Review, Tests und Freigabe liegen beim Projektinhaber (`docs/adr/ADR-08-lizenzpruefung.md`, E2).

## Bauen und Prüfen

- Firmware: CMake und `arm-none-eabi-gcc` (siehe `docs/adr/ADR-05-build-toolchain.md`, `firmware/CMakeLists.txt`). Optionen sind in der Datei beschrieben und standardmäßig aus.
- Host-Tests (ohne Board): `sh tests/host/build.sh`.
- Kein Flash, kein SWD, keine Hardwareverbindung ohne ausdrückliche Freigabe (`tools/`, `docs/adr/ADR-06-flashweg.md`).

## Dokumente zur Lizenz- und Herkunftsprüfung

| Datei | Inhalt |
|---|---|
| `LICENSE` | MIT-Text für den eigenen Code |
| `THIRD-PARTY-NOTICES` | Urheber, Quellen und Lizenztexte der Fremdkomponenten |
| `docs/abhaengigkeiten.md` | Liste der Abhängigkeiten und Referenzen |
| `firmware/third_party/*/NOTICE.md` | Herkunft, Lizenz und Änderungen je Fremdkomponente |
| `docs/compliance/laufzeit-lizenzen.md` | Lizenznachweis der `newlib`-Objekte und GCC-Startobjekte im Abbild |
| `docs/compliance/bcm43362-clean-room.md` | Textvergleich des WLAN-Treibers gegen NuttX, Linux `brcmfmac`, `wifi-host-driver` |
| `docs/compliance/wlan-entkopplung.md` | Einbindung der Chip-Firmware von außen, Test mit erfundenen Daten |
| `docs/compliance/werkzeuge-und-build.md` | Optimierungsstufe bei Größenmessungen (`-O3`, `-O2`, `-Os`) und Bestandsaufnahme der Werkzeuge |
| `docs/compliance/nvram-variante-b.md` | Eigener NVRAM-Stand (2 von 27 Werten entschieden, 69 Punkte offen) |
| `docs/compliance/ki-beteiligung.md` | Faktenlage zur KI-Beteiligung (DI-02 F16) |
| `docs/compliance/dependency-independence/` | DI-01-Bericht, DI-02-Berichte (Lizenzmatrix, Risiken, Nutzungsgrenzen, Freigabeliste), `OFFENE-PUNKTE.md`, SBOMs (CycloneDX 1.5) und Archiv der Erstfassung |
