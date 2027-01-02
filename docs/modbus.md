# Modbus TCP

Ab Firmware 0.5.0. Das Board ist Modbus-**Server** (Slave) auf Port 502 über WLAN. Steuerung, Leitsystem oder Home Assistant fragen Messwerte ab und schalten die LEDs. Marken: `[BEWIESEN]` (geprüft, am Host oder am Board, steht jeweils dabei), `[UNBEKANNT]`. Entscheidung und Gründe: [ADR-09](adr/ADR-09-modbus.md).

## Sicherheit

**Modbus TCP kennt weder Anmeldung noch Verschlüsselung.** Wer das Board im Netz erreicht, kann Messwerte lesen, die LEDs schalten, bei eingeschaltetem Fernneustart das Board neu starten und bei eingeschalteter Fernverstellung die Sendeleistung senken.

- Nur im vertrauenswürdigen Netz betreiben, möglichst in einem eigenen VLAN.
- Port 502 nie ins Internet freigeben oder weiterleiten.
- Konfiguration und Zugangsdaten sind über Modbus nicht erreichbar.
- Über IPv6 (ab 0.13.0, ab Werk aus) antwortet das Board nur Gegenstellen aus `fe80::/64` und dem eigenen ULA-Netz ([ipv6.md](ipv6.md)).

## Einschalten

| Betriebsart | `mqtt` | `modbus` | Broker |
|---|---|---|---|
| nur MQTT (Vorgabe) | ein | aus | Pflicht |
| nur Modbus | aus | ein | entfällt |
| beides | ein | ein | Pflicht |
| beides aus | aus | aus | wird beim Speichern abgelehnt |

Konsole: `modbus ein`, bei Bedarf `mqtt aus` und `broker` (ohne Angabe, löscht Broker, Port, Benutzer und Kennwort), dann `speichern`. In MXFlash (ab 0.7.0): Gruppe „Protokolle“. Neu flashen ist zum Umschalten nicht nötig. Beim Speichern fallen beide Protokolle kurz aus.

Das Board sollte eine **feste Adresse** haben (feste IP oder Reservierung im Router), weil die Gegenstelle es anspricht.

## Register (Fassung 1)

Adressen ab 0. Manche Programme zählen ab 1 oder schreiben 40001 für Register 0. Funktion 03 und 04 liefern in 0 bis 31 dasselbe.

| Adresse | Inhalt | Typ | ungültig |
|---|---|---|---|
| 0 | Fassung der Tabelle = 1 | uint16 | |
| 1 | Gültig-Bits: 0 Klima, 1 Beschleunigung, 2 Magnetfeld, 3 SGP30, 4 Multigas, ab 0.12.0: 5 Luftdruck, 6 Drehrate, 7 Empfangspegel | Bits | |
| 2–3 | Laufzeit in s | uint32 | |
| 4 | Temperatur in °C × 10 | int16 | `0x8000` |
| 5 | relative Feuchte in % × 10 | uint16 | `0xFFFF` |
| 6–8 | Beschleunigung X, Y, Z in mg | int16 | `0x8000` |
| 9–14 | Magnetfeld X, Y, Z in mG | 3 × int32 | `0x80000000` |
| 15 | eCO2 in ppm (SGP30) | uint16 | `0xFFFF` |
| 16 | TVOC in ppb (SGP30) | uint16 | `0xFFFF` |
| 17–20 | NO2, Ethanol, VOC, CO (Multigas, Rohwerte, keine ppm) | uint16 | `0xFFFF` |
| 21 | Alter der letzten Messung in s, `0xFFFF` = noch keine | uint16 | |
| 22–24 | Firmware: Major, Minor, Patch | uint16 | |
| 25 | Luftdruck in hPa × 10, nicht auf Meereshöhe umgerechnet (ab 0.12.0) | uint16 | `0xFFFF` |
| 26–28 | Drehrate X, Y, Z in °/s × 10 (ab 0.12.0) | int16 | `0x8000` |
| 29 | Empfangspegel des Routers am Board in dBm (ab 0.12.0) | int16 | `0x8000` |
| 30–31 | Tastendrücke A und B seit dem Start (ab 0.12.0) | uint16 | |
| 100–102 | Farbe der RGB-LED: Rot, Grün, Blau, je 0 bis 255. **Nur Funktion 03, 06 und 16** | uint16 | |
| 110–111 | Neustart, nur bei eingeschaltetem Fernneustart, siehe [fernneustart.md](fernneustart.md). **Nur Funktion 03, 111 auch 06** | uint16 | |
| 120–129 | Sendeleistung, nur bei eingeschalteter Fernverstellung (ab 0.11.0), siehe [sendeleistung.md](sendeleistung.md). **Nur Funktion 03** | uint16, 122–125 int16, 126–127 uint32 | `0x8000` |
| 130–132 | neue Sendeleistung anfordern. **Nur Funktion 16, alle drei zusammen, nicht lesbar** | uint32, int16 | |

**Maßgeblich ist das Gültig-Bit in Register 1**, nicht der Ersatzwert. Ein Gas-Rohwert kann auch echt `0xFFFF` sein, dann steht sein Bit auf 1.

Vor 0.12.0 waren die Register 25 bis 31 reserviert und immer 0, die Bits 5 bis 7 auch. Die Fassung der Tabelle bleibt 1. Mehr zu den Werten: [sensoren-tasten.md](sensoren-tasten.md).

**32-Bit-Werte: höherwertiges Wort zuerst.**

| Wert | erstes Register | zweites Register |
|---|---|---|
| 70000 | `0x0001` | `0x1170` |
| −212 | `0xFFFF` | `0xFF2C` |

Erscheint statt 70000 der Wert 292552705, vertauscht die Gegenstelle die Wörter. Dann dort die Wortfolge umstellen.

| Coil | Inhalt |
|---|---|
| 0 | gelbe Benutzer-LED. Ab 0.14.0 zeigt sie Modbus an, bis sie zum ersten Mal geschaltet wird ([leds.md](leds.md)) |
| 1 | RGB-LED |

