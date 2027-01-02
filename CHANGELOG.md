# Änderungsverlauf der Firmware

Schema: Semantic Versioning, siehe [docs/versionierung.md](docs/versionierung.md). Neueste Version oben.

## 0.14.0

**Stufe A als Ausnahme: freigegeben** für Messwerte und Anzeige (Entscheidung vom 2027-01-02), nur mit IPv4, MQTT und Modbus TCP, ohne IPv6 und ohne Gassensoren. Langer Lauf über 18,5 Stunden ohne Ausfall, aber mit vier Lücken von je 4,6 s an einem Abend. Der Maßstab erlaubt höchstens eine in 8 Stunden. Vermutete Ursache ist ein volles WLAN, siehe [docs/modbus.md](docs/modbus.md).

Neu
- **Statusanzeige mit den drei kleinen LEDs:** Grün (Wi-Fi) zeigt das WLAN, Blau (Azure) MQTT, Gelb (User) Modbus. Dunkel heißt ausgeschaltet, ein kurzer Blitz alle 2 s heißt „wartet auf Verbindung“, Dauerlicht heißt verbunden. Siehe [docs/leds.md](docs/leds.md).
- Die gelbe LED bleibt schaltbar. Ab dem ersten Befehl über MQTT oder Modbus gilt bis zum Neustart nur noch der Befehl.
- `version` meldet die Funktion `statusled`.

Geändert
- **Anzeige nach dem Start:** Sind MQTT und Modbus eingeschaltet, wechselt die RGB-LED zwischen Blau und Orange, bisher leuchtete sie grün. So steht jede Farbe überall für dasselbe.
- **Gelbe LED:** Ist Modbus eingeschaltet, ist sie nach dem Start nicht mehr dunkel.

## 0.13.0

**Stufe A: freigegeben** für Messwerte und Anzeige, nur mit IPv4, MQTT und Modbus TCP, ohne IPv6 und ohne Gassensoren. Langer Lauf am 2026-12-31/2027-01-01: 11 Stunden unter Last ohne Lücke und ohne Ausfall, siehe [docs/modbus.md](docs/modbus.md). Der Lauf fand ohne IPv6 statt. IPv6 ist am Board nur im Kurztest geprüft.

Neu
- **IPv6 zusätzlich zu IPv4**, ab Werk aus (`ipv6 ein`). Das Board bildet seine Adressen selbst aus den Präfixen des Routers. Siehe [docs/ipv6.md](docs/ipv6.md).
- Über IPv6 gehen Ping und Modbus. Modbus nimmt das Board dort nur aus `fe80::/64` und dem eigenen ULA-Netz an. MQTT läuft weiter über IPv4.
- **Displayseite für IPv6:** bei eingeschaltetem IPv6 mit dem zweiten Druck auf Taste A.
- `status` zeigt die Zeile `IPv6:`, `version` meldet die Funktion `ipv6`.

Geändert
- Der gesamte eigene Code ist auf Größe übersetzt (`-Os`), ausgenommen die Rechenteile für Anmeldung und Prüfsummen. Nur so passt IPv6 in die ersten fünf Flash-Sektoren.

## 0.12.0

**Nur für Demo und Test** (Stufe C). In Arbeit, am Board nur im Kurztest geprüft.

Neu
- **Luftdruck** (LPS22HB), **Drehrate** (LSM6DSL) und **Empfangspegel** des Routers am Board, über MQTT und Modbus. Siehe [docs/sensoren-tasten.md](docs/sensoren-tasten.md).
- MQTT: `telemetry` enthält zusätzlich `p` und `rssi`. Neu ist `motion` mit Beschleunigung, Drehrate und Magnetfeld.
- Modbus: Register 25 bis 31 und die Gültig-Bits 5 bis 7. Die Tabelle bleibt Fassung 1.
- **Tasten A und B:** Jeder Druck wird über MQTT gemeldet und für Modbus gezählt.
- **Displayseiten:** Taste A zeigt das Netzwerk, Taste B das Gerät. Lang B schaltet das Display aus und ein.
- Home Assistant bekommt Luftdruck, Empfangspegel und die Tasten angemeldet. Das Broker-Konto braucht dafür das Schreibrecht auf `homeassistant/device_automation/%c/#`.
- `status` zeigt die Zeilen `Luftdruck:` und `Tasten:`, `version` meldet die Funktion `sensoren`.

