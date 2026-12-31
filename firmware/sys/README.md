# firmware/sys/

Die Bausteine, mit denen der Netzbetrieb in `phase2.elf` läuft. Stand: 2026-12-16.

**Nichts davon ist auf dem Board gelaufen.** Die Logik ist auf dem Host geprüft, die Hardwareschichten nur gegen ein Registermodell. Jede Aussage über das Verhalten auf dem Board ist offen (`[UNBEKANNT]`).

## Bauen

```
cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=<Repo>/cmake/arm-none-eabi.cmake -DCMAKE_BUILD_TYPE=Release \
      -DEDGE_PHASE2=ON -DEDGE_NET_ENABLE=ON -DEDGE_NET_PORT=ON -DEDGE_IWDG_ENABLE=ON -S firmware -B build/port
cmake --build build/port
```

`EDGE_NET_PORT` steht auf OFF. Ohne den Schalter bleiben alle bisherigen Abbilder bytegleich.

| Abbild mit allen vier Schaltern, Toolchain 10.3.1 | Wert |
|---|---|
| `phase2.bin` | 108 996 Byte, SHA-256 `76c63bae9165fd9625298c3fce5fd8fa77c26949096c046485883d9ff219db73` |
| Reproduzierbarkeit | zweimal in verschiedenen Ordnern gebaut, gleiche Prüfsumme |
| Statisches RAM | 28 664 Byte (`.data` 572, `.bss` 28 092), dazu 8 KiB Stapelreserve |
| Verbotene Libc-Symbole | keine (`check_phase2_symbols.sh`) |

## Teile

| Portabel, auf dem Host geprüft | Hardwareschicht (`platform/stm32f412rg/`), nur gegen ein Modell | Aufgabe |
|---|---|---|
| `sys_sdio` | `sys_sdio_stm32.c` | `bcm_bus_t` für den WLAN-Treiber: CMD52, CMD53 mit DMA2 Stream 3 Kanal 4, Zwischenpuffer 2048 Byte, Kartensuche in Schritten mit Frist |
| `sys_flash` | `sys_flash_stm32.c` | `cfg_flash_t` für Sektor 10 und 11. Löschen und Programmieren aus dem RAM, Watchdog-Budget (G-F) |
| `sys_ring` | `sys_uart_rx.c` | Konsolenempfang: USART6 RX (PA12), Interrupt, Ringpuffer 256 Byte |
| `sys_rng` | `sys_rng_stm32.c` | Zufallsgenerator mit Selbsttest, bleibt nach einem Fehler gesperrt |
| `sys_lock_view` | `sys_led.c` | Anzeige der Sperre `BCM_ST_LOCKED` |
| `sys_blob`, `sys_sha256` | (liest direkt aus dem Flash) | Firmware und NVRAM des WLAN-Chips prüfen |
| `sys_netapp` | Verdrahtung in `app/phase2/phase2_main.cpp` | Konsole, Konfiguration, Netz, Messwerte |

## Verhalten

- **Fail-closed:** Das Netz startet nur mit gültiger Konfiguration, geprüfter Chipfirmware und laufender Zufallsquelle. Sonst bleibt der Chip stromlos. `country` hat keine Vorgabe, die Sendeleistung kürzt der Treiber auf 13,5 dBm (EU) oder 10 dBm.
- **Konsole** (115200 Bd, ohne Echo): Befehle wie in `app/config/config_console.h`, neu `status`. Ausgaben nennen nie Netzname, Kennwort, Broker oder Benutzer.
- **Speichern:** Vor dem Schreiben wird das Netz beendet, danach neu gestartet, auch wenn das Schreiben scheitert.
- **Sperre:** Die Benutzer-LED (PC13) blitzt je 2 s zweimal (Start mehrfach gescheitert) oder dreimal (zu viele Ausfälle). Die Konsole meldet den Wechsel einmal, das OLED zeigt `WLAN GESPERRT`. Freigabe nur mit `entsperren`.
- **Messwerte:** Nach jedem Messrahmen geht `{"t":…,"h":…}` an das Zustandsthema.
- **Abbruch der Sensorik** (`ABBRUCH E…`): Das Netz wird geordnet beendet und der WLAN-Chip ausgeschaltet: `offline` an den Broker, MQTT schließen, vom WLAN abmelden, dann PA9 aus. Spätestens nach 3 s geht der Strom in jedem Fall aus. War die Verbindung noch nicht aufgebaut, geht er sofort aus. Erst danach wird I2C1 stillgelegt. Das Netz startet bis zum Neustart nicht wieder, auch nicht durch `speichern`. Die Konsole bleibt bedienbar. Ein `DOWN`-Befehl an die Firmware wird nicht geschickt: Abgeschaltet wird über den Reset-Pin.

