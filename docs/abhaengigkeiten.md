# Externe Abhängigkeiten

**Stand:** 2027-01-02, Firmware 0.14.0 (`phase2.bin`, 122 200 Byte, SHA-256 `32417025…`).

Was steckt in der Firmware, was braucht sie im Betrieb, womit wird gebaut und getestet? Der eigene Code steht unter MIT ([LICENSE](../LICENSE)). Jede externe Komponente bekommt hier einen Eintrag, ohne geprüfte Lizenz wird keine eingesetzt ([ADR-08](adr/ADR-08-lizenzpruefung.md)).

Marken: `[BEWIESEN]` (Datei, Kopf oder Messung geprüft), `[PLAUSIBEL]`, `[UNBEKANNT]`.

| Wofür | Quelle |
|---|---|
| Lizenztexte für die Weitergabe | [THIRD-PARTY-NOTICES](../THIRD-PARTY-NOTICES) |
| Maschinenlesbare Stücklisten (CycloneDX 1.5) | [sbom/](compliance/dependency-independence/sbom/README.md) |
| Liste für den Dependency Graph von GitHub | [github-dependency-graph.json](compliance/dependency-independence/sbom/github-dependency-graph.json) |
| Einzelnachweis der Laufzeitteile | [laufzeit-lizenzen.md](compliance/laufzeit-lizenzen.md) |
| Firmware des WLAN-Chips | [chip-firmware-extern.md](compliance/chip-firmware-extern.md) |

## 1. Fremde Teile im Abbild

Größen aus der Linker-Map von 0.14.0 `[BEWIESEN]`, bei allen fremden Teilen gleich wie in 0.13.0. Texte, die der Linker über Dateigrenzen zusammenlegt (12 327 Byte, eigene und fremde gemischt), sind keiner Komponente zugeordnet.

| Komponente | Version, Herkunft | Lizenz | Flash in Byte | Ort |
|---|---|---|---|---|
| lwIP (IPv4, IPv6, TCP, UDP, DHCP, DNS, MQTT-Client) | 2.2.1, Commit `77dcd25a…` | BSD-3-Clause | 45 386 | `firmware/third_party/lwip/` |
| HTS221-Treiber (ST) | V1.1, aus `microsoft/devkit-sdk`, Commit `a0267663…` | BSD-3-Clause | 666 | `firmware/third_party/st-mems/` |
| LSM6DSL-Treiber (ST) | Version `[UNBEKANNT]`, gleiche Quelle | BSD-3-Clause | 400 | `firmware/third_party/st-mems/` |
| LIS2MDL-Treiber (ST) | `STMicroelectronics/lis2mdl-pid`, Commit nicht vermerkt | BSD-3-Clause | 228 | `firmware/third_party/st-mems/` |
| newlib (11 Objekte aus `libc_nano.a`) | 4.5.0.20241231 | BSD-artig, je Objekt geprüft | 2 529 | Werkzeugkette, nicht im Repository |
| GCC-Startobjekte `crtbegin.o`, `crti.o`, `crtn.o` | GCC 14.2.1 | GPL-3.0-or-later mit GCC Runtime Library Exception 3.1 | 168 | Werkzeugkette, nicht im Repository |