Geändert
- Einen WLAN-Chip, der nicht mehr antwortet, bemerkt das Board nach höchstens etwa 13 s, vorher nach gut 30 s.

## 0.11.0

**Nur für Demo und Test** (Stufe C). In Arbeit, am Board nur im Kurztest geprüft.

Neu
- **Sendeleistung über MQTT und Modbus verstellen**, in Schritten von 0,25 dBm und höchstens bis zum gespeicherten Wert. Ab Werk aus, mit eigenem Schalter je Protokoll (`fernleistung_mqtt`, `fernleistung_modbus`). Siehe [docs/sendeleistung.md](docs/sendeleistung.md).
- Ein neuer Wert gilt 120 s auf Probe. Bleiben die Quittungen aus oder bricht das WLAN ab, geht das Board von selbst auf den zuletzt bestätigten Wert zurück.
- Die Verstellung steht nur im RAM. Nach einem Neustart gilt wieder der gespeicherte Wert.
- `status` zeigt die Zeile `Fernleistung:`, `version` meldet die Funktion `fernleistung`.

Geändert
- Befehle über MQTT dürfen bis zu 64 Zeichen lang sein, vorher 16.

## 0.10.0

**Nur für Demo und Test** (Stufe C). In Arbeit, noch ohne Dauerlauf.

Neu
- **WLAN ohne aufgespielte Chip-Firmware:** Ist der Chip-Bereich leer oder enthält er noch Werksinhalt, nimmt das Board die Chip-Firmware 5.90.230.10, die der Hersteller im externen Flash abgelegt hat. Zugelassen ist genau eine SHA-256-Prüfsumme, sonst bleibt der Funk aus. Der externe Flash wird nur gelesen.
- Eine aufgespielte Chip-Firmware geht weiterhin vor. Ist sie beschädigt, ersetzt das Board sie nicht still.
- `status` nennt den externen Flash in der Zeile `Chipfirmware:`.
- **Neue Schrift auf dem Display.** Zeilen und Inhalte sind gleich geblieben.

Geändert
- Eigener Displaytreiber statt des SSD1306-Fremdtreibers.
- Die Bibliothek von Mbed OS liegt nicht mehr bei. Wer sie braucht, lädt sie selbst herunter, siehe [docs/compliance/chip-firmware-extern.md](docs/compliance/chip-firmware-extern.md). `tools/chipfw_from_lib.py` verlangt jetzt ihren Pfad.
- lwIP wird auf kleine Größe übersetzt. Zusammen sind rund 20 000 Byte frei statt 4 348.

## 0.9.0

**Nur für Demo und Test** (Stufe C). Eigene WPA2-Anmeldung, siehe [docs/plan-weitergebbare-chipfirmware.md](docs/plan-weitergebbare-chipfirmware.md), Teil B.

Neu
- **Das Board rechnet die WPA2-Anmeldung selbst.** Bisher erledigte das der WLAN-Chip. Nur WPA2 mit AES, wie bisher. Der Chip verschlüsselt weiterhin die Funkdaten.
- Ein falsches Kennwort erkennt das Board jetzt auch dann, wenn der Router die Verbindung ohne Begründung ablehnt.
- `status` zeigt die Zeile `WPA2:`, siehe [docs/wlan-diagnose.md](docs/wlan-diagnose.md).

