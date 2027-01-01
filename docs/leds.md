# LEDs: Statusanzeige und Schalten über MQTT und Modbus

Schalten ab Firmware 0.5.0, Statusanzeige ab 0.14.0. Marken: `[BEWIESEN]` (am Host oder im Code geprüft), `[UNBEKANNT]` (am Board noch nicht gesehen).

## Was die LEDs bedeuten (ab 0.14.0)

**Grün steht für WLAN, Blau für MQTT, Orange und Gelb für Modbus.**

| LED | dunkel | blitzt kurz alle 2 s | leuchtet |
|---|---|---|---|
| Wi-Fi, grün (PB2) | WLAN aus oder gesperrt | verbindet sich | WLAN steht, IP-Adresse vorhanden |
| Azure, blau (PC0) | MQTT ausgeschaltet | eingeschaltet, kein Broker verbunden | mit dem Broker verbunden |
| User, gelb (PC13) | Modbus ausgeschaltet | eingeschaltet, keine Gegenstelle verbunden | mindestens eine Gegenstelle verbunden |

- **Die gelbe LED bleibt schaltbar.** Ab dem ersten Befehl (`user/set` oder Coil 0) gilt bis zum nächsten Neustart des Boards nur noch der Befehl, auch nach `OFF`. Befehle für die RGB-LED ändern daran nichts.
- **Gemeldet wird nur der geschaltete Zustand.** Zeigt die gelbe LED Modbus an, steht in MQTT und in Coil 0 weiter „aus“.
- Zwei oder drei Blitze der gelben LED bedeuten WLAN-Sperre, siehe unten.
- Läuft das Netz nicht (keine gültige Konfiguration, Chipfirmware fehlt, Sensorabbruch), sind alle drei dunkel. Ausnahme: eine gelbe LED, die Sie vorher eingeschaltet haben, außer beim Sensorabbruch.
- MQTT prüft seine Verbindung einmal je Sekunde, so lange kann die blaue LED nachhängen.
- Am Host geprüft `[BEWIESEN]`. Am Board im Kurztest angesehen (2027-01-01, 0.14.0) `[BEWIESEN]`: Grün und Blau leuchten bei stehender Verbindung, Gelb blitzt ohne Modbus-Gegenstelle und leuchtet mit ihr, nach dem Start wechselt die RGB-LED zwischen Blau und Orange.
- Nur am Host geprüft: die Anzeige bei ausgefallenem WLAN oder Broker und die Übernahme der gelben LED durch einen Befehl.

## Schaltbare LEDs

| LED | Pin | Steuerung | MQTT | Modbus |
|---|---|---|---|---|
| Benutzer-LED, gelb | PC13 | ein/aus | `user` | Coil 0 |
| RGB-LED | PB4 rot, PB3 grün, PC7 blau | ein/aus und Farbe | `rgb`, `farbe` | Coil 1, Register 100 bis 102 |

Eine Einstellung ist nicht nötig. Die LEDs sind schaltbar, sobald MQTT oder Modbus eingeschaltet ist.

## Verhalten

- **Ein Zustand für beide Wege.** Der letzte Befehl gilt. Was Modbus ändert, meldet auch MQTT.
- **Ein/aus und Farbe sind getrennt.** Eine neue Farbe schaltet die LED nicht ein, und Ausschalten vergisst die Farbe nicht.
- **Dunklere Werte leuchten schwächer.** Einen eigenen Helligkeitswert gibt es nicht: `128,64,0` ist `255,128,0` mit halber Helligkeit.
- **Nach dem Einschalten** sind beide LEDs ausgeschaltet, die Farbe ist Weiß. Die gelbe zeigt dann Modbus an.
- **Protokollanzeige:** Nach jedem Start des Netzes (Einschalten, Speichern der Konfiguration) zeigt die RGB-LED 5 s lang, was eingeschaltet ist: **Blau** nur MQTT, **Orange** nur Modbus, **Blau und Orange im Wechsel** (je 0,5 s) beides. Vor 0.14.0 leuchtete sie bei beiden grün. Sie zeigt die Einstellung, nicht ob die Verbindung steht. Gemeldet wird dabei weiter der geschaltete Zustand. Wer die RGB-LED in dieser Zeit ein- oder ausschaltet oder färbt, beendet die Anzeige sofort. Bleibt die LED dunkel, läuft das Netz nicht (keine gültige Konfiguration, Chipfirmware fehlt).
- **WLAN-Abbruch und Speichern der Konfiguration** ändern nichts an den LEDs.
- **Sensorabbruch** (E1, E2, E6, E7 auf dem Display) schaltet beide aus und beendet das Netz. Dazu kommt es erst nach drei Fehlern desselben Sensors in Folge oder bei dauerhaft unglaubwürdigen Werten.
- **WLAN-Sperre:** Ihr Blinkmuster auf der gelben LED hat Vorrang vor Befehlen.
- Wann welche Farbe leuchtet, entscheidet die Steuerung oder Home Assistant. Außer der Statusanzeige und der Anzeige nach dem Start blinkt das Board nicht von sich aus.

