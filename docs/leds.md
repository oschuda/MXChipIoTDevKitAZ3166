# LEDs über MQTT und Modbus schalten

Ab Firmware 0.5.0. Marken: `[BEWIESEN]` (am Host oder im Code geprüft), `[UNBEKANNT]` (am Board noch nicht gesehen).

| LED | Pin | Steuerung | MQTT | Modbus |
|---|---|---|---|---|
| Benutzer-LED, gelb | PC13 | ein/aus | `user` | Coil 0 |
| RGB-LED | PB4 rot, PB3 grün, PC7 blau | ein/aus und Farbe | `rgb`, `farbe` | Coil 1, Register 100 bis 102 |

Eine Einstellung ist nicht nötig. Die LEDs sind schaltbar, sobald MQTT oder Modbus eingeschaltet ist.

## Verhalten

- **Ein Zustand für beide Wege.** Der letzte Befehl gilt. Was Modbus ändert, meldet auch MQTT.
- **Ein/aus und Farbe sind getrennt.** Eine neue Farbe schaltet die LED nicht ein, und Ausschalten vergisst die Farbe nicht.
- **Dunklere Werte leuchten schwächer.** Einen eigenen Helligkeitswert gibt es nicht: `128,64,0` ist `255,128,0` mit halber Helligkeit.
- **Nach dem Einschalten** sind beide LEDs aus, die Farbe ist Weiß.
- **Protokollanzeige:** Nach jedem Start des Netzes (Einschalten, Speichern der Konfiguration) zeigt die RGB-LED 5 s lang, was eingeschaltet ist: **Blau** nur MQTT, **Orange** nur Modbus, **Grün** beides. Sie zeigt die Einstellung, nicht ob die Verbindung steht. Gemeldet wird dabei weiter der geschaltete Zustand. Wer die RGB-LED in dieser Zeit ein- oder ausschaltet oder färbt, beendet die Anzeige sofort. Bleibt die LED dunkel, läuft das Netz nicht (keine gültige Konfiguration, Chipfirmware fehlt).
- **WLAN-Abbruch und Speichern der Konfiguration** ändern nichts an den LEDs.
- **Sensorabbruch** (E1, E2, E6, E7 auf dem Display) schaltet beide aus und beendet das Netz. Dazu kommt es erst nach drei Fehlern desselben Sensors in Folge oder bei dauerhaft unglaubwürdigen Werten.
- **WLAN-Sperre:** Ihr Blinkmuster auf der gelben LED hat Vorrang vor Befehlen.
- Wann welche Farbe leuchtet, entscheidet die Steuerung oder Home Assistant. Das Board blinkt und überblendet nicht von sich aus.

## Kürzel auf dem Display

Die letzten beiden Stellen der ersten Zeile zeigen dauerhaft, was eingeschaltet ist, zum Beispiel `T 21.5C H 45.0%    MQ`.

| Kürzel | Bedeutung | RGB-LED nach dem Start |
|---|---|---|
| `MQ` | nur MQTT aktiv | Blau |
| `MB` | nur Modbus TCP aktiv | Orange |
| `BI` | bimodal: MQTT und Modbus TCP parallel aktiv | Grün |
| `--` | das Netz läuft nicht (keine gültige Konfiguration, Chipfirmware fehlt, Zufallsquelle gestört) | dunkel |

- Kürzel und LED kommen aus derselben Funktion (`mode_index()` in `sys_netapp.c`) und können sich nicht widersprechen. Die Buchstaben zeigen die Einstellung.
- **Invertiert (dunkle Schrift auf hellem Feld) heißt: Die Verbindung steht.** `MQ`: mit dem Broker verbunden. `MB`: mindestens eine Gegenstelle verbunden. `BI`: je Buchstabe, `B` = MQTT verbunden, `I` = Modbus verbunden. Farben kann das Display nicht, es ist einfarbig.
- Trennt eine Steuerung nach jeder Abfrage, wechselt die Anzeige für Modbus entsprechend.
- Bei WLAN-Sperre steht es hinter `WLAN GESPERRT`. Bei Sensorabbruch (`ABBRUCH E…`) fehlt es, das Netz ist dann aus.
- Das Display zeichnet alle 3 s neu, so lange kann das Kürzel nach dem Speichern nachhängen.
- Die Zeile hat 21 Zeichen. Der Text davor braucht im Messbereich des HTS221 höchstens 17. Liefert der Sensor Unsinn mit mehr als 18 Zeichen, entfällt das Kürzel, der Text bleibt vollständig `[BEWIESEN]` im Host-Test.

