# Sendeleistung über MQTT und Modbus verstellen

Ab Firmware 0.11.0. Die Obergrenze der Sendeleistung lässt sich im laufenden Betrieb senken und wieder anheben, höchstens bis zum gespeicherten Wert. Marken: `[BEWIESEN]` (am Host oder am Board geprüft), `[UNBEKANNT]`.

**Nur für Demo und Test**, unabhängig von der Einstufung der Messwerte in [modbus.md](modbus.md). Alle Werte sind **Grenzen, keine gemessene Leistung**. Je nach Datenrate sendet der WLAN-Chip von sich aus schwächer. Wie stark die Abstrahlung wirklich sinkt, ist `[UNBEKANNT]`: Das zeigt nur der Empfangspegel der Gegenseite.

## Einschalten

Ab Werk ist die Fernverstellung **aus**. Es gibt einen eigenen Schalter je Protokoll:

| Konsole | Wirkung |
|---|---|
| `fernleistung_mqtt ein` | Befehle über MQTT, Zustand als Meldung |
| `fernleistung_modbus ein` | Register 120 bis 132 |

Danach `speichern`. Ausgeschaltet gibt es weder das MQTT-Abonnement noch die Register.

**Die Obergrenze** ist der mit `leistung` gespeicherte Wert, gekürzt auf die Grenze für Land und Modul (EU: 13,5 dBm). Aus der Ferne geht es nie darüber. Die Untergrenze ist 1 dBm.

## Einheit

Alle Werte stehen in Viertel-dBm (`qdbm`): `40` bedeutet 10 dBm, `54` bedeutet 13,5 dBm, ein Schritt ist 0,25 dBm.

## Ablauf

1. Eine Anforderung besteht aus einer **Nummer** (1 bis 4294967295) und dem **Zielwert**. Jede neue Anforderung braucht eine neue Nummer.
2. Der neue Wert gilt sofort, aber auf Probe. Das **Prüffenster** dauert 120 s.
3. Kommen in dieser Zeit mindestens drei Quittungen und nie 45 s lang keine, gilt der Wert als bestätigt. Quittungen sind bestätigte MQTT-Meldungen (dafür meldet das Board alle 15 s seinen Zustand) und auf TCP-Ebene bestätigte Modbus-Antworten. Ein guter Empfangspegel zählt nicht.
4. Sonst geht das Board von selbst auf den **zuletzt bestätigten Wert** zurück: bei WLAN-Abbruch sofort, bei fehlenden Quittungen nach 45 s.

**Nur Modbus, ohne MQTT:** Die Steuerung muss im Prüffenster weiter abfragen, mindestens alle 45 s. Sonst nimmt das Board den Wert zurück.

Nach dem Fenster bleibt ein bestätigter Wert auch dann bestehen, wenn Router oder Broker kurz ausfallen. Erst nach 5 Minuten ohne Verbindung gilt wieder der gespeicherte Wert.

**Alles steht nur im RAM.** Nach einem Neustart des Boards, nach `speichern` und nach einem Stromausfall gilt der gespeicherte Wert. Startet nur der WLAN-Chip neu, bleibt der bestätigte Wert.

### Nummern

- Dieselbe Nummer mit demselben Wert ist eine Wiederholung: Sie wird angenommen und bewirkt nichts Neues. Eine Steuerung darf also zyklisch schreiben.
- Gescheiterte und abgelöste Nummern sind gesperrt (die letzten acht). Sonst setzte eine zyklisch schreibende Steuerung einen alten Wert immer wieder durch.

## Über MQTT

| Topic | Inhalt |
|---|---|
| `homesphere/edge/<knoten>/sys/txpower/set` | Befehl, z. B. `{"request_id":17,"target_qdbm":40}` |
| `homesphere/edge/<knoten>/sys/txpower` | Zustand, retained, QoS 1 |

```
mosquitto_pub -h <broker> -p <port> -u <benutzer> -P <kennwort> -q 1 -t homesphere/edge/<knoten>/sys/txpower/set -m '{"request_id":17,"target_qdbm":40}'
```

- Der Befehl enthält genau diese beiden Felder, ganze Zahlen, höchstens 64 Zeichen.
- **Nicht retained senden.** Gespeicherte Befehle ignoriert das Board.
- **Rechte am Broker:** Das Konto des Boards muss das Befehls-Topic lesen dürfen (Mosquitto: `pattern read homesphere/edge/%c/sys/txpower/set`). Schreiben sollte nur dürfen, wer die Leistung verstellen darf.

Zustand:

```json
{"state":"committed","reason":"none","request_id":17,"requested_qdbm":40,"effective_cap_qdbm":40,"driver_limit_qdbm":40,"lkg_cap_qdbm":40,"max_qdbm":54,"rejected":0,"rollbacks":0}
```

| Feld | Bedeutung |
|---|---|
| `requested_qdbm` | zuletzt angenommene Anforderung, `null` = noch keine |
| `effective_cap_qdbm` | Grenze, die jetzt gelten soll |
| `driver_limit_qdbm` | vom WLAN-Chip zurückgelesene Grenze, `null` = unbekannt |
| `lkg_cap_qdbm` | zuletzt bestätigter Wert, das Ziel eines Rückfalls |
| `max_qdbm` | Obergrenze aus der gespeicherten Konfiguration |
| `rejected`, `rollbacks` | abgelehnte Anforderungen und Rückfälle seit dem Start des Netzes |

## Über Modbus

Nur mit Modbus und `fernleistung_modbus ein`, sonst Ausnahme 02. Höherwertiges Wort zuerst.

