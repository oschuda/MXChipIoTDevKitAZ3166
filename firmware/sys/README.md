# firmware/sys/

Die Bausteine, mit denen der Netzbetrieb in `phase2.elf` läuft. Stand 2027-01-01, Firmware 0.13.0.

Alle Bausteine laufen am Board, geprüft an einem AZ3166. Mit 0.13.0 waren es 11 Stunden unter Last ohne Ausfall und ohne SDIO-Fehler `[BEWIESEN]` ([modbus.md](../../docs/modbus.md)).

## Bauen

```
cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=<Repo>/cmake/arm-none-eabi.cmake -DCMAKE_BUILD_TYPE=Release \
      -DEDGE_PHASE2=ON -DEDGE_NET_ENABLE=ON -DEDGE_NET_PORT=ON -DEDGE_IWDG_ENABLE=ON -S firmware -B build/port
cmake --build build/port
```

Alle vier Schalter stehen ab Werk auf OFF. Ohne `EDGE_NET_PORT` entsteht ein Abbild ohne Funk und ohne Konsole. Das Ergebnis zum Aufspielen ist `phase2.bin`.

| Abbild 0.13.0, GCC 14.2.1 | Wert |
|---|---|
| `phase2.bin` | 121 812 Byte, SHA-256 `cd5bb5fc8936fd0a43fa79b2f7c8769337bae214788d6fc666e09ae694dbd0af` |
| Feste Daten im RAM | 53 736 von 131 072 Byte, mehr im [Speicherbudget](../../docs/speicherbudget.md) |
| Verbotene Libc-Symbole | keine (`check_phase2_symbols.sh`) |

Dieselbe Prüfsumme ergibt sich nur mit derselben Werkzeugkette ([abhaengigkeiten.md](../../docs/abhaengigkeiten.md), Abschnitt 3).

## Teile

| Portabel | Hardwareschicht (`platform/stm32f412rg/`) | Aufgabe |
|---|---|---|
| `sys_sdio` | `sys_sdio_stm32.c` | `bcm_bus_t` für den WLAN-Treiber: CMD52, CMD53 mit DMA2 Stream 3 Kanal 4, Zwischenpuffer 2048 Byte, Kartensuche in Schritten mit Frist |
| `sys_flash` | `sys_flash_stm32.c` | `cfg_flash_t` für Sektor 10 und 11. Löschen und Programmieren aus dem RAM, Watchdog-Budget (G-F) |
| `sys_ring` | `sys_uart_rx.c` | Konsolenempfang: USART6 RX (PA12), Interrupt, Ringpuffer 256 Byte |
| `sys_rng` | `sys_rng_stm32.c` | Zufallsgenerator mit Selbsttest, bleibt nach einem Fehler gesperrt |
| `sys_lock_view` | `sys_led.c` | Anzeige der Sperre `BCM_ST_LOCKED`. Der Treiber bedient alle LEDs: grün, blau, gelb und RGB ([leds.md](../../docs/leds.md)) |
| `sys_blob`, `sys_sha256` | `sys_qspi_stm32.c` (externer Flash, nur lesen) | Firmware und Kalibrierdaten des WLAN-Chips finden und prüfen |
| `sys_aes`, `sys_sha1` | – | Kryptografie für die eigene WPA2-Anmeldung |
| `sys_mem` | `sys_mem_stm32.c` | Abbildgröße, feste Daten und Höchststand des Stapels |
| `sys_supply` | `sys_supply_stm32.c` | Versorgungsspannung überwachen |
| – | `sys_keys.c` | Tasten A (PA4) und B (PA10) |
| – | `sys_reset.c` | Neustart auf Anforderung und Startgrund |
| `sys_netapp` | Verdrahtung in `app/phase2/phase2_main.cpp` | Konsole, Konfiguration, Netz, Messwerte |

## Verhalten

- **Fail-closed:** Das Netz startet nur mit gültiger Konfiguration, geprüfter Chipfirmware und laufender Zufallsquelle. Sonst bleibt der Chip stromlos. `country` hat keine Vorgabe, die Sendeleistung kürzt der Treiber auf 13,5 dBm (EU) oder 10 dBm.
- **Konsole** (115200 Bd, ohne Echo): Befehle wie in `app/config/config_console.h`, dazu `status`. Ausgaben nennen nie Netzname, Kennwort, Broker oder Benutzer.
- **Speichern:** Vor dem Schreiben wird das Netz beendet, danach neu gestartet, auch wenn das Schreiben scheitert.
- **Sperre:** Die Benutzer-LED (PC13) blitzt je 2 s zweimal (Start mehrfach gescheitert) oder dreimal (zu viele Ausfälle). Die Konsole meldet den Wechsel einmal, das OLED zeigt `WLAN GESPERRT`. Freigabe nur mit `entsperren`.
- **Messwerte:** Nach jedem Messrahmen gehen die Werte an das Topic `telemetry` und in die Modbus-Register ([mqtt-anbindung.md](../../docs/mqtt-anbindung.md), [modbus.md](../../docs/modbus.md)).
- **Abbruch der Sensorik** (`ABBRUCH E…`): Das Netz wird geordnet beendet und der WLAN-Chip ausgeschaltet: `offline` an den Broker, MQTT schließen, vom WLAN abmelden, dann PA9 aus. Spätestens nach 3 s geht der Strom in jedem Fall aus. War die Verbindung noch nicht aufgebaut, geht er sofort aus. Erst danach wird I2C1 stillgelegt. Das Netz startet bis zum Neustart nicht wieder, auch nicht durch `speichern`. Die Konsole bleibt bedienbar. Ein `DOWN`-Befehl an die Firmware wird nicht geschickt: Abgeschaltet wird über den Reset-Pin.