## Funktionen

| Funktion | Zweck | Bereich |
|---|---|---|
| 01 | Coils lesen | 0–1 |
| 03 | Register lesen | 0–31, 100–102, 110–111, 120–129 |
| 04 | Register lesen | 0–31 |
| 05, 15 | Coils schreiben | 0–1 |
| 06, 16 | Register schreiben | 100–102 (111 nur mit 06, 130–132 nur mit 16) |

Mit 16 wechselt die Farbe in einem Schritt, mit 06 Kanal für Kanal. Schreiben gilt ganz oder gar nicht. Die Unit-ID wird nicht ausgewertet, nur zurückgegeben. Wie sich die LEDs verhalten: [leds.md](leds.md).

**Ausnahmen.** Der erste Fehler entscheidet:

1. Funktion unbekannt: **01**
2. Aufbau nicht stimmig (Länge, Anzahl laut Norm, Bytezahl): **03**
3. Adresse nicht vorhanden oder für diese Funktion nicht erlaubt: **02**
4. Wert unzulässig (Coil weder `0xFF00` noch `0x0000`, Farbe über 255, falscher Neustart-Code): **03**

Einzige weitere Ausnahme ist **06** (beschäftigt): richtiger Neustart-Code, aber das Board läuft noch keine 60 s.

| Beispiel, Funktion 16 | Antwort |
|---|---|
| Anzahl 0 | 03 |
| Start 99, falsche Bytezahl | 03 |
| Start 99, sonst stimmig | 02 |
| Start 100, Anzahl 4 | 02 |
| Start 99, ein Wert 256 | 02 |
| Start 100, Anzahl 3, ein Wert 256 | 03 |

## Verbindungen

- Höchstens **zwei Gegenstellen** gleichzeitig. Eine dritte wird abgewiesen, es sei denn, eine der beiden hat seit 10 s nichts gesendet: Dann ersetzt sie die am längsten stille. Wer seltener als alle 10 s abfragt, sollte das wissen.
- Das Board trennt nach 120 s Stille, nach 5 s bei einer unvollständigen Anfrage, bei einem ungültigen Kopf und wenn eine Gegenstelle ihre Antworten nicht abnimmt.
- Neue Messwerte gibt es etwa alle 3 s. Häufiger abzufragen bringt nichts, schadet aber nicht.
- `status` auf der Konsole zeigt `Modbus:` (Gegenstellen, Anfragen, Ausnahmen, abgewiesen, getrennt) und `Netzpuffer:`.

## MQTT und Modbus gleichzeitig: Was geht verloren?

Beide Protokolle laufen gleichzeitig ohne Verlust, **solange die Funkverbindung steht und der Broker erreichbar ist**. Messreihe im Simulator mit der echten Firmware-Logik samt lwIP, je Zeile 300 s mit 100 Messwerten und einem LED-Befehl alle 7 s über MQTT `[BEWIESEN]` für den Simulator (`test_edge_net.c`, `n19_matrix`):

| Bedingung | Messwerte verloren | größte Verspätung | Modbus-Anfragen, davon ohne Antwort |
|---|---|---|---|
| ohne Modbus | 0 | 0,1 s | – |
| 2 Gegenstellen, je 1 Abfrage/s | 0 | 0,1 s | 600, 0 |
| 2 Gegenstellen, je 10 Abfragen/s | 0 | 0,1 s | 6 000, 0 |
| 2 Gegenstellen, je 100 Abfragen/s | 0 | 0,1 s | 60 000, 0 |
| 5 % der Funkrahmen verloren, ohne Modbus | 0 | 1,4 s | – |
| 5 % verloren, 2 × 10 Abfragen/s | 0 | 1,4 s | 3 188, 0 (Antwort bis 4,5 s) |
| 20 % verloren, ohne Modbus | 0 | 17 s | – |
| 20 % verloren, 2 × 1 Abfrage/s | 9 | 24 s | 384, 0 (Antwort bis 21 s), MQTT einmal neu verbunden |
| Broker 20 s weg, ohne Modbus | 11 | – | – |
| Broker 20 s weg, 2 × 1 Abfrage/s | 11 | – | 600, 0 |

**Schlimmster Augenblick: Wiederverbindung zum Broker** (`n20_burst`). Zwölfmal hintereinander treffen 15 Pflichtmeldungen (zehn Anmeldungen, `online`, drei LED-Zustände, Abonnement), fünf LED-Befehle und Messwerte auf Modbus-Last:

| Modbus dabei | fehlende Meldungen | LED-Befehle ausgeführt |
|---|---|---|
| keines | 0 | 60 von 60 |
| 2 Gegenstellen ohne Pause | 0 | 60 von 60 |
| 2 Gegenstellen, Abfragen im selben Takt wie die Messwerte | 0 | 60 von 60 |
| 1 fragt, 1 nimmt keine Antworten ab | 0 | 60 von 60 |
| dasselbe mit halbem Sendeguthaben des WLAN-Chips | 0 | 60 von 60 |

Die Anmeldungen waren in jedem Fall nach 4,4 s vollständig, mit und ohne Modbus gleich schnell.

Daraus folgt:

- **Zugesichert** (der Test wird sonst rot): kein Verlust bei ungestörtem Funk, zwei Gegenstellen und bis zu 100 Abfragen je Sekunde und Gegenstelle. Empfohlen ist eine Abfrage je Sekunde, denn neue Werte gibt es nur alle 3 s.
- **Ein Wechselbetrieb** (zum Beispiel alle 5 s ein anderes Protokoll) ist nicht nötig. Er würde Steuerungen ständig trennen. Auch ein zeitlicher Versatz bringt im Simulator keinen messbaren Vorteil.
- **Gestörter Funk** verzögert zuerst, erst starker Verlust kostet Messwerte. Zeitgrenze der Gegenstelle auf mindestens 5 s stellen. Die 20-%-Zeilen sind je ein einzelner Lauf; ob Modbus den Abbruch mitverursacht hat, lässt sich daraus nicht ableiten.
- **Ausfall von WLAN oder Broker:** Das Board speichert keine Messwerte. Was währenddessen gemessen wird, fehlt beim Broker, mit und ohne Modbus. LED-Befehle aus dieser Zeit kommen nicht an. Fällt nur der Broker aus, läuft Modbus weiter.
- **Modbus liefert Momentaufnahmen.** Seltener als alle 3 s abgefragt, fehlen der Gegenstelle Zwischenwerte. Register 21 (Alter) zeigt, wie frisch die Werte sind.
- **Simulator und Board:** Den echten Funk bildet der Simulator nicht nach.
- **Beide Protokolle setzen aus** beim Speichern der Konfiguration und beim Sensorabbruch.