Geändert
- Nach dem Start rechnet das Board einige Sekunden am Schlüssel aus Netzname und Kennwort, in kleinen Schritten neben den Messungen. Beim erneuten Verbinden entfällt das.
- In der Zeile `WLAN:` heißt die Nachfrage bei stiller Verbindung jetzt Schritt 41 statt 38.
- `bcm_drv.c` wird auf kleine Größe übersetzt, sonst passt das Abbild nicht.

Geprüft
- 9 Stunden unter Last ohne Ausfall des WLAN-Chips. Nach zwei Abmeldungen durch den Router verband sich das Board von selbst neu.
- Nicht am Board beobachtet: ein Wechsel des Gruppenschlüssels durch den Router. Er ist nur am Host gegen `hostapd` geprüft.

## 0.8.0

**Nur für Demo und Test** (Stufe C). Vorbereitung für die Weitergabe, siehe [docs/plan-weitergebbare-chipfirmware.md](docs/plan-weitergebbare-chipfirmware.md).

Neu
- **Zweite Chip-Firmware zugelassen:** 5.90.230.24 aus einer Bibliothek von Mbed OS 6.17.0. Die bisherige 5.90.230.38 läuft weiter.
- **Kalibrierdaten aus dem Werksbestand:** Enthält der Chip-Bereich keine, sucht das Board sie in seinem eigenen Flash und nimmt sie nur bei passender Prüfsumme an. Fehlen sie, bleibt der Funk aus.
- `status` zeigt die Zeile `Chipdaten:` mit der Länge der Chip-Firmware und der Herkunft der Kalibrierdaten.
- Werkzeug `tools/chipfw_from_lib.py` entnimmt die Chip-Firmware aus der unveränderten Bibliothek von Mbed OS.

## 0.7.2

**Nur für Demo und Test** (Stufe C), bis ein längerer Lauf das Ergebnis bestätigt.

Behoben
- **SDIO: Nach jedem Schreiben wartet das Board jetzt, bis der WLAN-Chip den Empfang quittiert und die Datenleitung freigibt.** Bisher kam der nächste Befehl gelegentlich zu früh. Das ist wahrscheinlich die Ursache der WLAN-Ausfälle: In 1 h unter Last kein Ausfall statt bisher 3 bis 5, siehe [docs/modbus.md](docs/modbus.md).
- Ein vom Chip abgelehnter Block fällt jetzt auf und wird als Fehler behandelt.

Neu
- `status` zeigt die Zeile `SDIO-Schreiben:`, siehe [docs/wlan-diagnose.md](docs/wlan-diagnose.md).

## 0.7.1

**Nur für Demo und Test** (Stufe C). Reine Diagnose für die WLAN-Ausfälle, am Ablauf im Normalbetrieb ändert sich nichts.

Behoben
- `Start:` meldet nach dem Einschalten am USB-Anschluss eines Rechners `Einschalten` statt `Reset-Taste` (am Board geprüft, 2026-12-30). Folge der Lösung: Wer in den ersten 10 Sekunden nach dem Einschalten die Reset-Taste drückt, liest ebenfalls `Einschalten`. Siehe [docs/fernneustart.md](docs/fernneustart.md).

Neu
- `status` zeigt die Rohwerte zum Startgrund, die Zahl der Starts seit dem Einschalten und die Laufzeit davor (`Startwerte:`).
- `status` zeigt den Tiefststand der 3,3-V-Versorgung und zählt Einbrüche (`Versorgung mV:`).
- Nach einem Ausfall des WLAN-Chips liest das Board dessen Speicher aus, bevor es ihn ausschaltet (höchstens 300 ms), und meldet Absturzdaten und das Ende des Chipprotokolls auf der Konsole (`Chipspeicher:`, `Chip>`). Siehe [docs/wlan-diagnose.md](docs/wlan-diagnose.md).

## 0.7.0

**Nur für Demo und Test** (Stufe C), wie 0.6.0. Am Board geprüft (2026-12-30): Konfiguration bleibt erhalten, Kürzel in allen vier Fällen, Speicherwerte.