## Flash-Aufteilung

| Adresse | Sektoren | Inhalt |
|---|---|---|
| `0x08000000` | 0 bis 4 | Abbild, höchstens 131 072 Byte. Das Linkerskript bricht erst bei `0x08040000` ab, auf die Grenze zu Sektor 5 muss man selbst achten |
| `0x08020000` | 5 | auf unserem Board noch Herstellerdaten |
| `0x08040000` | 6, 7 | Firmware und NVRAM des WLAN-Chips, Kopf `WBLB` (`sys_blob.h`) |
| `0x080942AA` | 8 | Kalibrierdaten ab Werk (auf unserem Board). Nur gelesen, gesucht in den Sektoren 5 bis 9, wenn der Chip-Bereich keine enthält |
| `0x080C0000` | 10, 11 | Konfiguration, zwei Kopien (ADR-07) |
| `0x90002000` | externer Flash | Chip-Firmware 5.90.230.10 ab Werk (auf unserem Board). Nur gelesen, und nur wenn der Chip-Bereich leer ist oder keinen Kopf `WBLB` hat (`sys_blob_select`, `sys_qspi_stm32.c`) |

Die Chip-Firmware ist nie Teil des Abbilds. Fehlt sie im Chip-Bereich **und** im externen Flash, meldet `status` „Chipfirmware: nicht verwendbar“ und das Netz bleibt aus. Dann hilft nur, eine zugelassene Fassung in den Chip-Bereich aufzuspielen.

Bleibt der Funk nach dem Aufspielen über eine fremde Firmware aus, das Board einmal vom Strom trennen: Ein Reset setzt den externen Flash nicht zurück. `[PLAUSIBEL]`

## Am Board gemessen

| Punkt | Ergebnis |
|---|---|
| SDIO mit DMA | läuft, 0 Fehler in 11 Stunden unter Last (0.13.0) `[BEWIESEN]` |
| Löschen eines 128-KB-Sektors | 0,89 bis 0,90 s, größte Lücke zwischen zwei Watchdog-Tritten 6 µs (Gate G-F) `[BEWIESEN]` |
| Zufallsgenerator | läuft, 0 Fehler im selben Lauf `[BEWIESEN]` |
| Konsole, Tasten | arbeiten `[BEWIESEN]` |
| Hauptschleife | Sensoren, Anzeige, MQTT und Modbus gleichzeitig, Messwerte höchstens 3,6 s auseinander `[BEWIESEN]` |

## Bekannte Grenzen

- **Karteninterrupt:** Der Treiber fragt `SDIOIT` ab und sieht zusätzlich in Abständen nach. Der Interruptweg ist vorbereitet, aber nicht eingeschaltet. Eine eigene Meldeleitung des Chips ist nicht angeschlossen.
- **Löschen des Flash:** Dabei sind Interrupts gesperrt. Konsolenzeichen gehen verloren, und die Millisekundenzeit bleibt zurück.
- **Nur ein Board geprüft.** Ob andere Boards denselben Werksbestand haben, ist `[UNBEKANNT]`.

Der Zufallsgenerator liefert Portnummern, DNS-Kennungen, TCP-Anfangsnummern, die DHCP-Kennung und seit 0.9.0 auch die Zufallswerte der WPA2-Anmeldung. Ist er gestört, bleibt das Netz aus.

## Prüfung

`tests/host/test_sys.c`, aufgerufen von `tests/host/build.sh` mit ASan/UBSan und mit `-O2`. Geprüft werden die portablen Teile einzeln und der Ablauf Konsole → Flash → Netz → Sperre → Neustart gegen simulierten Chip, simuliertes Netz und simulierten Flash. `test_hw.c` prüft die Hardwareschichten gegen ein Registermodell, `gegenprobe_sys.py` die Tests selbst. Wie der STM32 wirklich reagiert, zeigen nur die Läufe am Board.
