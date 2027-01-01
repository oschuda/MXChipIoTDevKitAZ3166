# Simuliertes Netz und Test des Netzbetriebs

Stand 2027-01-01. Prüft auf dem Host den ganzen Weg von der Konfiguration bis zur MQTT-Nachricht. Kein Board, kein Funk, kein echtes Netz, keine Verbindung nach außen.

```
edge_net ─► wifi_step ─► bcm_drv.c ─► chip_sim ─► net_sim (ARP, DHCP, DNS, TCP, MQTT-Broker)
        └─► mqtt_step ─► ip_port ─► lwIP ─┘
```

| Datei | Zweck |
|---|---|
| `net_sim.c/.h` | Gegenstelle, eigener Code ohne lwIP, damit sich Fehler nicht gegenseitig aufheben. Zählt Regelverstöße des Geräts |
| `../test_edge_net.c` | Testgruppen ab n00, die wichtigsten stehen unten |
| `../../../firmware/net/` | der geprüfte Code: `edge_net` (Zusammenbau), `ip_port` (lwIP), `lwipopts.h` (Einstellungen) |

Adressen und Namen sind Beispiele aus RFC 5737 und RFC 2606. Alles hängt nur an der simulierten Zeit und festen Startwerten. Jeder Lauf ergibt dasselbe.

## Was geprüft wird

| Gruppe | Inhalt |
|---|---|
| n00 | Überlauf der Millisekundenzeit im Betrieb |
| n01, n02 | DHCP und feste Adresse, Broker als Name oder Adresse, mit und ohne Anmeldung, letzter Wille, Discovery, Messwerte |
| n03 | sechs unvollständige Konfigurationen: Der Chip bleibt stromlos |
| n04 | 13 Störungen beim Aufbau, etwa DHCP stumm, Name unbekannt, falsches Broker-Kennwort. Der gemeldete Grund stimmt, danach verbindet das Gerät von selbst |
| n05 | neun Verluste im Betrieb, siehe unten |
| n06 | Sperre: wiederholt hängender Chip, toter Chip, Aufheben. Falsches WLAN-Kennwort sperrt nicht |
| n07 | neue Konfiguration im Betrieb, auch eine ungültige; Abschalten mitten in der Anmeldung; späte DNS-Antwort für den alten Broker |
| n08 | 5 bis 20 % verlorene und bis zu 10 % doppelte Rahmen, 40 Läufe |
| n23 | IPv6: aus (kein Rahmen), Adressen, Nachbarsuche, MLD, Ping, Modbus aus erlaubten und gesperrten Netzen, WLAN-Abbruch, doppelte Adresse, abgelaufenes Präfix, Verlust, 20 000 verstümmelte Rahmen (mit Sanitizern 6 000) |
| n09 | 4 000 zufällige Rahmen, 400 feindliche Nachrichten des Brokers (mit Sanitizern 1 500 und 150), lange gültige Nachrichten bis 1 580 Byte |
| n10 | knappes Sendeguthaben: Rahmen warten, keiner geht verloren |
| n11 | zwölf Stunden Dauerlauf mit Abbrüchen, DHCP-Verlängerung alle 15 Minuten |
| n12 | Sendewarteschlange für sich: Reihenfolge, Überlauf, Leeren bei Verbindungsverlust |
| n15 bis n18 | LED-Befehle über MQTT, Modbus-Server, zerstückelte Nachrichten, beide Protokolle unter Last |

Nach jedem Fall: keine Regelverstöße, weder Kennwörter noch Netzname in irgendeiner statischen Variable außerhalb der Simulatoren (auch nicht in freien Puffern von lwIP), Chip aus, alle Puffer von lwIP frei.

## Gemessen (simulierte Zeit)

| Größe | Wert |
|---|---|
| Einschalten bis MQTT verbunden, mit DHCP und DNS | 1,1 s |
| dasselbe bei 5 bis 20 % Verlust | 3,2 s im Mittel, höchstens 13,3 s |
| Verlust bemerkt: Broker schließt, Abmeldung vom Access Point | 0,2 s |
| Bus gestört | 0,4 s |
| Broker bestätigt nicht | 20 s |
| Funk heimlich aus, Chip hängt | 26 s, 29 s |
| Broker verstummt | 42 s |
| Dauerlauf 12 h | 4 347 Nachrichten, 9 Verbindungen, kein Ausfall des Chips |

**Das sind keine Vorhersagen für das Board.** Zeiten von Chip, Access Point und Broker sind gewählt, nicht gemessen.

## Grenzen

- Der Simulator spricht nur, was das Gerät braucht: ein Broker, eine Verbindung, TCP ohne Optionen, keine Staukontrolle.
- Kommt die Verbindungsantwort des Brokers in mehreren Segmenten an, sammelt der MQTT-Client sie seit der dritten lwIP-Korrektur (n17). Gegen einen echten Broker läuft die Firmware am Board ([modbus.md](../../../docs/modbus.md)).
- Keine Suche nach doppelt vergebenen Adressen.
- Kein TLS.

## Gegenprobe

Stand 2026-12-16: 32 eingebaute Fehler in `firmware/net/`, Treiber und den beiden lwIP-Korrekturen. 31 werden erkannt, darunter die zurückgenommene Korrektur der Endlosschleife daran, dass der Test nicht endet. Einer ist wirkungslos: Er überschreibt den freien Speicher nur in anderer Reihenfolge. Zehn blieben zunächst unentdeckt, dafür sind Fälle in n05, n07, n10 und n12 ergänzt, ebenso die Suche nach Kennwörtern im ganzen Speicher.

Heute erledigt das `../gegenprobe_sys.py` für die ganze Firmware mit 318 eingebauten Fehlern.