Am Board erkennt man Verluste in `status`: `MQTT:` (Verbindungen, ersetzte Messwerte, verworfene Meldungen), `Modbus:` (abgewiesen, getrennt) und `Netzpuffer:` (Fehler, verworfen).

## Home Assistant

```yaml
modbus:
  - name: edgenode
    type: tcp
    host: <ADRESSE-DES-BOARDS>
    port: 502
    sensors:
      - name: EdgeNode Temperatur
        address: 4
        data_type: int16
        scale: 0.1
        precision: 1
        unit_of_measurement: "°C"
        device_class: temperature
        nan_value: 0x8000
      - name: EdgeNode Luftfeuchte
        address: 5
        data_type: uint16
        scale: 0.1
        precision: 1
        unit_of_measurement: "%"
        device_class: humidity
        nan_value: 0xFFFF
      - name: EdgeNode Magnetfeld X
        address: 9
        data_type: int32        # ohne swap
        unit_of_measurement: mG
    switches:
      - name: EdgeNode LED gelb
        address: 0
        write_type: coil
        verify:
```
`[UNBEKANNT]`: Das Beispiel lief noch nicht gegen eine Home-Assistant-Instanz. Für die LEDs ist MQTT bequemer, weil Home Assistant dort den Farbwähler von selbst anlegt.

## SPS

Anleitung für Bosch Rexroth MLC und XM: [sps-rexroth-mlc-xm.md](sps-rexroth-mlc-xm.md).

## Prüfen

`tools/modbus_probe.py` braucht nur Python 3:
```
python3 tools/modbus_probe.py <adresse> lesen
python3 tools/modbus_probe.py <adresse> farbe 255 128 0
python3 tools/modbus_probe.py <adresse> led rgb ein
python3 tools/modbus_probe.py <adresse> leistung
python3 tools/modbus_probe.py <adresse> leistung 17 40
python3 tools/modbus_probe.py <adresse> regeln
python3 tools/modbus_probe.py <adresse> verbindung
python3 tools/modbus_probe.py <adresse> last --sekunden 60 --pause 1
```

Quelltext: `firmware/app/phase2/modbus_pdu.c` (Protokoll), `firmware/net/modbus_tcp.c` (Verbindungen). Tests: `test_modbus_pdu.c`, `test_edge_net.c` (n15 bis n18), `test_modbus_probe.sh`.

## Am Board geprüft (2026-12-29, Firmware 0.5.0)

| Prüfung | Ergebnis |
|---|---|
| Update von 0.4.0 | Konfiguration und WLAN-Chipfirmware erhalten, MQTT verbindet sich wie bisher `[BEWIESEN]` |
| `modbus_probe.py regeln` / `verbindung` | 13 von 13 / 12 von 12 `[BEWIESEN]` |
| LED-Befehle über MQTT und Modbus | Zustand jeweils auf beiden Wegen richtig gemeldet, 3 ungültige Befehle ignoriert `[BEWIESEN]`. Farbe und Helligkeit an der LED selbst: `[UNBEKANNT]`, Sichtprüfung steht aus |
| Nur Modbus, 55 s, 2 Gegenstellen | 220 Anfragen, 0 Fehler, im Mittel 9,8 ms |
| Beide Protokolle, 1 h, 2 Gegenstellen im Sekundentakt | 7 166 Anfragen, 6 Zeitüberschreitungen, im Mittel 9,4 ms. 1 199 Messwerte empfangen, 3 Lücken von 8 bis 10 s. 57 von 58 LED-Befehlen angekommen |
| Speicher nach dieser Stunde | Heap höchstens 1 848 von 8 192 Byte, Empfangspuffer 2 von 8, keine fehlgeschlagene Anforderung |
| Speichern der Konfiguration | Flash-Löschen 0,89 s, Budget eingehalten. Danach ist das Board rund 10 bis 20 s nicht erreichbar |

**Alle Verluste dieser Stunde fallen in drei Verbindungsabbrüche.** Dazwischen ging nichts verloren.

- Der Treiber zählte dabei 2 Ausfälle des WLAN-Chips, die SDIO-Fehler stiegen von 4 auf 16. Ursache: `[UNBEKANNT]`.
- **Die Abbrüche sind nicht neu.** Nach dem Protokoll des Testbrokers gab es sie vom 25. bis 28.12. mit älterer Firmware 0,7- bis 1,3-mal je Stunde, höchstens 5-mal innerhalb von 60 Minuten `[BEWIESEN]`. Am WLAN-Treiber hat 0.5.0 nichts geändert. Ob die Modbus-Last sie häufiger macht, lässt eine einzelne Stunde nicht erkennen `[UNBEKANNT]`.
- **Folge für den Betrieb:** Steuerungen müssen Ausfälle von rund 10 s vertragen und danach neu verbinden. Ein LED-Befehl über MQTT während eines Abbruchs geht verloren. Der gemeldete Zustand zeigt, ob er angekommen ist.

### Maßstab für die Freigabe

Festgelegt am 2026-12-29 vor dem Ergebnis des 8-Stunden-Laufs mit Firmware 0.5.1 (je 4 h ohne und mit Modbus-Last, stündlich wechselnd). Es gilt die schlechteste zutreffende Stufe.

