# Neustart über MQTT, Modbus und Konsole

Ab Firmware 0.6.0. Das Board lässt sich neu starten, ohne die Reset-Taste zu drücken. Marken: `[BEWIESEN]` (am Host oder am Board geprüft), `[UNBEKANNT]`.

**Nur für Demo und Test** (Stufe C, siehe [modbus.md](modbus.md)). Der Fernneustart ist keine Maßnahme gegen die Ausfälle des WLAN-Chips: Während eines Ausfalls erreicht der Befehl das Board nicht.

## Einschalten

Ab Werk ist der Fernneustart **aus**. Konsole: `fernneustart ein`, dann `speichern`. Der Schalter gilt für beide Protokolle, benutzbar ist jeweils das eingeschaltete. Ausgeschaltet gibt es weder das MQTT-Abonnement noch die Modbus-Register.

An der Konsole startet `neustart` das Board jederzeit, auch bei ausgeschaltetem Fernneustart. Ein nicht gespeicherter Entwurf der Konfiguration geht dabei verloren.

## Über MQTT

| Topic | Inhalt |
|---|---|
| `homesphere/edge/<knoten>/sys/reboot/set` | genau `RESET` |

```
mosquitto_pub -h <broker> -p <port> -u <benutzer> -P <kennwort> -q 1 -t homesphere/edge/<knoten>/sys/reboot/set -m RESET
```

- **Nicht retained senden.** Gespeicherte Befehle ignoriert das Board, sonst startete es nach jedem Verbinden erneut.
- **Rechte am Broker:** Das Konto des Boards muss `homesphere/edge/%c/sys/reboot/set` lesen dürfen (Mosquitto: `pattern read homesphere/edge/%c/sys/reboot/set`). Schreiben sollte nur dürfen, wer neu starten darf. Fehlt das Leserecht, lehnen manche Broker das Abonnement ab. Mosquitto nimmt es an und stellt nur nichts zu, `status` zeigt dann trotzdem „angenommen“.
- Home Assistant legt dafür keine Schaltfläche von selbst an. Von Hand:

```yaml
mqtt:
  button:
    - name: EdgeNode Neustart
      command_topic: homesphere/edge/<knoten>/sys/reboot/set
      payload_press: RESET
      qos: 1
      retain: false
```

## Über Modbus

| Register | Funktion | Inhalt |
|---|---|---|
| 110 | nur 03 | Zufallscode, 1 bis 65535. 0 = eine Anforderung läuft schon |
| 111 | 03, 06 | mit 06 den Code hineinschreiben. Liest immer 0 |

1. Register 110 lesen.
2. Den gelesenen Wert mit Funktion **06** in Register 111 schreiben. Funktion 16 ist dafür nicht erlaubt.

| Antwort beim Schreiben | Bedeutung |
|---|---|
| Echo | angenommen, das Board startet gleich neu |
| Ausnahme 02 | Fernneustart ist ausgeschaltet (oder falsche Funktion oder Adresse) |
| Ausnahme 03 | Code falsch oder schon verbraucht |
| Ausnahme 06 | Code richtig, aber das Board läuft noch keine 60 s |

- Der Code gilt bis zum nächsten Neustart und ist für alle Gegenstellen gleich. Ein Fehlversuch ändert ihn nicht, sonst könnte eine Gegenstelle die andere aussperren.
- **Der Code ist kein Kennwort.** Jeder im Netz kann ihn lesen. Er verhindert nur, dass ein verirrter oder wiederholter Schreibbefehl das Board neu startet.

## Ablauf

1. Aus der Ferne nimmt das Board frühestens **60 s nach dem Start** etwas an. So entsteht keine schnelle Neustartschleife, wenn eine Steuerung den Befehl ständig wiederholt.
2. Die erste gültige Anforderung gewinnt. Danach bleiben 500 ms für die Antwort.
3. Das Board meldet `offline`, trennt Modbus, meldet sich vom WLAN ab und schaltet den WLAN-Chip aus. Das dauert höchstens 3 s, danach startet es in jedem Fall neu.
4. Die LEDs sind nach dem Neustart aus, die Farbe ist Weiß, die Laufzeit beginnt bei 0. Die Konfiguration bleibt.

