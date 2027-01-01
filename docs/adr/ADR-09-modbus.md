# ADR-09: Modbus TCP und LED-Befehle

**Status:** angenommen (Plan vom Projektinhaber freigegeben) · **Stand:** 2026-12-29 (Firmware 0.5.0), ergänzt bis 0.13.0

## Kontext

Bis 0.4.0 lieferte das Board Messwerte nur per MQTT und nahm keine Befehle an. Steuerungen und Leitsysteme sprechen meist Modbus.

## Entscheidungen

1. **Modbus TCP über WLAN, Port 502, das Board ist Server.** Keine neue Hardware. RTU über RS-485 bräuchte einen Wandler und einen UART.
2. **Beide Protokolle in einem Abbild**, umschaltbar über die Konfiguration, einzeln oder gleichzeitig. Mindestens eines muss an sein. MQTT ist als „aus“ kodiert (Byte 22, Bit 3), damit alte Datensätze unverändert „MQTT ein“ bedeuten.
3. **Schreiben nur auf die LEDs.** Konfiguration und Zugangsdaten sind weder über Modbus noch über MQTT erreichbar.
4. **Ein gemeinsamer LED-Zustand** für beide Protokolle, der letzte Befehl gilt.
5. **Eigener Protokollkern** (`modbus_pdu.c`, ohne lwIP und Hardware) statt einer fremden Bibliothek: klein, ganz am Host prüfbar, keine Lizenzfrage.
6. **Gespeicherte (retained) MQTT-Befehle werden ignoriert.** Sonst überschriebe der Broker nach jeder Wiederverbindung den Zustand, den inzwischen Modbus gesetzt hat.
7. **Über IPv6 nur aus der Nachbarschaft** (`fe80::/64` und eigenes ULA-Netz, ab 0.13.0). IPv6-Geräte können ohne Portfreigabe aus dem Internet erreichbar sein, IPv4-Geräte hinter NAT nicht. Geprüft wird jedes TCP-Segment vor der Verarbeitung, damit Fremde keinen Verbindungsplatz belegen.

## Schutz von MQTT

Beide Protokolle teilen sich die Puffer von lwIP und den Funk. Eine Priorität auf der Leitung gibt es nicht. Was tatsächlich schützt:

- **Empfang:** Modbus kopiert Empfangenes sofort in 260 Byte je Verbindung und gibt den lwIP-Puffer frei.
- **Senden:** Eine Verbindung wird getrennt, wenn über 600 Byte oder sechs Antworten unbestätigt wären.
- **Sendewarteschlange:** Ohne Sendeguthaben des WLAN-Chips warten höchstens sechs Rahmen. Alles andere steht dort vor Modbus und verdrängt es. Ohne diese Regel brach MQTT im Host-Test bei knappem Guthaben und Modbus-Dauerlast ab.
- **Verbindungsplätze:** `TCP_PRIO_MIN` bewirkt nur, dass bei erschöpften Plätzen eine Modbus-Verbindung weicht und nie die von MQTT.
- **Trennt das Board von sich aus, dann mit RST.** Das gibt Platz und Puffer sofort frei, auch wenn die Gegenstelle verschwunden ist.

**Geprüft und verworfen: ein ungeregelter gemeinsamer Puffer.** Beide Protokolle nutzen ohnehin denselben lwIP-Speicher, aber mit Obergrenzen für Modbus. Vergleich im Simulator (2026-12-29) mit einer Kopie ohne diese Grenzen und ohne Vorrang beim Senden:

| Fall | mit Grenzen | ohne Grenzen |
|---|---|---|
| 12 Wiederverbindungen unter Last, eine Gegenstelle hängt | kein Verlust, Heap höchstens 1 872 Byte | kein Verlust, Heap höchstens 3 136 Byte |
| Dauerlast bei sehr knappem Sendeguthaben | Messwerte aktuell | Messwerte bleiben hängen, Test rot |
| Gegenstelle nimmt keine Antworten ab | wird getrennt | wird nicht rechtzeitig getrennt, Test rot |

Beim Schub allein ist also kein Unterschied im Verlust messbar, wohl aber bei knappem Funk. Den Messwertstand teilen sich beide Protokolle dagegen: eine Kopie, die beide nur lesen, keines wartet auf das andere.

**Geprüft und verworfen: zeitlicher Wechsel der Protokolle.** Ohne Verlust im Parallelbetrieb gibt es keinen Grund dafür, und ein Modbus-Server muss ständig erreichbar sein.

## Protokollanzeige

Die RGB-LED zeigt nach jedem Start des Netzes 5 s lang die Einstellung (Blau MQTT, Orange Modbus, Grün beide). Eine dauerhafte Anzeige würde mit der Steuerung derselben LED kollidieren. Der gemeldete LED-Zustand bleibt davon unberührt.

**Nachtrag 0.14.0:** Bei beiden Protokollen wechselt die RGB-LED zwischen Blau und Orange, Grün steht jetzt für das WLAN. Die dauerhafte Anzeige übernehmen die drei kleinen LEDs ([leds.md](../leds.md)). Die gelbe zeigt Modbus nur, bis sie zum ersten Mal geschaltet wird.

## Folgen

- **Keine Anmeldung, keine Verschlüsselung.** Vertretbar nur im vertrauenswürdigen Netz. Hinweise in [modbus.md](../modbus.md).
- `MQTT_REQ_MAX_IN_FLIGHT` ist 16 (vorher 6). Nach dem Verbinden sind Abonnement, `online`, bis zu zehn Anmeldungen, drei LED-Zustände und ein Messwert zugleich unterwegs. Mit 8 brach die Verbindung im Host-Test ab.
- Der MQTT-Client von lwIP trennte bei Nachrichten, die auf mehrere TCP-Segmente verteilt ankommen. Mit Befehlen an das Board wird das wichtig, deshalb die dritte Korrektur, siehe `firmware/third_party/lwip/NOTICE.md`.
- Firmware vor 0.5.0 lehnt Datensätze mit den neuen Bits ab. Nach einem Rückschritt ist das Board neu einzurichten.
- **Nachtrag 0.6.0:** Entscheidung 3 gilt mit einer Ausnahme weiter: Bei eingeschaltetem Schalter nehmen beide Protokolle auch einen Neustart an ([fernneustart.md](../fernneustart.md)). `MQTT_REQ_MAX_IN_FLIGHT` ist wegen des zweiten Abonnements 17.
- **Nachtrag 0.11.0:** Zweite Ausnahme von Entscheidung 3: Mit eigenem Schalter je Protokoll lässt sich die Sendeleistung verstellen, nur im RAM und höchstens bis zum gespeicherten Wert ([sendeleistung.md](../sendeleistung.md)). `MQTT_REQ_MAX_IN_FLIGHT` ist wegen des dritten Abonnements und der Zustandsmeldung 19.
- Speicherbedarf: [speicherbudget.md](../speicherbudget.md), Messung M-5.
- **Nachtrag 0.13.0:** Über IPv6 nimmt der Server nur Gegenstellen aus `fe80::/64` und dem eigenen ULA-Netz an ([ipv6.md](../ipv6.md)). Seit dem Lauf über 11 Stunden hat die Firmware Stufe A im geprüften Umfang ([modbus.md](../modbus.md)).