| Stufe | Bedingungen |
|---|---|
| **A: Freigabe** für Messwerte und Anzeige | höchstens 1 Lücke in 8 h, keine über 15 s; kein Ausfall des WLAN-Chips; keine Warnung zu Netzpuffern |
| **B: eingeschränkt**, nur für Anlagen, die solche Ausfälle vertragen | höchstens 2 Lücken/h in jeder Phase, keine über 30 s, jede ohne Eingriff beendet; Ursache geklärt; höchstens ein Ausfall des WLAN-Chips |
| **C: nur Demo und Test** | alles andere, immer bei: WLAN-Sperre, unerwartetem Neustart, mindestens zwei Chip-Ausfällen mit steigenden SDIO-Fehlern ohne wirksame Gegenmaßnahme, ungeklärter Ursache einer Lücke, einer Lücke über 30 s, fehlgeschlagener Pufferanforderung, deutlich mehr Lücken unter Last |

- Lücke: mehr als 4,5 s zwischen zwei MQTT-Messwerten (Takt 3 s).
- Steigt der Heap-Höchststand nach der ersten Laststunde weiter, ist das eine Warnung und schließt Stufe A aus, bis sie erklärt ist.
- Ereignisse an einem Phasenwechsel werden getrennt ausgewiesen und keiner Phase zugeschlagen.
- **„Deutlich mehr Lücken unter Last“** heißt: mindestens die doppelte Rate je Stunde **und** bei gleicher Rate mit weniger als 5 % Wahrscheinlichkeit durch Zufall zu erklären (einseitiger Binomialtest über die Messdauer). Trifft nur eines zu, lautet das Ergebnis „nicht trennscharf“, nicht „kein Einfluss“. Bei rund fünf Lücken je Phase fällt erst etwa das Dreifache sicher auf.
- **Eine einzige Lücke über 30 s ergibt Stufe C**, auch wenn sie an einem Phasenwechsel liegt oder die Rate niedrig ist.
- Antwortzeiten von Modbus gelten nur für beantwortete Anfragen. Zeitüberschreitungen zählen getrennt.
- **Keine Stufe gilt für sicherheitsrelevante Steuerungen.** Modbus hat keine Anmeldung, WLAN keine garantierte Verfügbarkeit.
- Der Fernneustart (0.6.0) ersetzt keine Ursachenbehebung und folgt erst nach dieser Bewertung.

### Ergebnis 0.5.1: Stufe C (8 h, 2026-12-29, 13:37 bis 21:37 Uhr)

| Stunde ab | Phase | Lücken | längste | Chip-Ausfälle | SDIO-Fehler | Modbus: Anfragen / Zeitüberschreitungen |
|---|---|---|---|---|---|---|
| 13:37 | Ruhe | 1 | 9,5 s | 1 | 4 | – |
| 14:37 | Last | 1 | 9,1 s | 1 | 4 | 7 188 / 2 |
| 15:37 | Ruhe | 3 | 8,6 s | 3 | 12 | – |
| 16:37 | Last | 1 | 7,8 s | 1 | 4 | 7 188 / 2 |
| 17:37 | Ruhe | 0 | – | 0 | 0 | – |
| 18:37 | Last | 2 | 13,7 s | 2 | 8 | 7 164 / 6 |
| 19:37 | Ruhe | 0 | – | 0 | 0 | – |
| 20:37 | Last | 2 | 10,1 s | 2 | 8 | 7 178 / 4 |
| **Summe** | Ruhe / Last | **4 / 6** | 13,7 s | 10 | 40 | 28 718 / 14 |

**Begründung der Stufe:** zehn Chip-Ausfälle mit steigenden SDIO-Fehlern ohne wirksame Gegenmaßnahme, Ursache ungeklärt.

- **Gleiches Muster bei allen zehn Ausfällen `[BEWIESEN]`:** Grund 1 (Busfehler), Zustand „verbunden“, vier SDIO-Fehler. Die letzte Fehlerfolge beginnt immer mit dem Lesen des Interrupt-Statusregisters (Funktion 1, Adresse 40992), dessen Daten nicht innerhalb von 50 ms kommen (Code 8). Der Access Point hat das Board nie abgemeldet.
- **Jede Lücke gehört zu genau einem Ausfall.** Dazwischen fehlten keine Messwerte. Das Board fing sich jedes Mal ohne Eingriff, WLAN-Sperre und Pufferfehler gab es nicht.
- **Einfluss der Last: nicht trennscharf.** 1,5 gegen 1,0 Lücken je Stunde; ein Unterschied dieser Größe entsteht bei gleicher Rate mit 38 % Wahrscheinlichkeit durch Zufall.
- **Heap:** Höchststand 1 848 von 8 192 Byte in der ersten Laststunde, danach unverändert.
- **Offen `[UNBEKANNT]`:** warum der Chip aufhört zu antworten. Der Treiber gibt nach drei gezählten Fehlern auf, es sind aber immer vier. Ein Fehler geht also voraus, den er nicht zählt oder nach dem noch einmal ein Zugriff gelang.

**Folge:** Firmware 0.5.2 bricht die hängende Übertragung ab und wiederholt das Lesen, bevor sie den Chip neu startet, und zeichnet die letzten Busfehler einzeln auf. Ob das hilft, zeigt derselbe 8-Stunden-Lauf mit 0.5.2.

### Ergebnis 0.5.2: Stufe C, die Erholung wirkt nicht (2026-12-29, 22:05 Uhr bis 2026-12-30, 06:05 Uhr)

| | 0.5.1 | 0.5.2 |
|---|---|---|
| Chip-Ausfälle | 10 in 8 h (1,3/h) | 31 in 7,4 h bis zur WLAN-Sperre (4,2/h) |
| davon ohne Neustart erholt | – | **0 von 31** |
| Lücken in Ruhe / unter Last | 4 / 6 | 8 / 20, dazu 2 an einem Phasenwechsel |
| längste Lücke, die von selbst endete | 13,7 s | 11,0 s |
| WLAN-Sperre | nein | **ja, um 05:29 Uhr** nach fünf Ausfällen in 20 min. Danach bis zum Messende keine Verbindung, Freigabe von Hand |
| Heap höchstens | 1 848 Byte | 2 456 Byte |

