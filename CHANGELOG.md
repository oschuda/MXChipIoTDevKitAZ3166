# Änderungsverlauf der Firmware

Schema: Semantic Versioning, siehe [docs/versionierung.md](docs/versionierung.md). Neueste Version oben.

## 0.2.0

Neu
- Gassensor **SGP30** (eCO2 in ppm, TVOC in ppb) an I2C1 (PB8/PB9, Adresse `0x58`), zuschaltbar. Vorgabe: **aus**. Siehe [docs/gassensor.md](docs/gassensor.md).
- Konsolenbefehl `gassensor ein|aus` (wirkt nach `speichern`), `zeigen` nennt den Zustand.
- Konfigurationssatz: Byte 22 trägt jetzt Optionen (Bit 0 = Gassensor). Fassung (2) und Länge (316) bleiben. Frühere Sätze (Byte 22 = 0) bleiben gültig.
- Telemetrie mit Gassensor: zusätzlich `"c"` (eCO2) und `"o"` (TVOC). Home-Assistant-Anmeldungen `sgp30_eco2` und `sgp30_tvoc`.
- Versionsnummer: Konsolenbefehl `version`, Zeile `Firmware:` bei `status`, Text `EDGENODE-FW/0.2.0` im Abbild.
- I2C-Treiber: `i2c1_poll_read()` (Lesen ohne Registeradresse).

Geändert
- MQTT-Ausgangswarteschlange: 6 statt 4 Einträge (online + vier Discovery + Reserve).

Hinweis
- Eine Konfiguration mit gesetzter Gassensor-Option lehnt eine ältere Firmware (vor 0.2.0) als ungültig ab.
- Noch **nicht am Board geprüft**: Gassensor am echten Bus, `i2c1_poll_read()`. Host-Tests bestehen (`tests/host`, darunter `test_sgp30.c`).

## 0.1.x (ohne Versionsnummer)

Stand bis zum Commit `d6cb24f`: Sensoren, OLED mit IP-Anzeige, eigener WLAN-Treiber, MQTT, Home-Assistant-Anmeldung, Konfigurationskonsole.