## Kürzel auf dem Display

Ab Firmware 0.7.0 zeigen zwei Zeilen rechts je ein Kürzel, beide in normaler Schrift:

```
T 21.5C H 45.0%    BI     eingeschaltet: MQTT und Modbus TCP
ACC -12 30 1001    MQ     verbunden: nur MQTT
```

**Erste Zeile, eingeschaltete Protokolle:**

| Kürzel | Bedeutung | RGB-LED nach dem Start |
|---|---|---|
| `MQ` | nur MQTT aktiv | Blau |
| `MB` | nur Modbus TCP aktiv | Orange |
| `BI` | bimodal: MQTT und Modbus TCP parallel aktiv | Blau und Orange im Wechsel (vor 0.14.0: Grün) |
| `--` | das Netz läuft nicht (keine gültige Konfiguration, Chipfirmware fehlt, Zufallsquelle gestört) | dunkel |

- Kürzel und LED kommen aus derselben Funktion (`mode_index()` in `sys_netapp.c`) und können sich nicht widersprechen. Die Buchstaben zeigen die Einstellung.
- Bei WLAN-Sperre steht es hinter `WLAN GESPERRT`. Bei Sensorabbruch (`ABBRUCH E…`) fehlt es, das Netz ist dann aus.
- Das Display zeichnet alle 3 s neu, so lange kann das Kürzel nach dem Speichern nachhängen.
- Die Zeile hat 21 Zeichen. Der Text davor braucht im Messbereich des HTS221 höchstens 17. Liefert der Sensor Unsinn mit mehr als 18 Zeichen, entfällt das Kürzel, der Text bleibt vollständig `[BEWIESEN]` im Host-Test.

**Zweite Zeile, tatsächlich verbundene Protokolle:**

| Kürzel | Bedeutung |
|---|---|
| `MQ` | mit dem Broker verbunden |
| `MB` | mindestens eine Modbus-Gegenstelle verbunden |
| `BI` | beides |
| `--` | keine Verbindung |

Sind beide Protokolle eingeschaltet, aber nur eines verbunden, steht oben `BI` und unten `MQ` oder `MB`. Dasselbe Kürzel nennt `status` in der Zeile `Verbunden:`.

- Trennt eine Steuerung nach jeder Abfrage, wechselt die Anzeige entsprechend. Sie folgt mit bis zu 3 s Verzögerung.
- Sind die Beschleunigungswerte zu lang (starke Bewegung), steht `A-1999 …` statt `ACC -1999 …`. So bleiben alle Werte und das Kürzel vollständig, auch im längsten Fall `[BEWIESEN]` im Host-Test.
- Bei WLAN-Sperre und Sensorabbruch stehen dort Meldungen und kein Kürzel. Eine Verbindung gibt es dann nicht.
- Am Board geprüft (2026-12-30, Firmware 0.7.0): `BI`, `MQ`, `MB` und `--` folgen beim Verbinden und Trennen einer Gegenstelle und beim Ein- und Ausschalten von MQTT (`status`), das Display hat der Nutzer angesehen `[BEWIESEN]`. Broker weg bei stehender Modbus-Verbindung: nur im Host-Test.
- Firmware vor 0.7.0 zeigte die Verbindung durch invertierte Zeichen in der ersten Zeile.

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
pattern write homeassistant/device_automation/%c/#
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