Neu
- `status` nennt den Speicherverbrauch (`Speicher:`), die verbundenen Protokolle (`Verbunden:`) und die Sekunden seit dem Start (`Laufzeit:`). MXFlash 0.9.0 zeigt das in einem Fenster.
- Der Höchststand des Stapelspeichers wird seit dem Start gemessen.

Geändert
- **Display ohne invertierte Zeichen.** Die letzten beiden Stellen der ersten Zeile zeigen weiter die eingeschalteten Protokolle. Neu zeigen die letzten beiden Stellen der zweiten Zeile, was tatsächlich verbunden ist: `MQ`, `MB`, `BI` oder `--`. Siehe [docs/leds.md](docs/leds.md).
- Zweite Zeile: Bei mehr als 18 Zeichen (starke Bewegung) steht `A-1999 …` statt `ACC -1999 …`, damit das Kürzel Platz hat. Bei Ausfall des Sensors steht `ACC --- LSM6DSL`.
- Textausgabe und Hauptschleife werden klein übersetzt. Das Abbild ist dadurch kleiner als bei 0.6.0, siehe [docs/speicherbudget.md](docs/speicherbudget.md).

## 0.6.0

**Nur für Demo und Test** (Stufe C), siehe [docs/modbus.md](docs/modbus.md). Am Verhalten der WLAN-Verbindung ändert sich nichts.

Am Board geprüft (2026-12-30): Neustart über Konsole, Modbus und MQTT, Sperrzeit und Ablehnungen, gespeicherte MQTT-Nachricht ohne Neustartschleife. Nach dem Einschalten am USB-Anschluss eines Rechners meldet `Start:` `Reset-Taste` statt `Einschalten` (bekannte Grenze, ohne Folgen für den Betrieb).

Neu
- **Neustart über MQTT und Modbus**, Vorgabe: aus. Siehe [docs/fernneustart.md](docs/fernneustart.md). MQTT: `RESET` an `homesphere/edge/<knoten>/sys/reboot/set`. Modbus: Code aus Register 110 lesen und mit Funktion 06 in Register 111 schreiben. Frühestens 60 s nach dem Start.
- Konsolenbefehle `fernneustart ein|aus` und `neustart` (sofort, unabhängig vom Schalter). `version` nennt die Funktion `fernneustart`.
- `status` nennt den Grund des letzten Starts (`Start:`) und den Zustand des Fernneustarts.
- `config_record.py`: Name `fernneustart`.

Geändert
- Konfigurationssatz: Byte 22, Bit 4 = Fernneustart ein. Vorhandene Konfigurationen gelten unverändert weiter.

Hinweis
- **Das Konto des Boards am Broker braucht ein weiteres Recht:** `homesphere/edge/%c/sys/reboot/set` lesen. Ohne eingeschalteten Fernneustart ist es nicht nötig.
- Firmware vor 0.6.0 lehnt eine Konfiguration mit eingeschaltetem Fernneustart als ungültig ab.

## 0.5.3

Am Board: drei Ausfälle in 1 h unter Last, eine Verbesserung ist nicht belegt. Die Diagnose zeigt, dass die Störung im WLAN-Chip liegt, siehe [docs/modbus.md](docs/modbus.md).

Geändert
- WLAN-Treiber: Bei stehender Verbindung liest er den Empfangskanal nur noch, wenn der Chip etwas gemeldet hat, und sonst einmal je Sekunde zur Sicherheit (bisher zehnmal je Sekunde).
- Nach einem gescheiterten Empfang wartet er, bis der Chip den Rahmen verworfen hat, und liest dann zuerst den Status.

Neu
- `status` zählt die Lesezugriffe auf den Empfangskanal nach Anlass und nennt die Umstände des letzten Fehlers. Siehe [docs/wlan-diagnose.md](docs/wlan-diagnose.md).