## Diagnose

`status` zeigt:

| Zeile | Bedeutung |
|---|---|
| `Start:` | Grund des letzten Starts: `Einschalten`, `Reset-Taste`, `Watchdog`, `Unterspannung`, `Software-Reset`, `Neustart ueber Konsole`, `… MQTT` oder `… Modbus` |
| `Fernneustart:` | `aus`, `Sperrzeit` oder `bereit`, Zustand des MQTT-Abonnements, Zahl der abgelehnten Anforderungen seit dem Start |

Die Quelle merkt sich das Board in einem Register, das den Neustart übersteht. Sie zählt nur nach einem reinen Software-Reset und wird beim Start gelöscht.

## Grenzen

- **Nach einem Sensorabbruch und bei gesperrtem WLAN** ist das Board aus der Ferne nicht erreichbar. Dann helfen nur Konsole oder Reset-Taste.
- Hängt das Programm selbst, startet der Watchdog das Board nach rund 2 s neu. Der Fernneustart ist dafür nicht nötig.
- Firmware vor 0.6.0 lehnt eine Konfiguration mit eingeschaltetem Fernneustart als ungültig ab.
- `Reset-Taste` steht auch nach dem Flashen über das USB-Laufwerk: Der Programmieradapter zieht dieselbe Leitung.

## Am Board geprüft (2026-12-30, Firmware 0.6.0)

| Prüfung | Ergebnis |
|---|---|
| Aufspielen über 0.5.3 | Konfiguration erhalten, Fernneustart aus, Register 110 und 111 ergeben Ausnahme 02 `[BEWIESEN]` |
| `neustart` an der Konsole | `Start: Neustart ueber Konsole` `[BEWIESEN]` |
| Modbus | in der Sperrzeit abgelehnt, falscher Code 03, richtiger Code angenommen. Register 110 liest danach 0, die Verbindung endet nach 0,5 s, `Start: Neustart ueber Modbus` `[BEWIESEN]` |
| MQTT | in der Sperrzeit und mit falschem Inhalt abgelehnt, danach `Start: Neustart ueber MQTT` `[BEWIESEN]` |
| retained gespeichertes `RESET` | keine Neustartschleife, auch nicht beim erneuten Verbinden nach Ablauf der Sperrzeit `[BEWIESEN]` |
| Kaltstart nach einem Fernneustart (USB-Kabel gezogen) | Kein veralteter Grund, das Board läuft normal an `[BEWIESEN]`. Gemeldet wird aber `Reset-Taste` statt `Einschalten`, siehe unten |

**Bekannte Grenze:** Am USB-Anschluss eines Rechners meldet `Start:` auch nach dem Einschalten `Reset-Taste`. Vermutlich zieht der Programmieradapter kurz nach dem Anlegen der Spannung die Reset-Leitung. Die Firmware ist dann schon einmal angelaufen und hat das Kennzeichen für das Einschalten gelöscht `[PLAUSIBEL]`. Ob an einem reinen Netzteil `Einschalten` erscheint, ist `[UNBEKANNT]`. Verlässlich sind die Angaben `Neustart ueber …`.

Wer versehentlich **mit** retained sendet, löst beim Senden einen Neustart aus, denn der Broker stellt die Nachricht einem verbundenen Board ohne die Kennzeichnung zu. Erst die spätere Zustellung beim Verbinden ignoriert das Board.

Quelltext: `firmware/app/phase2/restart_ctl.c` (Annahme, Startgrund), `firmware/sys/sys_netapp.c` (Ablauf), `firmware/platform/stm32f412rg/sys_reset.c` (Reset). Tests: `test_restart_ctl.c`, `test_modbus_pdu.c`, `test_edge_net.c` (n21), `test_sys.c`, `test_hw.c`.