- **Reihenfolge der Fehler, in allen 31 Fällen gleich `[BEWIESEN]`:** Zuerst scheitert das Lesen eines Rahmenkopfs im Empfangskanal (Funktion 2, 4 Byte, Code 8), danach dreimal das Statusregister. Das ist der vierte Fehler aus 0.5.1. Die Erholung setzt also eine Stufe zu spät an.
- **Der Chip lebt dabei `[BEWIESEN]`:** Er nimmt alle 62 Abbruchbefehle an, meldet beide Funktionen als bereit und den schnellen Takt als vorhanden. Er liefert nur keine Registerdaten mehr.
- **Häufiger als mit 0.5.1:** Der Unterschied ist größer, als Zufall erwarten lässt (p = 0,0003, wenn die Ausfälle unabhängig sind; sie treten aber gehäuft auf). Ob das an 0.5.2 liegt oder an der Tageszeit, ist `[UNBEKANNT]`, denn die Läufe fanden nacheinander statt.
- **Last:** Nach dem Maßstab ein Lastsprung (5,0 gegen 2,0 Lücken je Stunde, p = 0,018; ohne die Zeit der Sperre p = 0,006).
- **Verdacht `[PLAUSIBEL]`:** Der Treiber sieht alle 100 ms im Empfangskanal nach, auch wenn der Chip nichts gemeldet hat. NuttX tut das nur nach einem Interrupt, Linux nur bei gemeldetem Rahmen. Nach einem gescheiterten Empfang wartet Linux außerdem, bis der Chip den Rahmen verworfen hat. Ob dem gescheiterten Lesen eine Meldung vorausging, zeichnet 0.5.2 nicht auf.

### Ergebnis 0.5.3: Stufe C, Störung liegt im WLAN-Chip (1 h unter Last, 2026-12-30, 08:22 bis 09:22 Uhr)

Drei Chip-Ausfälle, Lücken 8,1 bis 11,6 s, keine WLAN-Sperre. Modbus: 7 164 Anfragen, 6 Zeitüberschreitungen. Heap höchstens 1 232 Byte. Ablauf bei allen drei gleich:

| Schritt | Beobachtung |
|---|---|
| Chip meldet einen Rahmen | Interruptstatus 0x00800040 |
| Treiber liest den Rahmenkopf | keine Daten innerhalb von 50 ms, der Chip hält dabei die Datenleitung DAT0 auf 0 |
| Abbruch | angenommen, der Chip meldet Restlänge 0 |
| Statusregister mit Datenphase lesen | keine Daten, alle Leitungen in Ruhe |
| Statusregister einzeln lesen, ohne Datenphase | **Chip antwortet mit „allgemeiner Fehler“** (R5, Bit 11) |
| Bereitschaft und Takt lesen | in Ordnung |

- **Verdacht aus 0.5.2 widerlegt `[BEWIESEN]`:** Alle drei Fehler folgten auf eine Meldung des Chips (3 von 19 284 Lesezugriffen), keiner der 175 Lesezugriffe ohne Meldung scheiterte. Der Chip meldete jeden Rahmen von selbst.
- **Ort der Störung `[BEWIESEN]`:** Die SDIO-Schnittstelle des Chips antwortet weiter, erreicht aber die Register dahinter nicht mehr. Ein Fehler auf der Leitung oder im Prozessor erklärt das nicht. Mit Abbruch und Wiederholung ist der Chip nicht zurückzuholen, nur mit einem Neustart.
- **Auslöser `[UNBEKANNT]`:** möglich sind ein Absturz der Chip-Firmware, Übersteuerung durch den Access Point in 50 cm Abstand oder die Versorgung des Chips.
- **Häufigkeit:** 3 je Stunde unter Last. Ob 0.5.3 etwas verbessert, lässt sich daraus nicht ablesen. **Einschränkung aller Vergleiche:** Die Läufe fanden zu verschiedenen Tageszeiten statt, einen Wechsellauf gibt es bewusst nicht.

### Abstandstest mit 0.5.3: Der Abstand ist nicht die Ursache (1 h unter Last, 2026-12-30, 10:09 bis 11:09 Uhr)

Gleiche Firmware, gleiche Last, Board nach Angabe des Betreibers 3 bis 5 m vom Access Point entfernt statt 50 cm.

| | 50 cm | 3 bis 5 m |
|---|---|---|
| Chip-Ausfälle in 1 h | 3 | 5 |
| Lücken / längste | 3 / 11,6 s | 4 / 17,9 s (zwei Ausfälle im Abstand von 8 s) |
| Modbus: Anfragen / Zeitüberschreitungen | 7 164 / 6 | 7 142 / 10 |

- **Gleiche Fehlerfolge bei allen fünf Ausfällen `[BEWIESEN]`.** Keine WLAN-Sperre, keine Pufferfehler.
- **Übersteuerung durch den nahen Access Point ist als alleinige Ursache widerlegt `[BEWIESEN]`:** Die Ausfälle bleiben auch mit Abstand. Dass sie dabei häufiger wurden, belegt nichts, der Unterschied (5 gegen 3) liegt im Bereich des Zufalls.
- **Auslöser weiter `[UNBEKANNT]`.** Übrig bleiben ein Absturz der Chip-Firmware (`[PLAUSIBEL]`), die Versorgung des Chips oder ein Fehler im Umgang des Treibers mit dem Chip.

### Ergebnis 0.7.1: Die Chipfirmware stürzt nicht ab (1 h unter Last, 2026-12-30, 13:26 bis 14:27 Uhr)

Gleiche Last wie bei 0.5.3, Board am USB-3.0-Anschluss eines Desktop-PC, MXFlash geschlossen. Vier Ausfälle, Lücken 9,9 bis 16,0 s, keine WLAN-Sperre. Modbus: 7 142 Anfragen, 10 Zeitüberschreitungen.

