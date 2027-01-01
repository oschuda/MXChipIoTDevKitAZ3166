# Versionierung

Seit Firmware 0.2.0 hat die Firmware eine Versionsnummer. Das Flash- und Einrichtungsprogramm MXFlash (eigenes Repository) hat eine eigene.

## Schema

Semantic Versioning, `MAJOR.MINOR.PATCH`:

| Stelle | Wann erhöhen |
|---|---|
| MAJOR | Eine Änderung macht gespeicherte Konfigurationen oder die Bedienung der Konsole unbrauchbar. Solange MAJOR = 0 ist, gilt eine Änderung der MINOR-Stelle schon als möglicher Bruch und steht im Changelog. |
| MINOR | Neue Funktion. Alte Konfigurationen und alte Befehle bleiben gültig. |
| PATCH | Fehlerkorrektur ohne neue Funktion. |

## Wo die Nummer steht

| Was | Wo | Wie sichtbar |
|---|---|---|
| Firmware | `firmware/app/config/edge_version.h` (`EDGE_VERSION_MAJOR/MINOR/PATCH`, `EDGE_VERSION_STRING`) | Konsolenbefehl `version`, Zeile `Firmware:` bei `status`, als Text `EDGENODE-FW/<Version>` im Abbild `phase2.bin` |
| Fassung des Konfigurationssatzes | `CFG_FORMAT` in `firmware/app/config/edge_config.h` (Byte 4 des Satzes) | Zeile `Datensatz:` bei `version` |
| Funktionen | `EDGE_FEATURES` in `edge_version.h` (Wörter, durch Leerzeichen getrennt) | Zeile `Funktionen:` bei `version` |
| MXFlash | `<Version>` in `BoardKonfig/BoardKonfig.csproj` (im MXFlash-Repository), `VER` in `installer/MXFlash.nsi` | Fenstertitel, Kopfzeile, Hilfe → Über, Hilfe → Versionen |

Die Fassung des Konfigurationssatzes ist **unabhängig** von der Firmwareversion. Sie ändert sich nur, wenn sich das Format so ändert, dass ältere Leser den Satz nicht mehr verstehen und Felder nicht in reservierte Bytes passen.

## Regeln

- Die Nummer wird **von Hand** erhöht, nie aus Datum, Commit oder Uhrzeit gebildet. So ist ein Abbild bei gleichem Quelltext **bytegleich** (die Prüfsummen in den Flash-Skripten und in MXFlash bleiben nachvollziehbar).
- Jede Änderung der Nummer steht im [CHANGELOG.md](../CHANGELOG.md).
- Neue Funktionen melden sich in `EDGE_FEATURES`. MXFlash richtet sich danach, nicht nach dem Vergleich von Nummern (`Funktionen: gassensor multigas mac modbus led fernneustart fernleistung sensoren ipv6 statusled` → Gassensor, Multichannel, MAC-Adresse, Protokolle, Fernneustart und Fernverstellung der Sendeleistung einstellbar, LEDs schaltbar, Luftdruck, Drehrate, Empfangspegel und Tasten vorhanden, IPv6 zuschaltbar).
- MXFlash trägt die Prüfsumme und die Versionskennung der eingebetteten `phase2.bin` in `FirmwareCopy.Phase2Sha256` ein; ein Test prüft, dass beides zusammenpasst.

## Ablauf bei einer neuen Firmwareversion

1. Nummer in `edge_version.h` erhöhen, Eintrag im `CHANGELOG.md`.
2. Host-Tests (`sh tests/host/build.sh`).
3. Abbild bauen (Aufruf in [firmware/sys/README.md](../firmware/sys/README.md)), SHA-256 notieren, Größe im [Speicherbudget](speicherbudget.md) eintragen.
4. Stücklisten neu erzeugen ([sbom](compliance/dependency-independence/sbom/README.md)) und [abhaengigkeiten.md](abhaengigkeiten.md) abgleichen.
5. In MXFlash: `BoardKonfig/Firmware/phase2.bin` ersetzen, `FirmwareCopy.Phase2Sha256` anpassen, Programmversion erhöhen, `AppAssets.History` ergänzen, Tests, Installer bauen.
6. Aufspielen auf das Board nur nach ausdrücklicher Freigabe.
7. Nach dem Boardtest README, `README.en.md`, Wiki (beide Sprachen) und das [Evidenzregister](evidenz.md) nachziehen.

## Rückwärts- und Vorwärtsverträglichkeit

- Neue Firmware liest alle Konfigurationen der Fassungen 2 und 3, auch die ohne Optionsbyte.
- Ältere Firmware (vor 0.2.0) lehnt eine Konfiguration **mit** gesetzter Option (Gassensor) als ungültig ab. Wer von 0.2.0 zurück auf eine ältere Firmware geht, muss das Board neu einrichten, falls der Gassensor aktiv war. Ohne Option bleibt die Konfiguration gültig.
- Firmware vor 0.3.0 lehnt Konfigurationen mit eingeschaltetem Multichannel-Gassensor als ungültig ab, Firmware vor 0.4.0 solche mit eigener MAC-Adresse.
- Firmware vor 0.5.0 lehnt Konfigurationen mit eingeschaltetem Modbus oder abgeschaltetem MQTT als ungültig ab. Ohne beides bleibt der Datensatz bytegleich.
- Firmware vor 0.6.0 lehnt Konfigurationen mit eingeschaltetem Fernneustart als ungültig ab.
- Firmware vor 0.11.0 lehnt Konfigurationen mit eingeschalteter Fernverstellung der Sendeleistung als ungültig ab.
- Firmware vor 0.13.0 lehnt Konfigurationen mit eingeschaltetem IPv6 als ungültig ab.
- Firmware vor 0.2.0 kennt den Befehl `version` nicht und antwortet `ungueltig`. MXFlash behandelt das als „ältere Firmware“.
