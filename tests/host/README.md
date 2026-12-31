# tests/host/

Host-Tests für die Phase-2-Anwendungslogik (`firmware/app/phase2/app_logic.h/.c`).

## Was dieser Ordner ist

- Logiktests auf dem Host (Simulation). Zeit ist simuliert, Slot-Callbacks sind Stubs.
- **Kein** Board, **kein** I²C, **kein** Display, **kein** ST-LINK, **kein** Netz.
- **Kein** Hardwarenachweis. Nach `tests/README.md` gilt ein Offline-Test nicht als Nachweis für Hardwarefunktion.
- Nicht im CMake-Build. Die Testdateien werden von dort nicht erfasst. Die getestete Logik wird nur bei `EDGE_PHASE2=ON` in `phase2.elf` gebaut (`firmware/cmake/phase2.cmake`).

## Dateien

| Datei | Zweck |
|---|---|
| `test_app_logic.c` | 24 Testfunktionen (T01–T23, mit T06b), 116 Prüfungen. T23: Bus-Stopp nach ABBRUCH erst nach der einmaligen Anzeige. Zeitraster, reservierter LPS22HB-Slot, Timeout, Fehlerzähler, Abbruch nach drei Fehlern in Folge, Formatierung, Messumrechnung, Plausibilität, Setup-Bits, Stuck-Erkennung. Ab T16: Rahmenintegration über `app_step()`, Fütterung in jedem Schleifendurchlauf (T17), Abbruchverhalten ohne Neustart (T18), Abbruch-UART-Zeile alle 10 s (T19), erster Abbruchcode bleibt (T20), Abbruchzeilen (T21), Platzmangel beim Formatieren (T22) |
| `test_wifi_step.c` | 14 Testfunktionen (T01–T14), 91 Prüfungen. WLAN-Zustandsautomat (`firmware/app/phase2/wifi_step.c`) gegen einen Fake-Port: Zustandsfolge, Backoff mit Verdopplung und Deckel, Timeout, Verbindungsverlust, Abschalten, Zeitüberlauf, Eingabeprüfung der Zugangsdaten, ein Port-Aufruf je Schritt. Kein WLAN-Treiber, kein Funknachweis |
| `test_mqtt_step.c` | 23 Testfunktionen (T01–T23), 128 Prüfungen. FIFO (Kapazität, Argumente, Reihenfolge, Verlust beim Abbruch), Retain, Last Will, Verbindungszähler, MQTT-Zustandsautomat (`firmware/app/phase2/mqtt_step.c`) gegen einen Fake-Port: Broker-Prüfung, Nachrichtenplatz (neueste gewinnt), Wartezeit mit Verdopplung und Deckel, Verbindungs-Timeout, Prüfabstand, Netzverlust, Zeitüberlauf, zufällige Folge mit höchstens einem Port-Aufruf je Schritt. Kein MQTT-Client, kein Broker |
| `test_net_step.c` | 11 Testfunktionen (T01–T11), 52 Prüfungen. Verbindungsschicht (`firmware/app/phase2/net_step.c`) mit beiden Automaten gegen zwei Fake-Ports: 100-ms-Raster, abwechselnd WLAN und MQTT, höchstens ein Port-Aufruf je Tick, MQTT wartet auf WLAN, Abschalten, Zufallsfolge. Kein WLAN-Treiber, kein Broker |
| `port_contract/test_port_contract.c` | 11 Vertragstests (T1–T11), 82 Prüfungen. Port-Adapter (`port_contract/port_adapter.c`) gegen einen Test-Shim (`port_contract/wlan_shim.h`): Join-Fehler, Join-Timeout mit `leave()`, Link-Abbruch, publish-Fehler mit FIFO-Leerung und `mqtt_lost`, unvollständiger Port, Zugangsdaten-Grenzen, `net_tick`-Takt (100 ms, abwechselnd WLAN und MQTT), Neuaufbau mit erneut eingereihter Discovery (`net_announce_pending`), Grenzfälle der Einreihung, MQTT bei WLAN-Abbruch, Aufräumen vor dem nächsten Join. Kein mico-os-Code, kein Treiber. Entwurf und Entscheidungspunkte: `port_contract/README.md` |
| `test_discovery.c` | 5 Testfunktionen (D1–D5), 105 Prüfungen. Discovery-Configs (`firmware/app/phase2/discovery.c`): Länge (232 und 227 Byte), Pflichtfelder, Reihenfolge, erneutes Senden nach WLAN-Abbruch und nach publish-Fehler, ohne Port keine Wirkung. Kein Broker, kein Home Assistant |
| `test_bcm_frame.c` | 10 Testfunktionen (F01–F10), 234 Prüfungen. Rahmenformat SDPCM/CDC/BDC des WLAN-Chips (`firmware/drivers/bcm43362/bcm_frame.c`) mit festen Bytefolgen, Grenzwerten und 100 000 Zufallsrahmen. Kein Chip, kein SDIO |
| `chip_sim/` | Treiberablauf (`firmware/drivers/bcm43362/bcm_drv.c`) gegen einen simulierten Chip: 32 Testgruppen, 107 949 Prüfungen. Start, Firmware-Upload, Abfragemodus ohne Funk, Ländercode und begrenzte Sendeleistung vor `UP`, Join, Fristen, Fehlerpfade. Siehe `chip_sim/README.md` |
| `test_schritt_a.c` | Ablauf des Board-Testprogramms `../board/fw_upload/schritt_a.c` gegen den simulierten Chip, 682 Prüfungen. Kein Board |
| `test_schritt_b.c` | Ablauf von `../board/fw_upload/schritt_b.c` gegen den simulierten Chip, mit Zufallsbytes statt der Chip-Firmware. 2460 Prüfungen mit `-O2`, 242 mit Sanitizern (nur jede 11. Fehlerstelle). Kein Board |
| `test_schritt_c.c` | Ablauf von `../board/fw_upload/schritt_c.c` (Start der Chip-Firmware ohne Join) gegen den simulierten Chip, mit Zufallsbytes statt Firmware und NVRAM. 7999 Prüfungen mit `-O2`, 775 mit Sanitizern. Kein Board |
| `test_schritt_d.c` | Ablauf von `../board/fw_upload/schritt_d.c` (Treiber `bcm_drv.c` mit drei Leseabfragen, ohne Funk) gegen den simulierten Chip, mit Zufallsbytes statt Firmware und NVRAM. Bildet auch den Board-Lauf nach (Ausgabe zeilengleich, 950 ms, 6 ms). 3058 Prüfungen mit `-O2` (jede 3. Fehlerstelle), 799 mit Sanitizern (jede 23.). Kein Board |
| `test_schritt_e.c` | Ablauf von `../board/fw_upload/schritt_e.c` (Funk kurz ein, passive Suche, aus) gegen den simulierten Chip, mit Zufallsbytes statt Firmware und NVRAM. Zeitgeber und Spannungsmessung sind nachgestellt. 17180 Prüfungen mit `-O2`, 11647 mit Sanitizern. Kein Board |
| `test_schritt_f.c` | Ablauf von `../board/fw_upload/schritt_f.c` (ein WLAN-Join, halten, trennen) gegen den simulierten Chip, mit erfundenen Zugangsdaten. 13 795 Prüfungen mit `-O2`, 6 379 mit Sanitizern. Prüft nach jedem Lauf auch, dass Kennwort, Netzname und MAC-Adresse nirgends stehen bleiben. Kein Board |
| `test_sgp30.c` | Gassensor (`firmware/app/phase2/sgp30.c`) gegen einen simulierten SGP30: CRC-8 (Datenblattwert `0xBEEF` = `0x92`), absolute Feuchte, Aufwärmphase mit festen Werten, 1-Hz-Takt, Feuchteübergabe, fehlender Sensor mit 30-s-Wiederholung, Pruefsummen- und Busfehler, Abschalten, Zeitüberlauf. 163 Prüfungen. Kein Sensor |
| `test_edge_config.c` | Konfiguration (`firmware/app/config/`): Pflichtfelder ohne Vorgabe, Datensatz mit Prüfsumme, zwei Kopien mit Stromausfall an jeder Stelle und fehlerhaftem Flash, Konsole ohne Echo. 612 Prüfungen |
| `test_config_record.sh` | Werkzeug `firmware/tools/config_record.py` gegen den C-Leser: zwei gültige Datensätze, 27 Ablehnungen, keine Werte in der Ausgabe |
| `test_wpa_crypto.c`, `test_wpa_crypto.py` | SHA-1, HMAC, PBKDF2, PRF, AES und Schlüssel-Auspacken gegen veröffentlichte Beispiele (FIPS 180-4, FIPS 197, RFC 2202, RFC 3394, IEEE 802.11) und 5 100 Zufallsfälle aus Python/OpenSSL |
| `test_wpa2.c`, `wpa_ap/` | Eigene WPA2-Anmeldung (`wpa2.c`) gegen einen selbst geschriebenen Testrouter, der die Krypto von OpenSSL benutzt: Ablauf, Schlüsselwechsel, Wiederholungen, Fälschungen, 300 000 Zufallsrahmen. Braucht `libssl-dev` |
| `test_bcm_wpa2.c` | Dieselbe Anmeldung im WLAN-Treiber gegen Chip-Simulator und Testrouter: Reihenfolge Antwort vor Schlüssel, falsches Kennwort, verlorene Nachrichten, Zufallsstörungen, kein Schlüssel bleibt im Speicher |
| `hostapd/` | `wpa2.c` gegen das **echte** Programm `hostapd` mit simulierten Funkkarten. Braucht root und `mac80211_hwsim`, läuft **nicht** in `build.sh`: `sudo sh tests/host/hostapd/lauf.sh` |
| `test_edge_net.c`, `net_sim/` | **Netzbetrieb** vom Chipstart bis zur MQTT-Nachricht, mit Treiber und lwIP. Siehe `net_sim/README.md`. 3 503 Prüfungen mit `-O2`, 2 925 mit Sanitizern |
| `test_sys.c` | Bausteine aus `firmware/sys/`: Ringpuffer, SHA-256, Zufallsquelle, Flash mit Watchdog-Budget, Sperranzeige, Prüfung der Chipfirmware, SDIO-Bus gegen den simulierten Chip und der Ablauf Konsole → Flash → Netz → Sperre → Neustart. 242 030 Prüfungen. Prüft keine Register, kein DMA, keine Zeiten. Kein Board |
| `test_hw.c`, `hw_mock/` | Die Hardwareschichten (`platform/stm32f412rg/sys_*.c`) gegen ein Registermodell mit Störungen: Flash, SDIO mit DMA und Karteninterrupt, Konsolenempfang, Zufallsgenerator, LED. Belegt Reihenfolge, Masken und Fehlerwege, **nicht** das Verhalten des STM32 |
| `test_phase2_main.cpp`, `phase2_stub/` | Die unveränderte Hauptschleife aus `phase2_main.cpp`: Konsole, Netzschritt, Messwerte, Verhalten bei `ABBRUCH E…` |
| `test_phase2_slots.c` | Die vier Displayzeilen aus dem unveränderten `phase2_slots.c`: Messwerte an den Grenzen, Kürzel `MQ`/`MB`/`BI`/`--`, verbundene Protokolle in Zeile 2, Sensorausfall, WLAN-Sperre, Abbruch. Keine Zeile länger als 21 Zeichen, nichts invertiert. 57 Prüfungen |
| `test_oled.c` | Displaytreiber (`firmware/drivers/oled/`) gegen ein Modell des SSD1306: Einrichtung, alle 95 Zeichen, Zeilenende, Übertragung nach verlorenem Byte. Dazu die Schrifttabelle gegen ihre Vorlage |
| `test_restart_ctl.c` | Neustart auf Anforderung: Code, Sperrzeit, Startgrund |
| `test_txp_ctl.c` | Sendeleistung aus der Ferne: Annahme, Prüffenster, Rückfall, Sperrliste, JSON |
| `test_sys_supply.c` | Rechenteil der Versorgungsmessung |
| `test_sys_mem.c` | Höchststand des Stapels (Füllmuster) an einem nachgestellten Bereich |
| `test_led_ctl.c`, `test_modbus_pdu.c` | LED-Zustand und Modbus-Protokollkern: jede Funktion, Grenzen, Ausnahmen, Zufallseingaben |
| `test_lps22.c`, `test_panel.c` | Luftdrucksensor (Umrechnung, Ausfälle) und Tasten mit Displayseiten (Entprellung, langer Druck, Rückkehr) |
| `test_modbus_probe.sh`, `modbus_socket.c` | Abnahmewerkzeug `tools/modbus_probe.py` gegen denselben Protokollkern hinter einem Linux-Socket |
| `test_layout.py` | Flash-Aufteilung und Watchdog-Budget aus den Quellen |
| `gegenprobe_sys.py` | baut 285 Fehler ein und erwartet je einen roten Test. Läuft **nicht** in `build.sh`. Ein Namensteil als Angabe wählt aus |
| `nuttx_ref/` | Differenztest desselben Codecs gegen unveränderten NuttX-Code. Braucht `NUTTX_DIR`, läuft **nicht** in `build.sh`. Siehe `nuttx_ref/README.md` |
| `build.sh` | baut und startet alle Tests zweimal: mit ASan/UBSan (`-O1`) und ohne Sanitizer (`-O2`), unabhängige Teile gleichzeitig (`JOBS`, Vorgabe 3), rund 5 Minuten. Einzelne Teile als Angabe: `sh tests/host/build.sh sys edge_net` |