| Frage | Befund bei allen vier Ausfällen |
|---|---|
| Fehlerfolge | wie bei 0.5.3: Rahmenkopf nicht lesbar, DAT0 auf 0, danach Statusregister nicht lesbar |
| Chipfirmware abgestürzt? | **Nein `[BEWIESEN]`:** Der Speicher ist lesbar, weder Absturz noch verletzte Annahme gemeldet |
| Chipfirmware reagiert noch? | **Ja `[BEWIESEN]`:** Ihr Protokoll endet mit der Reaktion auf das Zurücksetzen der SDIO-Seite (`sdpcmd_dpc: Reset`), sonst enthält es nichts Auffälliges |
| Versorgung | kein messbarer Einbruch, Tiefststand 3 237 mV vor dem ersten Ausfall. **Schließt die Versorgung nicht aus** |
| Innerer Bus | nach dem Zurücksetzen der SDIO-Seite wieder lesbar, ohne den Chip auszuschalten `[BEWIESEN]` |

- **Eingrenzung:** Übrig bleiben der Datenweg zwischen Prozessor und Chip samt Umgang des Treibers damit, und Störungen, die die Messung nicht sieht (Versorgung am Chip, Funkstörung durch USB 3.0).
- **Nächster Schritt:** höchstens drei Gegenversuche von je einer Stunde. Ein zweites Board zum Vergleich gibt es nicht.

### Gegenversuch 1 mit 0.7.2: kein Ausfall (1 h unter Last, 2026-12-30, 14:36 bis 15:36 Uhr)

**Begründung:** Beim ersten Fehler hielt der Chip in jeder Aufzeichnung mit Leitungsangabe (ab 0.5.3) die Datenleitung DAT0 auf 0. So zeigt eine SDIO-Karte nach dem Schreiben an, dass sie noch belegt ist. Die Schreibroutine wartete darauf nicht. Ab 0.7.2 tut sie es. Alles andere blieb gleich: Last, Aufstellort, USB-3.0-Anschluss.

| | 0.5.3 | 0.5.3, 3 bis 5 m | 0.7.1 | **0.7.2** |
|---|---|---|---|---|
| Chip-Ausfälle in 1 h | 3 | 5 | 4 | **0** |
| Fehler auf dem SDIO-Bus | ja | ja | 20 | **0** |
| Modbus: Anfragen / Zeitüberschreitungen | 7 164 / 6 | 7 142 / 10 | 7 142 / 10 | **7 200 / 0** |
| längste Antwortzeit | nicht verglichen | nicht verglichen | 2 048 ms | **166 ms** |

- **Passender Mechanismus:** Normalerweise ist der Chip nach höchstens 5 µs wieder frei. Mindestens viermal in dieser Stunde war er deutlich länger belegt, bis zu 90 µs. Das ist etwa so oft, wie es bisher Ausfälle gab. Frühere Fassungen hätten in diesen Momenten den nächsten Befehl zu früh gesendet.
- **Einstufung der Ursache: `[PLAUSIBEL]`, stark gestützt.** Bei bisher 4 Ausfällen je Stunde käme eine Stunde ohne Ausfall nur in rund 2 % der Fälle zufällig vor. Den längeren Lauf beschreibt der nächste Abschnitt.
- Weitere Gegenversuche (halber Takt, 1-Bit-Betrieb) entfallen, solange der Befund hält.

### Langer Lauf mit 0.7.2: kein Ausfall (2026-12-30, 19:27 Uhr, bis 2026-12-31, 00:20 Uhr)

Gleiche Last wie im Gegenversuch, zwei Gegenstellen. Geplant waren 8 Stunden unter Last. Nach 4,9 Stunden schaltete sich der PC aus, an dessen USB-Anschluss das Board hängt. Das Board startete dabei viermal über die Reset-Leitung neu, passend zu den beiden Startvorgängen des PCs. Die Auswertung endet mit dem Ausschalten des PCs.

| | Wert bis zum Ausschalten des PCs |
|---|---|
| Betrieb am Stück | 28 855 s (8,0 h), davon 4,9 h unter Last |
| Chip-Ausfälle, Fehler auf dem SDIO-Bus | 0 / 0 |
| Lücken über 4,5 s | 0, größter Abstand zweier Messwerte 3,2 s |
| Modbus: vier volle Laststunden | 28 800 Anfragen, keine Zeitüberschreitung, längste Antwortzeit 227 ms |
| Netzpuffer | Höchststand 1 848 von 8 192 Byte, nach den ersten zehn Minuten unverändert, keine Fehler |

- **Die Behebung wirkt `[BEWIESEN]`:** Bei der niedrigsten früher gemessenen Rate (1,3 Ausfälle je Stunde) kämen 4,9 Stunden ohne Ausfall nur in rund 0,2 % der Fälle zufällig vor, bei 4 je Stunde praktisch nie.
- **Grenze der Aussage:** Seltene Ausfälle schließt der Lauf nicht aus. Mit 95 % Sicherheit liegt die Rate unter Last unter 0,6 je Stunde.
- **Folge:** Der Lauf gilt als bestanden (Entscheidung vom 2026-12-31), Voraussetzung für Teil A des Plans [plan-weitergebbare-chipfirmware.md](plan-weitergebbare-chipfirmware.md) erfüllt.
- **Einstufung:** Alle gemessenen Werte erfüllen Stufe A. Der Maßstab verlangt aber 8 Stunden unter Last, deshalb bleibt es bei Stufe C. Der volle Lauf folgt nach dem Umbau der Chip-Firmware.

### Langer Lauf mit 0.9.0: kein Chip-Ausfall, zwei Unterbrechungen von außen (2026-12-31, 03:02 bis 12:02 Uhr)

Neue Chip-Firmware 5.90.230.24 und eigene WPA2-Anmeldung. Neun Stunden durchgehend unter Last, zwei Gegenstellen. Um 10:45 und 11:10 Uhr meldete der Router das Board ab (Grund 3). Zu dieser Zeit liefen laut Betreiber Updates am WLAN-Controller.

