# HomeSphere.EdgeNode

Bare-Metal-Firmware (C/C++) für das MXChip AZ3166 (STM32F412RG, WLAN-Chip BCM43362). Ziel: ein Edge-Node, der Sensoren (HTS221, LSM6DSL, LIS2MDL), ein OLED (SSD1306) und einen eigenen WLAN-Treiber mit lwIP und MQTT betreibt, ohne Cloud-Abhängigkeit, ohne Betriebssystem und ohne STM32-HAL.

Stand der Arbeit, Entscheidungen und Messungen: `PROJEKTPLAN.md` und `docs/`.

## Lizenz

Der **eigene Code** steht unter der **MIT-Lizenz**: siehe `LICENSE` (Copyright (c) 2026 Erik Denzler, Evolved Digital).

Die MIT-Lizenz gilt **nicht** für:

- **Fremdkomponenten** in `firmware/third_party/` (lwIP, ST-Treiber, SSD1306) und die Laufzeitteile der Werkzeugkette im Abbild: Lizenztexte und Herkunft in `THIRD-PARTY-NOTICES`.
- **Bibliothek mit der Firmware des WLAN-Chips** in `firmware/third_party/mbed-wiced/`: fremde Binärdatei aus Mbed OS, unverändert, unter der Permissive Binary License 1.0. Bedingungen und offene Fragen: `NOTICE.md` in diesem Ordner.

### WLAN-Chip: was beiliegt und was nicht

- **Chip-Firmware 5.90.230.24:** steckt in der Bibliothek aus Mbed OS. `tools/chipfw_from_lib.py` entnimmt sie auf Ihrem Rechner und prüft Länge und SHA-256.
- **Kalibrierdaten:** liegen nicht bei. Die Firmware liest sie zur Laufzeit aus dem Flash des eigenen AZ3166 (Sektor 8) und prüft die Prüfsumme. **Fehlt der Inhalt oder weicht er ab, etwa bei einer anderen Boardrevision, bleibt der Funk aus.** Geprüft ist das an einem Board.
- **Nicht enthalten:** die Originalfirmware des Herstellers, Sicherungen ihres Flash-Inhalts und die ältere Chip-Firmware 5.90.230.38.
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