Die getestete Logik liegt in `firmware/app/phase2/`:
- `app_logic.h`
- `app_logic.c`

Der eigene WLAN-Treiber (Rahmen-Codec und Ablauf) liegt in `firmware/drivers/bcm43362/` und ist in keinem Firmware-Build. Dasselbe gilt für `firmware/app/config/` und `firmware/net/`. Einordnung: `port_contract/README.md`, Abschnitt 10.

## Abhängigkeiten

- Nur C99-Standardbibliothek (`stdint.h`, `stddef.h`, `stdio.h`, `string.h`).
- Host-Compiler: `gcc` oder `clang` (Standard `gcc`, Umschalten über `CC`).
- Keine Abhängigkeit zu `firmware/platform/`, HAL, CMake oder der Arm-Toolchain. Nur der Netzbetrieb braucht `firmware/third_party/lwip`, nur `test_config_record.sh` braucht Python 3.
- Laufzeit des Gesamtlaufs: rund 30 Minuten auf dem Raspberry Pi 3B+.

## Aufruf

```sh
sh tests/host/build.sh
```

Erwartete Ausgabe jedes Laufs: `ERGEBNIS: 122 bestanden, 0 fehlgeschlagen` (app_logic) und `ERGEBNIS: 91 bestanden, 0 fehlgeschlagen` (WLAN-Automat), `ERGEBNIS: 129 bestanden, 0 fehlgeschlagen` (MQTT-Automat), `ERGEBNIS: 52 bestanden, 0 fehlgeschlagen` (Verbindungsschicht) und `port_contract: 94 bestanden, 0 fehlgeschlagen` (Port-Adapter) und `discovery: 331 bestanden, 0 fehlgeschlagen` (Discovery) und `bcm_frame: 234 bestanden, 0 fehlgeschlagen` (Rahmen-Codec) und `bcm_drv: 107949 bestanden, 0 fehlgeschlagen` (Treiberablauf) und `schritt_a: 682 bestanden, 0 fehlgeschlagen` (Board-Testprogramm Schritt A) und `schritt_b: 242` beziehungsweise `2460 bestanden, 0 fehlgeschlagen` (Schritt B) und `schritt_c: 775` beziehungsweise `7999 bestanden, 0 fehlgeschlagen` (Schritt C) und `schritt_d: 799` beziehungsweise `3058 bestanden, 0 fehlgeschlagen` (Schritt D). Das Skript endet mit Rückgabe 0 nur, wenn alle Läufe fehlerfrei sind.

Das Skript legt nur ein temporäres Verzeichnis an und löscht es beim Beenden.

## Grenzen

- Der Host-Build nutzt `gcc` 11 (bzw. `clang`), der Zielbau `arm-none-eabi-gcc` 10.3.1. Die Ergebnisse sind nicht ohne Zielbau übertragbar.
- Der Timeout ist eine Buchführung nach dem Aufruf. Ein wirksamer Schutz vor Hängen braucht Arbeit auf dem Ziel.
- Stack, RAM und Flash des Zielcodes werden hier nicht gemessen.

## Status

Eingecheckt. Gesamtstand des Projekts: `HOST_ABSCHLUSS.md` im Hauptordner.