## Flash-Aufteilung

| Adresse | Sektoren | Inhalt |
|---|---|---|
| `0x08000000` | 0 bis 5 | Abbild. Das Linkerskript bricht ab, wenn es `0x08040000` erreicht |
| `0x08040000` | 6, 7 | Firmware und NVRAM des WLAN-Chips, Kopf `WBLB` (`sys_blob.h`) |
| `0x080942AA` | 8 | Kalibrierdaten ab Werk (auf unserem Board). Nur gelesen, gesucht in den Sektoren 5 bis 9, wenn der Chip-Bereich keine enthält |
| `0x080C0000` | 10, 11 | Konfiguration, zwei Kopien (ADR-07) |
| `0x90002000` | externer Flash | Chip-Firmware 5.90.230.10 ab Werk (auf unserem Board). Nur gelesen, und nur wenn der Chip-Bereich leer ist oder keinen Kopf `WBLB` hat (`sys_blob_select`, `sys_qspi_stm32.c`) |

Die Chip-Firmware ist nie Teil des Abbilds. Fehlt sie im Chip-Bereich **und** im externen Flash, meldet `status` „Chipfirmware: nicht verwendbar“ und das Netz bleibt aus. Dann hilft nur, eine zugelassene Fassung in den Chip-Bereich aufzuspielen.

Bleibt der Funk nach dem Aufspielen über eine fremde Firmware aus, das Board einmal vom Strom trennen: Ein Reset setzt den externen Flash nicht zurück. `[PLAUSIBEL]`

## Offen bis zu einem Board-Lauf

- **SDIO mit DMA:** nie gelaufen. Die Testprogramme liefen nur mit Polling.
- **Karteninterrupt:** Der Treiber fragt `SDIOIT` ab und sieht zusätzlich alle 100 ms nach. Der Interruptweg ist vorbereitet, aber nicht eingeschaltet. **Eine Out-of-Band-Leitung ist nicht angeschlossen:** Welcher Pin das wäre, ist nicht belegt.
- **Flash:** Löschzeit eines 128-KB-Sektors und damit Gate G-F. `status` zeigt nach dem ersten Speichern die gemessenen Zeiten. Während des Löschens sind Interrupts gesperrt: Konsolenzeichen gehen verloren, die Millisekundenzeit bleibt zurück.
- **Zufallsgenerator:** ob die PLL für die 48 MHz einrastet und Werte kommen.
- **Prüfsumme über die Chipfirmware:** Dauer bei 16 MHz. Der Watchdog wird dabei je 4 KiB getreten.
- **Konsole, LED:** Empfang und Polarität der LED.
- **Hauptschleife:** ob Sensorik, Anzeige und Netz zusammen ihre Zeiten halten.

WPA2-Zufallswerte erzeugt nicht dieser Generator, sondern die Firmware des Chips; woher sie ihren Zufall nimmt, ist `[UNBEKANNT]`. Der Generator hier liefert Portnummern, DNS-Kennungen, TCP-Anfangsnummern und die DHCP-Kennung.

## Prüfung

`tests/host/test_sys.c`, aufgerufen von `tests/host/build.sh` mit ASan/UBSan und mit `-O2`. Geprüft werden die portablen Teile einzeln und der Ablauf Konsole → Flash → Netz → Sperre → Neustart gegen simulierten Chip, simuliertes Netz und simulierten Flash. `test_hw.c` prüft die Hardwareschichten gegen ein Registermodell, `gegenprobe_sys.py` die Tests selbst. Wie der STM32 wirklich reagiert, prüft keiner davon.
