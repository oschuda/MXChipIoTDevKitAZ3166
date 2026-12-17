# HomeSphere.EdgeNode

Bare-Metal-Firmware (C/C++) für das MXChip AZ3166 (STM32F412RG, WLAN-Chip BCM43362). Ziel: ein Edge-Node, der Sensoren (HTS221, LSM6DSL, LIS2MDL), ein OLED (SSD1306) und einen eigenen WLAN-Treiber mit lwIP und MQTT betreibt, ohne Cloud-Abhängigkeit, ohne Betriebssystem und ohne STM32-HAL.

Stand der Arbeit, Entscheidungen und Messungen: `PROJEKTPLAN.md` und `docs/`.

## Lizenz

Der **eigene Code** steht unter der **MIT-Lizenz**: siehe `LICENSE` (Copyright (c) 2026 Erik Denzler, Evolved Digital).

Die MIT-Lizenz gilt **nicht** für:

- **Fremdkomponenten** in `firmware/third_party/` (lwIP, ST-Treiber, SSD1306) und die Laufzeitteile der Werkzeugkette im Abbild: Lizenztexte und Herkunft in `THIRD-PARTY-NOTICES`.
- **Firmware und NVRAM des WLAN-Chips:** Diese Herstellerdateien sind **nicht Teil dieses Repositorys**, nicht unter MIT und werden nicht mitgeliefert. Herkunft und Nutzungsrechte sind ungeklärt. Der Bau und alle Tests laufen ohne sie. Einzelheiten: `docs/compliance/wlan-entkopplung.md`, `docs/adr/ADR-08-lizenzpruefung.md`.

Teile des Codes wurden KI-gestützt erzeugt. Architektur, Spezifikation, Review, Tests und Freigabe liegen beim Projektinhaber (`docs/adr/ADR-08-lizenzpruefung.md`, E2).

## Bauen und Prüfen

- Firmware: CMake und `arm-none-eabi-gcc` (siehe `docs/adr/ADR-05-build-toolchain.md`, `firmware/CMakeLists.txt`). Optionen sind in der Datei beschrieben und standardmäßig aus.
- Host-Tests (ohne Board, ohne Herstellerdatei): `sh tests/host/build.sh`.
- Kein Flash, kein SWD, keine Hardwareverbindung ohne ausdrückliche Freigabe (`tools/`, `docs/adr/ADR-06-flashweg.md`).

## Dokumente zur Lizenz- und Herkunftsprüfung

| Datei | Inhalt |
|---|---|
| `LICENSE` | MIT-Text für den eigenen Code |
| `THIRD-PARTY-NOTICES` | Urheber, Quellen und Lizenztexte der Fremdkomponenten |
| `docs/abhaengigkeiten.md` | Liste der Abhängigkeiten und Referenzen |
| `docs/compliance/laufzeit-lizenzen.md` | Lizenznachweis der `newlib`-Objekte und GCC-Startobjekte im Abbild |
| `docs/compliance/bcm43362-clean-room.md` | Textvergleich des WLAN-Treibers gegen NuttX, Linux `brcmfmac`, `wifi-host-driver` |
| `docs/compliance/wlan-entkopplung.md` | Einbindung der Chip-Firmware von außen, Test mit erfundenen Daten |
| `docs/compliance/werkzeuge-und-build.md` | Optimierungsstufe bei Größenmessungen (`-O3`, `-O2`, `-Os`) und Bestandsaufnahme der Werkzeuge |
| `docs/compliance/nvram-variante-b.md` | Eigener NVRAM-Stand (2 von 27 Werten entschieden, 69 Punkte offen) |
| `docs/compliance/ki-beteiligung.md` | Faktenlage zur KI-Beteiligung (DI-02 F16) |
| `docs/compliance/dependency-independence/` | DI-01-Bericht, DI-02-Berichte (Lizenzmatrix, Risiken, Nutzungsgrenzen, Freigabeliste), `OFFENE-PUNKTE.md`, SBOMs (CycloneDX 1.5) und Archiv der Erstfassung |