- **Eigene Änderungen an lwIP:** vier Fehlerkorrekturen, drei im MQTT-Client und eine im IPv6-Teil. Einzeln beschrieben in [lwip/NOTICE.md](../firmware/third_party/lwip/NOTICE.md).
- **Eigene Änderung am HTS221-Treiber:** ein Prüfschalter ist abgeschaltet, siehe [st-mems/NOTICE.md](../firmware/third_party/st-mems/NOTICE.md).
- **Am Board im Einsatz:** alle Teile der Tabelle. Umfang der Prüfungen: [README](../README.md#status).
- **Nicht im Abbild:** STM32-HAL, CMSIS, ein Betriebssystem, TLS, Cloud-Bibliotheken, vorübersetzte Bibliotheken von Herstellern.

**Selbst geschrieben statt übernommen:** WLAN-Treiber und WPA2-Anmeldung, Modbus-TCP-Server, Displaytreiber samt Schrift (seit 0.10.0, vorher `afiskon/stm32-ssd1306`, MIT), Luftdrucktreiber LPS22HB, Treiber für beide Gassensoren, Registerschicht des Prozessors.

## 2. Im Betrieb nötig, nicht beigelegt

| Teil | Herkunft | Lizenz | Nötig |
|---|---|---|---|
| WLAN-Chip-Firmware 5.90.230.10 (Weg A) | externer Flash des eigenen Boards, Werksbestand | kein Lizenztext vorhanden `[UNBEKANNT]` | eine von beiden |
| WLAN-Chip-Firmware 5.90.230.24 (Weg B) | `libwiced_drivers.a` aus Mbed OS 6.17.0, lädt der Anwender selbst | Permissive Binary License 1.0 für die Bibliothek. Ob sie die Entnahme deckt, ist `[UNBEKANNT]` | eine von beiden |
| Kalibrierdaten des WLAN-Chips | interner Flash des eigenen Boards | `[UNBEKANNT]` | ja |
| WLAN mit WPA2 und AES | Router des Anwenders | – | ja |
| MQTT-Broker (3.1.1, ohne TLS) | Anwender | – | nur für MQTT |
| DHCP- und DNS-Dienst | Router des Anwenders | – | nur ohne feste Adressen |

Eine dritte, ältere Chip-Firmware (5.90.230.38) wird nicht mitgeliefert und nicht angeboten. Liegt sie aus einer früheren Einrichtung schon auf dem Board, nimmt die Firmware sie noch an (ADR-08, E3).

## 3. Bauwerkzeuge

Baurechner mit Ubuntu 25.04, Versionen am Paket abgefragt am 2027-01-01 `[BEWIESEN]`. Bis auf die Laufzeitteile aus Abschnitt 1 gelangt nichts davon in das Abbild.

| Werkzeug | Paketversion | Lizenz |
|---|---|---|
| gcc-arm-none-eabi | 15:14.2.rel1-1 | GPL-3.0-or-later `[PLAUSIBEL]`, das Lizenzblatt des Pakets deckt nur die Paketierung |
| binutils-arm-none-eabi | 2.42-1ubuntu1+23 | GPL-3.0-or-later, laut Lizenzblatt |
| libnewlib-arm-none-eabi | 4.5.0.20241231-1 | Sammlung mehrerer Lizenzen, benutzte Objekte einzeln geprüft |
| cmake | 3.31.6-1ubuntu1 | BSD-3-Clause, mit Teilen unter anderen Lizenzen, laut Lizenzblatt |
| ninja-build | 1.12.1-1 | Apache-2.0, laut Lizenzblatt |
| python3 (Hilfsskripte, nur Standardbibliothek) | 3.13.3-1 | PSF-2.0 (aus Kenntnis) `[PLAUSIBEL]` |
| openocd (nur für Zugriffe über den ST-LINK) | 0.12.0-3build2 | GPL-2.0-or-later, laut Lizenzblatt |

`stlink-tools` und `dfu-util` werden nicht benutzt und sind nicht installiert. Frühere Abbilder entstanden unter Ubuntu 22.04 mit GCC 10.3.1 und newlib 3.3.0, siehe [laufzeit-lizenzen.md](compliance/laufzeit-lizenzen.md).

## 4. Testwerkzeuge

Nur auf dem Testrechner, nie im Abbild.

| Werkzeug | Paketversion | Lizenz | Wofür |
|---|---|---|---|
| gcc, g++ mit ASan und UBSan | 4:14.2.0-1ubuntu1 | GPL-3.0-or-later (aus Kenntnis) `[PLAUSIBEL]` | Host-Tests |
| Mosquitto | 2.0.21-1 | EPL-2.0 oder EDL-1.0, laut Lizenzblatt | Testbroker |
| hostapd | 2:2.10-24ubuntu0.1 | BSD-3-Clause, laut Lizenzblatt | Gegenstelle für die WPA2-Anmeldung |
| python3-cryptography | 43.0.0-1ubuntu1 | Apache-2.0, laut Lizenzblatt | Vergleich der eigenen Kryptografie (`test_wpa_crypto.py`) |
| Apache NuttX (`bcm43xxx`) | Commit `baa50994…`, 23 Dateien mit SHA-256 in `tests/host/nuttx_ref/nuttx.sha256` | Apache-2.0 | Differenztest des WLAN-Treibers, Dateien nicht im Repository |

## 5. Nur gelesen, kein Code übernommen

Nachweis für den WLAN-Treiber: [bcm43362-clean-room.md](compliance/bcm43362-clean-room.md).

| Quelle | Wofür | Lizenz |
|---|---|---|
| Apache NuttX, `bcm43xxx` | WLAN-Treiber | Apache-2.0 (Dateikopf) `[BEWIESEN]` |
| Linux `brcmfmac` | WLAN-Treiber. Textvergleich mit `v6.6`, früher gelesene Fassung `[UNBEKANNT]` | ISC (Dateikopf) `[BEWIESEN]` für `v6.6` |
| Infineon `wifi-host-driver`, Commit `bd99da7b…` | WLAN-Treiber | gemischt: Apache-2.0 in den Quelldateien, Permissive Binary License 1.0 für Ressourcen, Infineon-EULA im Wurzelverzeichnis. Geltung `[UNBEKANNT]` |
| `zephyrproject-rtos/zephyr`, Board-Dateien AZ3166 | Pins, Takt | Apache-2.0 (GitHub-Metadaten) |
| `microsoft/devkit-sdk` | Sensoren, Vergleich | MIT, mit Fremdteilen |
| [`eclipse-threadx/iot-devkit`](https://github.com/eclipse-threadx/iot-devkit), [`eclipse-threadx/threadx`](https://github.com/eclipse-threadx/threadx), [`eclipse-threadx/netxduo`](https://github.com/eclipse-threadx/netxduo), [`eclipse-threadx/samplex`](https://github.com/eclipse-threadx/samplex) | Aufbau, Alternativen für ADR-01 und ADR-03 | MIT (bei `iot-devkit` nur GitHub-Metadaten) |
| `microsoft/ELL` | Spracherkennung (ADR-04, nicht umgesetzt) | MIT |
| STM32-HAL | Reihenfolge von Registerzugriffen | BSD-3-Clause-artig `[PLAUSIBEL]`, nicht je Datei geprüft |

## 6. Geprüft und abgelehnt

| Komponente | Grund |
|---|---|
| WICED SDK, `libwiced_sdk_bin.a`, WLAN-Firmware `43362A2_bin.c` (5.90.230.38) aus `eclipse-threadx/iot-devkit` | keine Lizenz dabei |
| LPS22HB-Treiber von MXCHIP (Apache-2.0) und ST (`lps22hb-pid`, BSD-3-Clause) | der eine hängt am MXCHIP-SDK, statt des anderen gibt es eine eigene Fassung |
| OLED-Treiber von MXCHIP (Apache-2.0) | unvollständig, die Quelldatei fehlt |
| Arduino-Klassen aus `microsoft/devkit-sdk` | brauchen die Arduino-Laufzeit |
| NetX Duo (MIT) | lwIP gewählt ([ADR-03](adr/ADR-03-mqtt-client.md)) |

Die Anforderungen an Sprachdaten für die zurückgestellte Spracherkennung stehen in [ADR-04](adr/ADR-04-keyword-spotting.md). Im Projekt liegen keine Sprachdaten.

## 7. Regeln

- Lizenz vor dem Einsatz prüfen und hier eintragen.
- Version festhalten: Paketversion, Commit oder Prüfsumme.
- Keine Abhängigkeit von Azure oder einer anderen Cloud.
- Fremde Binärdateien kommen nicht ins Repository.
- **Bei jeder neuen Firmwareversion** Größen, Versionen und Stand mit der SBOM und der Liste für GitHub abgleichen.
- **Der Dependency Graph ersetzt keine Prüfung auf Sicherheitslücken.** Warnungen gibt es dort nur für bestimmte Paketsysteme. Meldungen zu lwIP und newlib von Hand verfolgen.
