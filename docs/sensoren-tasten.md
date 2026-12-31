# Luftdruck, Drehrate, Empfangspegel, Tasten und Displayseiten

Ab Firmware 0.12.0. Marken: `[BEWIESEN]` (am Host oder am Board geprüft), `[UNBEKANNT]`.

## Neue Messwerte

| Wert | Sensor | MQTT | Modbus | Hinweis |
|---|---|---|---|---|
| Luftdruck in hPa | LPS22HB | `telemetry`, Feld `p` | Register 25 (× 10) | Druck am Ort des Boards, **nicht auf Meereshöhe umgerechnet**. Wetterdienste nennen den umgerechneten Wert |
| Empfangspegel in dBm | WLAN-Chip | `telemetry`, Feld `rssi` | Register 29 | So stark hört das **Board** den Router. Was der Router vom Board hört, zeigt nur der Router |
| Drehrate X, Y, Z in °/s | LSM6DSL | `motion`, Feld `gyr` | Register 26 bis 28 (× 10) | Rohwert ohne Abgleich, auch in Ruhe nicht genau 0 |
| Beschleunigung X, Y, Z in mg | LSM6DSL | `motion`, Feld `acc` | Register 6 bis 8 (wie bisher) | |
| Magnetfeld X, Y, Z in mG | LIS2MDL | `motion`, Feld `mag` | Register 9 bis 14 (wie bisher) | |

- Alle Werte außer dem Pegel entstehen alle 3 s. Bewegungswerte sind **Momentaufnahmen**: Eine kurze Drehung oder ein Stoß zwischen zwei Messungen bleibt unbemerkt.
- Der Pegel wird alle 10 s abgefragt, das erste Mal 2 s nach dem Verbinden.
- Fällt der Drucksensor aus, fehlt nur der Druck. Einen Sensorabbruch löst er nicht aus. Dasselbe gilt für die Drehrate.
- Ungültige Werte fehlen in den MQTT-Nachrichten. Bei Modbus ist das Gültig-Bit in Register 1 maßgeblich: 5 Druck, 6 Drehrate, 7 Pegel.

Beispiele:

```
homesphere/edge/<id>/telemetry  {"v":1,"t":21.5,"h":45.0,"p":1013.2,"rssi":-52}
homesphere/edge/<id>/motion     {"v":1,"acc":[12,-7,1003],"gyr":[-0.3,1.2,0.0],"mag":[-212,431,-88]}
```

`motion` wird mit QoS 0 gesendet, nicht retained und nur, wenn gerade nichts anderes wartet.

## Tasten

| Taste | kurz gedrückt | lang gedrückt (ab 1 s) |
|---|---|---|
| A | Seite „Netzwerk“, noch einmal: zurück | wie kurz |
| B | Seite „Gerät“, noch einmal: zurück | Display aus, noch einmal lang: wieder ein |

- Ist das Display aus, schaltet auch ein kurzer Druck auf eine der Tasten es wieder ein.
- Jeder Druck wird gemeldet, unabhängig vom Display:
  - MQTT: `homesphere/edge/<id>/button/a` oder `…/button/b` mit dem Inhalt `press`, QoS 0, nicht retained. Ohne Verbindung geht die Meldung verloren.
  - Modbus: Register 30 (A) und 31 (B) zählen die Drücke seit dem Start. Nach 65 535 beginnen sie wieder bei 0.
- Die Tasten lösen am Board sonst nichts aus, vor allem keinen Neustart und keine Änderung der Einstellungen.

## Displayseiten

| Seite | Inhalt |
|---|---|
| 1, Vorgabe | Messwerte wie bisher, dazu Luftdruck in Zeile 4. Während des Verbindens stehen dort die Zustände von WLAN und MQTT |
| 2, Taste A | IP-Adresse, Subnetzmaske, Gateway, DNS |
| 3, Taste B | MAC-Adresse, Laufzeit, WLAN-Name, Firmware und Empfangspegel |

- Nach 30 s erscheint wieder Seite 1.
- Die WLAN-Sperre und ein Sensorabbruch gehen vor und erscheinen auf jeder Seite, auch bei ausgeschaltetem Display.
- **Seite 2 und 3 zeigen Angaben zu Ihrem Netz.** Auf Fotos des Boards sind sie lesbar.

## Home Assistant

Luftdruck und Empfangspegel erscheinen als Sensoren, die Tasten als Auslöser für Automationen (`device_automation`, „kurz gedrückt“). Bewegungswerte werden nicht angemeldet. Das Broker-Konto des Boards braucht dafür zusätzlich `pattern write homeassistant/device_automation/%c/#`, siehe [mqtt-anbindung.md](mqtt-anbindung.md). Ob die installierte Version die Anmeldungen annimmt, ist `[UNBEKANNT]`.

## Diagnose

`status` zeigt:

```
Luftdruck: ok Fehler 0
Tasten: A 2 B 1 Pins PA4 1 PA10 1
```

`Pins` sind die Pegel in diesem Moment, 0 = gedrückt: PA4 Taste A, PA10 Taste B.

## Prüfstand

- `[BEWIESEN]` am Host: Umrechnung, Ausfälle, Entprellung, Seitenwechsel, Nachrichten, Register, Pegelabfrage gegen den simulierten Chip.
- `[BEWIESEN]` am Board (2026-12-31): Taste A liegt an PA4, Taste B an PA10. Seitenwechsel und Ausschalten des Displays funktionieren (Nutzerbestätigung). Luftdruck, Drehrate und Empfangspegel kommen über MQTT und Modbus an, die Anmeldungen für Home Assistant liegen im Broker.
- `[UNBEKANNT]`: die Meldungen `button/a` und `button/b` wurden am Board nicht mitgelesen, nur die Zähler. Am Host sind sie geprüft.
- `[UNBEKANNT]`: Genauigkeit des Luftdrucks, sie ist mit keinem Vergleichsgerät geprüft.

## Nebenwirkung der Pegelabfrage

Einen Chip, der gar nicht mehr antwortet, bemerkt das Board jetzt nach höchstens etwa 13 s statt nach gut 30 s `[BEWIESEN]` (Host). Lehnt der Chip nur die Pegelabfrage ab, fehlt der Wert, und die Verbindung bleibt.