## 0.5.2

Behoben
- WLAN-Verbindung: Antwortet der Chip beim Lesen eines Statusregisters nicht, bricht der Treiber die Übertragung ab und wiederholt das Lesen bis zu zweimal, statt den Chip neu zu starten. **Am Board wirkungslos: 0 von 31 Aussetzern erholt**, siehe [docs/modbus.md](docs/modbus.md).
- Ein Fehler beim Lesen einer Nachricht der Chip-Firmware wurde bisher übergangen. Er löst jetzt dieselbe Erholung aus.

Neu
- `status` nennt Erfolg und Misserfolg der Erholung und die letzten sechs Busfehler einzeln. Siehe [docs/wlan-diagnose.md](docs/wlan-diagnose.md).

## 0.5.1

Neu
- Diagnose der WLAN-Verbindung: `status` nennt Grund, Schritt und auslösende Meldung des letzten Abbruchs und den ersten Busfehler. Jeder Abbruch erscheint auch von selbst auf der Konsole. Siehe [docs/wlan-diagnose.md](docs/wlan-diagnose.md). Am Verhalten der Verbindung ändert sich nichts.

## 0.5.0

Neu
- **Modbus TCP** (Server, Port 502), zusätzlich zu MQTT oder statt MQTT. Vorgabe: aus. Siehe [docs/modbus.md](docs/modbus.md).
- **LEDs schaltbar** über MQTT und Modbus: gelbe Benutzer-LED ein/aus, RGB-LED ein/aus und Farbe. Home Assistant legt zwei Lichter von selbst an. Siehe [docs/leds.md](docs/leds.md).
- **Protokollanzeige:** Die RGB-LED zeigt nach dem Start und nach dem Speichern 5 s lang Blau (MQTT), Orange (Modbus) oder Grün (beides). Das Display zeigt dasselbe dauerhaft am Ende der ersten Zeile: `MQ` nur MQTT, `MB` nur Modbus TCP, `BI` bimodal (beide parallel), `--` Netz aus. Invertierte Zeichen melden eine bestehende Verbindung, bei `BI` je Buchstabe (`B` MQTT, `I` Modbus).
- Konsolenbefehle `modbus ein|aus` und `mqtt ein|aus`, `broker` ohne Angabe löscht die Broker-Angaben. `version` nennt die Funktionen `modbus` und `led`.
- `status` nennt `Modbus:`, `LED:`, `MQTT:` und `Netzpuffer:`.
- `config_record.py`: Namen `modbus` und `mqtt`. Neues Abnahmewerkzeug `tools/modbus_probe.py`.

Geändert
- Konfigurationssatz: Byte 22, Bit 2 = Modbus ein, Bit 3 = MQTT aus. Vorhandene Konfigurationen gelten unverändert weiter.
- MQTT-Client: Nachrichten, die auf mehrere TCP-Segmente verteilt ankommen, führen nicht mehr zur Trennung.
- Wartende Modbus-Rahmen machen MQTT Platz, wenn der WLAN-Chip kein Sendeguthaben hat.
- Display bei ausgefallenem HTS221: `T --- H --- HTS221` statt `T --- H --- (HTS221)`, damit das Kürzel Platz hat.
- `tests/host/build.sh` lässt unabhängige Teile gleichzeitig laufen und nimmt einzelne Teile als Angabe an.

Hinweis
- **Das Konto des Boards am Broker braucht neue Rechte:** `homesphere/edge/%c/led/+/set` lesen, `homeassistant/light/%c/#` schreiben. Ohne sie laufen die Messwerte weiter, die LEDs reagieren aber nicht auf MQTT.
- **Modbus hat keine Anmeldung und keine Verschlüsselung.** Nur im vertrauenswürdigen Netz einschalten.
- Firmware vor 0.5.0 lehnt eine Konfiguration mit Modbus ein oder MQTT aus als ungültig ab.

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