## MQTT

Alle Topics beginnen mit `homesphere/edge/<knoten>/led/`.

| Befehl | Inhalt | Zustand (QoS 1, retained) |
|---|---|---|
| `user/set` | `ON` oder `OFF` | `user` |
| `rgb/set` | `ON` oder `OFF` | `rgb` |
| `farbe/set` | `R,G,B`, je 0 bis 255, ohne Leerzeichen und führende Nullen, z. B. `255,128,0` | `farbe` |

```
mosquitto_pub -h <broker> -u <benutzer> -P <kennwort> -t homesphere/edge/<knoten>/led/farbe/set -m 255,128,0
mosquitto_pub -h <broker> -u <benutzer> -P <kennwort> -t homesphere/edge/<knoten>/led/rgb/set -m ON
```

- Alles andere wird ignoriert und gezählt (`status`, Zeile `LED:`, „ungueltig“).
- **Befehle ohne „retain“ senden.** Gespeicherte Befehle ignoriert das Board. Sonst würde ein alter Befehl nach jeder Wiederverbindung den aktuellen Zustand überschreiben.
- Der Zustand geht nach jeder Änderung und nach jedem Verbinden hinaus.

**Rechte am Broker.** Das Konto des Boards muss die Befehle lesen und die neuen Anmeldungen schreiben dürfen. Beispiel für Mosquitto:
```
user <benutzer>
pattern write homesphere/edge/%c/#
pattern write homeassistant/sensor/%c/#
pattern write homeassistant/light/%c/#
pattern read homesphere/edge/%c/led/+/set
```
Lehnt der Broker das Abonnement ab, laufen die Messwerte weiter, und `status` nennt es in der Zeile `LED:`. Mosquitto kann ein Abonnement auch annehmen und die Befehle trotzdem zurückhalten. Dann bleiben die Zähler bei 0.

## Home Assistant

Das Board meldet zwei Lichter an: `homeassistant/light/<knoten>/led_user/config` und `…/led_rgb/config`, das zweite mit Farbwähler. Nach dem Quelltext von Home Assistant (Zweig `dev`, 2026-12-29) sendet es die Farbe als `R,G,B` mit eingerechneter Helligkeit und danach `ON`. `[UNBEKANNT]`, ob die installierte Version das auch tut. Prüfung: Farbe wählen, dann nur dimmen und am Topic `farbe/set` mitlesen.

## Technik

- PWM ohne Interrupt: TIM3 Kanal 1 (PB4), TIM2 Kanal 2 (PB3), TIM3 Kanal 2 (PC7), 16 MHz / 63 / 255 = 995,9 Hz auf allen drei Kanälen. 0 ist dauerhaft aus, 255 dauerhaft an `[BEWIESEN]` im Registermodell.
- PB3 und PB4 sind nach dem Reset JTAG-Pins. SWD (PA13, PA14) und I2C1 (PB8, PB9) bleiben unberührt.
- Die Polarität steht je LED als Konstante in `sys_led.c` (`LED_USER_ACTIVE_LOW`, `LED_RGB_ACTIVE_LOW`).
- Die drei Farbkanäle leuchten verschieden hell. Farben wirken deshalb anders als am Bildschirm, ein Weißabgleich ist nicht eingebaut.
- Quelltext: `firmware/app/phase2/led_ctl.c` (Zustand), `firmware/platform/stm32f412rg/sys_led.c` (Ausgabe).