| Register | Funktion | Inhalt |
|---|---|---|
| 120 | nur 03 | Zustand: 0 `idle`, 1 `probing`, 2 `committed`, 3 `recovering` |
| 121 | nur 03 | Grund, siehe unten |
| 122 | nur 03 | angefordert (`int16`, `0x8000` = noch keine) |
| 123 | nur 03 | Grenze, die jetzt gelten soll |
| 124 | nur 03 | vom WLAN-Chip zurückgelesen (`0x8000` = unbekannt) |
| 125 | nur 03 | zuletzt bestätigter Wert |
| 126–127 | nur 03 | Nummer der letzten angenommenen Anforderung (`uint32`) |
| 128 | nur 03 | Ablehnungen und Rückfälle zusammen |
| 129 | nur 03 | Obergrenze aus der gespeicherten Konfiguration |
| 130–131 | nur 16 | Nummer der neuen Anforderung (`uint32`) |
| 132 | nur 16 | Zielwert (`int16`) |

130 bis 132 nur gemeinsam mit einer Anfrage der Funktion **16** schreiben. Beispiel für Nummer 17 und 10 dBm: `10 00 82 00 03 06 00 00 00 11 00 28`.

| Antwort beim Schreiben | Bedeutung |
|---|---|
| Echo | angenommen oder Wiederholung |
| Ausnahme 02 | ausgeschaltet, falsche Funktion oder nicht alle drei Register |
| Ausnahme 03 | Wert außerhalb der Grenzen, Nummer 0 oder gesperrt |
| Ausnahme 06 | ein Prüffenster oder Rückfall läuft, oder das Board läuft noch keine 60 s |

## Zustand und Grund

| Zustand | Bedeutung |
|---|---|
| `idle` | der gespeicherte Wert gilt |
| `probing` | ein neuer Wert gilt auf Probe |
| `committed` | ein niedrigerer Wert ist bestätigt |
| `recovering` | Rückfall läuft, der Chip hat den alten Wert noch nicht bestätigt |

| Grund | | Bedeutung |
|---|---|---|
| 0 | `none` | nichts zu melden. Auch nach jeder Bestätigung, selbst wenn im Prüffenster etwas abgelehnt wurde |
| 1 | `invalid` | Aufbau falsch, Nummer 0 oder dieselbe Nummer mit anderem Wert |
| 2 | `range` | unter 1 dBm oder über der Obergrenze |
| 3 | `busy` | Prüffenster oder Rückfall läuft |
| 4 | `id_blocked` | Nummer gescheitert oder abgelöst |
| 5 | `locked` | Board läuft noch keine 60 s |
| 6 | `no_ack` | zurückgenommen: Quittungen blieben aus |
| 7 | `link_lost` | zurückgenommen: WLAN-Verbindung verloren |
| 8 | `driver` | zurückgenommen: Chip hat den Wert nicht übernommen |
| 9 | `outage` | zurückgenommen: nach dem Fenster 5 Minuten ohne Verbindung |

`status` an der Konsole zeigt dasselbe in der Zeile `Fernleistung:`.

## Grenzen

- **Ein Rückfall kostet eine Verbindung.** Ist der neue Wert zu niedrig, ist das Board bis zum Rückfall und zum neuen Verbinden nicht erreichbar.
- Ein Ausfall von Router oder Broker im Prüffenster sieht für das Board genauso aus wie zu wenig Leistung. Auch dann nimmt es den Wert zurück und sperrt die Nummer.
- **Meldet der Chip eine Grenze über der erlaubten oder gar keine, schaltet das Board den Funk aus** und startet den Chip neu.
- Modbus hat keine Anmeldung: Wer Port 502 erreicht, kann die Leistung bei eingeschaltetem Schalter senken und so die Verbindung verschlechtern.
- Firmware vor 0.11.0 lehnt eine Konfiguration mit einem der beiden Schalter als ungültig ab.

## Prüfstand

| Prüfung | Ergebnis |
|---|---|
| Annahme, Prüffenster, Rückfall, Sperrliste, zyklischer Schreiber, gespeicherter Befehl, zwei Schreiber zugleich, Chipausfall im Fenster | am Host `[BEWIESEN]` |
| WLAN-Chip nimmt den Wert im laufenden Betrieb an und meldet ihn gleich zurück: 1, 5, 9, 10 und 11 dBm | am Board `[BEWIESEN]` |
| Verbindung während der Änderungen | am Board: 1236 Pings ohne Verlust, keine Abmeldung, kein SDIO-Fehler, MQTT blieb verbunden `[BEWIESEN]` |
| Ablehnung über der Obergrenze und während des Prüffensters | am Board `[BEWIESEN]` |
| Rückfall auf den letzten bestätigten Wert | nur am Host. Am Board noch offen, denn bei laufendem MQTT kommen die Quittungen immer |
| Wirkung auf die Abstrahlung | offen `[UNBEKANNT]`, siehe unten |

Boardtest vom 2026-12-31, WLAN-Chip mit Firmware 5.90.230.24.

**Wirkung:** In 1,2 m Entfernung zeigte der Access Point bei 1 dBm −35 dBm an und bei 10 dBm −32 dBm, also 3 statt 9 dB Unterschied. So nah ist das nicht aussagekräftig: Je Stufe gibt es nur einen abgelesenen Wert, und die Anzeige kann bei starkem Signal stauchen. Ob der Chip unten eine eigene Grenze hat, zeigt erst eine Messung in größerer Entfernung.

Quelltext: `firmware/app/phase2/txp_ctl.c` (Regeln), `firmware/drivers/bcm43362/bcm_drv.c` (Setzen und Zurücklesen), `firmware/net/edge_net.c` (Anbindung). Tests: `test_txp_ctl.c`, `test_modbus_pdu.c`, `chip_sim/test_bcm_drv.c` (S31), `test_edge_net.c` (n22).
