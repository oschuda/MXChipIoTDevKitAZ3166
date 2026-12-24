# Änderungsverlauf der Firmware

Schema: Semantic Versioning, siehe [docs/versionierung.md](docs/versionierung.md). Neueste Version oben.

## 0.4.0

Neu
- **Eigene MAC-Adresse je Board** (Serienbetrieb), Vorgabe: keine, der Chip behält seine Adresse. Siehe [docs/mac-adresse.md](docs/mac-adresse.md).
- Konsolenbefehl `mac <aa:bb:cc:dd:ee:ff>` und `mac chip`; `zeigen` nennt `MAC:`; `version` nennt die Funktion `mac`.
- Datensatz: **Fassung 3 (324 Byte)** nur mit gesetzter MAC-Adresse. Ohne MAC bleibt es bei Fassung 2 (316 Byte), bytegleich wie bisher. Beide Fassungen sind lesbar.
- Treiber: `cur_etheraddr` wird vor dem Einschalten des Funks gesetzt und zurückgelesen; Abweichung = Fehler `BCM_ERR_MAC`.
- `config_record.py`: Name `mac`.

Geändert
- Schreibroutine für Sektor 10/11 nimmt bis 324 Byte (81 Worte).

Hinweis
- Firmware vor 0.4.0 lehnt Fassung 3 als ungültig ab.
- Das Setzen der MAC-Adresse ist am Board **bewiesen** (Kaltstart, `ping` und `arp -a` zeigen die gesetzte Adresse). Löschen eines Sektors dort 0,89 bis 0,90 s, Watchdog-Budget eingehalten.

## 0.3.0

Neu
- Zweite Gassensor-Option: **Grove Multichannel Gas Sensor V2** (I2C `0x08`, NO2, Ethanol, VOC, CO als **Rohwerte**, keine ppm). Vorgabe: aus. Siehe [docs/multigas.md](docs/multigas.md).
- Konfigurationssatz: Byte 22, Bit 1 = Multichannel. Beide Optionen dürfen zugleich gesetzt sein. Fassung (2) und Länge (316) bleiben.
- Konsolenbefehl `multigas ein|aus`, `zeigen` nennt `Multigas:`, `version` nennt `Funktionen: gassensor multigas`.
- Telemetrie zusätzlich `"no2"`, `"eth"`, `"voc"`, `"co"`; Home-Assistant-Anmeldungen `mgas_no2`, `mgas_eth`, `mgas_voc`, `mgas_co`.

Geändert
- MQTT-Ausgangswarteschlange: 10 statt 6 Einträge. Discovery fasst bis zu acht Entitäten.
- `sys_netapp_measure_gas()`/`sys_netapp_gas()` ersetzt durch `sys_netapp_measure_gases()`/`sys_netapp_options()`.

Hinweis
- Firmware 0.2.x lehnt eine Konfiguration mit gesetztem Multigas-Bit als ungültig ab.
- Aufheizzeit des Moduls unbekannt (Annahme 30 s). **Nicht am Board geprüft.**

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