| | bis 10:45 Uhr (7,7 h) | ganzer Lauf (9,0 h) |
|---|---|---|
| Chip-Ausfälle, Fehler auf dem SDIO-Bus | 0 / 0 | 0 / 0 |
| Verbindung zum Broker | eine einzige, ohne Unterbrechung | nach beiden Abmeldungen je 37 s später wieder da, ohne Eingriff |
| vom Board ersetzte Messwerte | 0 | 25 |
| Modbus: beantwortete Anfragen / Fehler | keine Fehler | 64 655 / 30, alle bei den Abmeldungen |
| längste Antwortzeit in den sieben vollen Stunden davor | 458 ms | 3 094 ms |
| Netzpuffer | Höchststand 1 848 von 8 192 Byte | unverändert, keine Fehler |

- **Einstufung: Stufe C.** Zwei Lücken über 30 s ergeben nach dem Maßstab immer C, auch bei einer Ursache von außen.
- **Lücke in der Messung:** Der Mitschnitt der MQTT-Messwerte lief bis 11:53 Uhr am falschen Broker und enthält für diese Zeit nichts. Dass vor 10:45 Uhr kein Messwert fehlte, stützt sich auf die Zähler des Boards und das Verbindungsprotokoll des Brokers `[PLAUSIBEL]`. Von 11:53 bis 12:02 Uhr: 189 Messwerte, keine Lücke.
- **Schlüsselwechsel:** In den neun Stunden erneuerte der Router den Gruppenschlüssel nie. Am Board ist der Wechsel deshalb nicht beobachtet, nur gegen `hostapd` auf dem Host.
- Für Stufe A fehlt ein ungestörter Lauf über 8 Stunden mit Mitschnitt der Messwerte.

### Langer Lauf mit 0.13.0: 11 Stunden ohne Lücke, Stufe A (2026-12-31, 19:50 Uhr, bis 2027-01-01, 06:50 Uhr)

Ungestörter Lauf mit dem endgültigen Abbild, elf Stunden durchgehend unter Last, zwei Gegenstellen. Im Chip-Bereich liegt Chip-Firmware 5.90.230.24 (Weg B). IPv6 war aus, Gassensoren waren nicht angeschlossen, die Obergrenze der Sendeleistung stand auf 13 dBm. Die Messwerte wurden am Broker lückenlos mitgeschnitten.

| | Ergebnis |
|---|---|
| Lücken über 4,5 s | 0 |
| MQTT-Messwerte / größter Abstand | 13 329 / 3,6 s (Takt 3 s) |
| Chip-Ausfälle, Abmeldungen, Fehler auf dem SDIO-Bus | 0 / 0 / 0 |
| Neustarts, neue Verbindungen zum Broker | 0 / 0 |
| Modbus: Anfragen / Fehler | 79 234 / 0 |
| Modbus: Antwortzeit je Stunde im Mittel / längste im ganzen Lauf | 7,0 bis 8,6 ms / 1 303 ms |
| Netzpuffer | Höchststand 1 920, ab 03:30 Uhr 2 024 von 8 192 Byte, keine gescheiterte Anforderung |
| Stapel, Versorgung | Höchststand 2 608 Byte unverändert, tiefster Wert 3 233 mV |

- **Einstufung: zunächst Stufe B, seit der Klärung am 2027-01-01 Stufe A.** Lücken, Ausfälle und Fehler erfüllen Stufe A. Der Heap-Höchststand stieg aber nach der ersten Laststunde noch einmal, um 104 Byte zwischen 03:20 und 03:30 Uhr. Das ist nach dem Maßstab eine Warnung und schließt Stufe A aus, bis sie erklärt ist.
- **Ursache des Anstiegs:** sehr wahrscheinlich ein leeres Bestätigungspaket, während drei Sendungen noch unbestätigt waren `[PLAUSIBEL]`. Nachgestellt am 2027-01-01, siehe unten.
- **Nicht geprüft:** IPv6 im Dauerlauf, angeschlossene Gassensoren und der Wechsel des Gruppenschlüssels. Den Schlüssel erneuerte der Router auch in diesem Lauf nie.

### Langer Lauf mit 0.14.0: zwei Abschnitte, Stufe A als Ausnahme (2027-01-01, 14:29 Uhr, bis 2027-01-02, 09:00 Uhr)

18,5 Stunden unter Last mit zwei Gegenstellen, IPv6 aus, keine Gassensoren. Zwischen den Abschnitten wurde das Board nicht neu gestartet. Dieses Mal liefen die Köpfe der Netzpakete im Mitschnitt mit.

| | Abschnitt 1 (14:29 bis 00:59 Uhr) | Abschnitt 2 (00:59 bis 09:00 Uhr) |
|---|---|---|
| Lücken über 4,5 s | **4**, je 4,6 s (20:09 bis 20:22 Uhr) | 0 |
| MQTT-Messwerte / größter Abstand | 12 653 / 4,6 s | 9 657 / 3,3 s |
| Chip-Ausfälle, Abmeldungen, Fehler auf dem SDIO-Bus | 0 / 0 / 0 | 0 / 0 / 0 |
| Neustarts, neue Verbindungen zum Broker | 0 / 0 | 0 / 0 |
| Modbus: Anfragen / Fehler | 75 353 / 0 | 57 686 / 0 |
| Modbus: Antwortzeit je Stunde im Mittel / längste | 7,1 bis 19,6 ms / 1 510 ms | 7,5 bis 8,5 ms / 220 ms |
| Netzpuffer, Höchststand von 8 192 Byte | 2 024, dann 2 560, ab 17:28 Uhr 2 664 | 2 664, kein Anstieg |
| Stapel, tiefste Versorgung | 2 608 Byte, 3 233 mV | unverändert |
| Ergebnis nach dem Maßstab | **Stufe A nicht erfüllt** | Stufe A erfüllt |

- **Ablauf der Lücken `[BEWIESEN]`:** In allen vier Fällen fehlte am Broker ein einzelnes MQTT-Paket. Es traf rund 1,5 s später ein. Modbus antwortete währenddessen weiter.
- **Warum die Pakete verloren gingen: vermutlich ein volles WLAN am Abend `[PLAUSIBEL]`.** Verspätete Pakete traten gehäuft zwischen 19:50 und 20:50 Uhr auf, nach Mitternacht gar nicht. Abends nutzen mehrere Personen das WLAN. Der Empfangspegel lag nach 20 Uhr im Mittel bei −38 statt −33 dBm. Die Auslastung des WLANs wurde nicht gemessen.
- **Netzpuffer:** Beide Anstiege fallen mit verlorenen Paketen zusammen und passen zur Nachstellung unten: vier Sendungen zugleich belegen 2 560 Byte, mit einem leeren Bestätigungspaket 2 664 Byte. Danach blieb der Wert über 15 Stunden gleich, kein Hinweis auf ein Speicherleck.
- **Vergleich mit 0.13.0:** nur eingeschränkt möglich. An jenem Abend (Silvester) war nach Angabe des Projektinhabers weniger Betrieb im WLAN. Bei vollem WLAN ist 0.13.0 nicht geprüft. Der Netzcode ist in beiden Fassungen gleich.

### Woher die 104 Byte kommen (2027-01-01)

Der Netzcode von 0.13.0 lief mit 32 Bit, also mit denselben Größen wie am Board, gegen das simulierte Netz aus `tests/host/net_sim`. Nachgebildet waren zwei Gegenstellen mit einer Abfrage je Sekunde und MQTT-Nachrichten gleicher Länge.

| Zustand | Simulation | Board |
|---|---|---|
| nur MQTT | 640 Byte | 640 Byte |
| drei Sendungen zugleich im Speicher (je 640 Byte) | 1 920 Byte | 1 920 Byte |
| dazu ein leeres Bestätigungspaket (104 Byte) | **2 024 Byte** | **2 024 Byte** |
| vier Sendungen zugleich | 2 560 Byte | 2 560 Byte (im Störversuch) |

Am Board ist nur die Byte-Zahl sichtbar. Die Zuordnung zu den Zuständen stammt aus der Simulation.

- **Auslöser in der Simulation `[BEWIESEN]`:** Kommt eine Antwort zu spät an, wiederholt die Gegenstelle ihre Anfrage. Das Board bestätigt die Wiederholung sofort mit einem leeren Paket. Liegen dann noch drei Sendungen unbestätigt im Speicher, ergibt das genau 2 024 Byte. In 10 000 zufälligen Störungen von 50 bis 1 500 ms war das 180-mal der Höchststand.
- **Kein Speicherleck in der Simulation `[BEWIESEN]`:** Nach jeder der 10 000 Störungen war der Heap wieder leer. Keine Anforderung scheiterte.
- **Störversuch am Board `[BEWIESEN]`:** Der Testrechner verzögerte seine TCP-Pakete zum Board dreimal um 300 ± 100 ms, danach einmal um 150 ± 50 ms mit 5 % Verlust. Der Höchststand sprang in der ersten Störung auf 2 560 Byte und blieb in den drei weiteren dort. 350 Modbus-Anfragen ohne Fehler, kein Ausfall, kein Verbindungsabbruch. Ein Leck ist damit auch am Board nicht zu erkennen.
- **Nicht direkt belegt:** Vom Zeitpunkt des Anstiegs in der Nacht gibt es keinen Mitschnitt der Netzpakete. Dazu passt, dass die längste Antwortzeit des Laufs (1 303 ms) in dieselbe Stunde fällt.
- **Reichweite:** Der Höchststand gilt seit dem Start und sinkt nie. Ein Anstieg auf 2 560 oder 2 664 Byte ist bei Störungen im WLAN also zu erwarten. Der größte Wert der Simulation war 3 424 von 8 192 Byte, bei Aussetzern von 7 s.

### Einstufung und Fernneustart

- **Firmware 0.14.0 hat Stufe A als Ausnahme** (Entscheidung des Projektinhabers vom 2027-01-02). Der Maßstab ist im ersten Abschnitt des langen Laufs **nicht** erfüllt: vier Lücken statt höchstens einer in 8 Stunden. Begründung: Die Lücken waren 4,6 s lang, das Board blieb verbunden und holte jeden Messwert selbst nach, der zweite Abschnitt war fehlerfrei. Als Ursache nimmt der Projektinhaber das volle WLAN an, das ist `[PLAUSIBEL]`. Der Maßstab selbst bleibt unverändert.
- **Folge für den Betrieb:** In einem stark genutzten WLAN können einzelne Messwerte einige Sekunden später kommen. Gegenstellen sollten das vertragen.
- **Firmware 0.13.0 hat Stufe A: freigegeben für Messwerte und Anzeige** (Entscheidung des Projektinhabers vom 2027-01-01). Der Heap-Anstieg, der Stufe A zunächst ausschloss, ist nachgestellt. Dass er in der Nacht genau so entstand, bleibt `[PLAUSIBEL]`.
- **Stufe A gilt bei beiden Fassungen nur für den geprüften Umfang:** IPv4, MQTT und Modbus TCP mit zwei Gegenstellen, Chip-Firmware 5.90.230.24 (Weg B). Sie stützt sich auf ein einziges Board.
- **Nicht umfasst:** IPv6, Fernneustart und fernverstellbare Sendeleistung bleiben nur für Demo und Test. Gassensoren und der Wechsel des Gruppenschlüssels sind am Board ungeprüft. Mit Chip-Firmware 5.90.230.10 (Weg A) gibt es nur eine Laststunde.
- Fassungen vor 0.13.0 behalten Stufe C. Die früheren Ausfälle sind seit 0.7.2 nicht mehr aufgetreten.
- Der **Fernneustart (Firmware 0.6.0)** bleibt nur für Demo und Test. Er war nicht Teil des langen Laufs. Er ist keine Freigabe für einen kritischen Betrieb und ändert die Einstufung nicht.
- Er hilft nicht gegen diese Ausfälle: Während eines Ausfalls und bei gesperrtem WLAN erreicht der Befehl das Board nicht.
