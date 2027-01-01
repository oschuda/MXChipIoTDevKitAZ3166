# Speicherbudget

Stand 2027-01-01, Firmware 0.13.0. Zuerst der heutige Stand, dann die Messungen je Version, am Ende die überholten Rechnungen aus der Planung.

## Heutiger Stand (0.13.0)

| Speicher | Belegt | Grenze | Frei |
|---|---|---|---|
| Flash, Abbild `phase2.bin` | 121 812 Byte | 131 072 Byte (Sektoren 0 bis 4) | 9 260 Byte |
| RAM, feste Daten | 53 736 Byte | 131 072 Byte im Linkerskript | 77 336 Byte für den Stapel |
| Stapel, Höchststand | 2 608 Byte | 77 336 Byte | 74 728 Byte |
| Netzpuffer (Heap von lwIP), Höchststand | 2 024 Byte, nach absichtlichen Störungen 2 560 Byte | 8 192 Byte | 5 632 Byte |
| Empfangspuffer, Höchststand | 2 | 8 | 6 |

Abbild und feste Daten nennt `status` in der Zeile `Speicher:`. Die Höchststände stammen vom Board, aus dem Lauf über 11 Stunden unter Last (2026-12-31 bis 2027-01-01), IPv6 aus, ohne Gassensoren `[BEWIESEN]`.

- **Die nächste Grenze im Flash ist Sektor 5** ab `0x08020000`. Dort liegen auf dem Board noch Herstellerdaten. Das Linkerskript verhindert ein größeres Abbild nicht, es bricht erst bei `0x08040000` ab.
- **Der Chip hat 256 KB RAM** (E-062), die Firmware nutzt 128 KB. Die oberen 128 KB sind auf diesem Board ungetestet.
- **Übersetzt wird mit `-Os`**, ausgenommen die Rechenteile `sys_aes.c`, `sys_sha1.c` und `sys_sha256.c`.
- **Externer Flash:** wird nur gelesen (Chip-Firmware ab Werk) und zählt hier nicht mit.

Die Flash-Aufteilung steht in [firmware/sys/README.md](../firmware/sys/README.md).

## Messungen

### M-1: Erster Build des Grundgerüsts (Phase 1, AP 2/AP 4)

- **Datum:** 2026-12-14, Host Raspberry Pi 3B+ (armv7l), `tools/build.sh release`, `-j2`
- **Build-Version:** Grundgerüst ohne WLAN, Audio und Sensoren; IWDG per `EDGE_IWDG_ENABLE=0` aus
- **Flash belegt:** 2800 B von 1048576 B (0,27 %). Davon `.isr_vector` 448 B (112 Einträge)
- **Statisches RAM (.data + .bss):** 40 B von 131072 B (ohne Stack)
- **Stack:** nicht gemessen. Reserve laut Linker-Skript 8 KB (`_stack_reserve`), Watermark-Messung auf dem Board fehlt
- **Reproduzierbarkeit:** zwei Builds aus sauberem `build/`, sha256 identisch für `.elf`, `.bin`, `.hex`, `.map`
- **Aussage:** Die Messung zeigt nur den Grundgerüst-Stand. Sie sagt nichts über WLAN, MQTT oder KWS-Modell. Die Netzwerk- und KWS-Werte oben bleiben Rechnungen.
- **Evidenz:** E-044, E-045, E-046

### M-3: Netzbetrieb mit eigenem Treiber und lwIP (2026-12-16)

Ersetzt die Schätzung „Netzwerkpfad ≈ 47 KB“ (NetX Duo und WICED) oben. Gemessen mit `arm-none-eabi-gcc` 10.3.1, Cortex-M4, `-Os`, `--gc-sections`, als Link mit leeren Bus- und Flashfunktionen. Nur übersetzt, nie auf dem Board gelaufen.

| Teil | Flash |
|---|---|
| lwIP mit MQTT-Client | 40 148 Byte |
| WLAN-Treiber | 6 680 Byte |
| Anbindung (`firmware/net/`) | 2 385 Byte |
| Konfiguration, Speicher, Konsole | 3 586 Byte |
| Automaten und Discovery | 2 579 Byte |
| **Zusammen nach dem Binden**, ohne Startcode | **53 992 Byte** |

| Statisches RAM | Größe |
|---|---|
| Heap von lwIP | 8 215 Byte |
| feste Puffer von lwIP | 5 493 Byte |
| Treiber und Automaten (`edge_net_t`) | 3 968 Byte |
| Anbindung, mit einem Rahmenpuffer | 3 152 Byte |
| Konfiguration und Konsole | 724 Byte |
| **Zusammen nach dem Binden**, ohne Startcode | **22 240 Byte**, 17 % von 128 KB |

- **Heap von lwIP:** 8 192 Byte reserviert, im Host-Test höchstens 2 672 Byte benutzt. Empfangspuffer: höchstens 3 von 8. Ein kleinerer Heap ist möglich, die Reserve bleibt vorerst.
- **Nicht enthalten:** Chip-Firmware (213 732 Byte, liegt im Flash oder kommt von außen, Gate G-B), NVRAM (1 066 Byte), SDIO-Ansteuerung, Stack, übrige Anwendung.
- **Stack:** nicht gemessen.
- **Einordnung `[BEWIESEN]` als Messung:** Der Netzwerkpfad bleibt unter der Grenze von 64 KB aus ADR-01.

### M-4: `phase2.elf` mit Netzbetrieb (2026-12-16)

Vollständiges Abbild mit `EDGE_PHASE2`, `EDGE_NET_ENABLE`, `EDGE_NET_PORT` und `EDGE_IWDG_ENABLE`, `arm-none-eabi-gcc` 10.3.1, `Release`. Nur gebaut, nie auf dem Board gelaufen.

| Größe | Wert |
|---|---|
| `phase2.bin` | 108 996 Byte (Grenze im Linkerskript: 262 144 Byte, `0x08040000`) |
| `.data` (mit den Flash-Routinen im RAM) | 572 Byte |
| `.bss` | 28 092 Byte |
| **Statisches RAM** | **28 664 Byte**, 22 % von 128 KB, dazu 8 KiB Stapelreserve |

- **Außerhalb des Abbilds:** Chipfirmware und NVRAM, 214 798 Byte, ab `0x08040000` vorgesehen (Gate G-B).
- **Stack:** weiterhin nicht gemessen.

### M-5: Firmware 0.5.0 mit Modbus und LEDs (2026-12-29)

Gleiche Einstellungen wie M-4, `arm-none-eabi-gcc` auf dem CM4. Nur gebaut und gemessen, die Zahlen gelten für das Abbild vor dem Boardtest.

| Größe | 0.4.0 | 0.5.0 | Zuwachs |
|---|---|---|---|
| Abbild (`text`) | 114 560 Byte | 127 268 Byte | 12 708 Byte |
| `.bss` samt Stapelreserve | 38 916 Byte | 43 508 Byte | 4 592 Byte |

- Das Abbild bleibt unter 128 KB (131 072 Byte) und belegt damit weiter nur die Sektoren 0 bis 4. Frei sind dort noch rund 3 700 Byte. Die Grenze im Linkerskript liegt bei 262 144 Byte, Sektor 5 ist unbenutzt.
- **RAM-Zuwachs:** zwei weitere Anmeldungen samt Topics und zwei Plätze in der MQTT-Warteschlange (rund 3 KB), Modbus-Verbindungen (rund 600 Byte), mehr lwIP-Verbindungen und Segmente.
- **lwIP-Heap** (8 192 Byte) im Host-Test: höchstens 2 496 Byte bei Volllast mit Wiederverbindungen, höchstens 4 704 Byte bei Dauerlast ohne ausreichendes Sendeguthaben. Empfangspuffer: höchstens 1 von 8 belegt, `PBUF_POOL_SIZE` bleibt deshalb bei 8. Die Werte am Board zeigt `status` in der Zeile `Netzpuffer:`.

### M-6: Firmware 0.5.2 mit Erholung des SDIO-Busses (2026-12-29)

| Größe | 0.5.0 | 0.5.2 |
|---|---|---|
| Abbild (`text`) | 127 268 Byte | 124 596 Byte |
| `.bss` samt Stapelreserve | 43 508 Byte | 43 708 Byte |

- **Das Abbild muss unter 131 072 Byte bleiben:** In Sektor 5 (ab `0x08020000`) liegen auf dem Board noch Herstellerdaten. Das Linkerskript verhindert ein größeres Abbild nicht.
- Mit den bisherigen Einstellungen wäre 0.5.2 auf 132 304 Byte gekommen. Deshalb werden `sys_netapp.c`, `discovery.c` und `edge_config.c` (Texte und Prüfregeln, nichts Zeitkritisches) mit `-Os` übersetzt. Treiber und SDIO-Schicht bleiben bei `-O3`. Frei sind jetzt rund 6 400 Byte.

### M-7: Firmware 0.6.0 mit Fernneustart (2026-12-30)

| Größe | 0.5.3 | 0.6.0 |
|---|---|---|
| `phase2.bin` | 125 608 Byte | 127 544 Byte |
| `.bss` samt Stapelreserve | nicht festgehalten | 43 888 Byte |

Frei bis zur Grenze von 131 072 Byte (Sektor 5) sind rund 3 500 Byte.

### M-8: Firmware 0.7.0 mit Speicheranzeige (2026-12-30)

| Größe | 0.6.0 | 0.7.0 |
|---|---|---|
| `phase2.bin` | 127 544 Byte | 119 148 Byte |
| `.bss` | 43 888 Byte | 43 888 Byte |

Kleiner wurde das Abbild, weil `phase2_main.cpp` und `config_console.c` jetzt mit `-Os` übersetzt werden. Frei bis zur Grenze sind damit rund 11 900 Byte. Den Verbrauch auf dem Board zeigt `status` in der Zeile `Speicher:`: Abbild, feste Daten und Höchststand des Stapels seit dem Start (`sys_mem.c`). Am Board gemessen (2026-12-30): Stapel höchstens 2 072 von 86 616 Byte nach Start, Speichern der Konfiguration und kurzer Last über Modbus und MQTT `[BEWIESEN]`, ein längerer Betrieb kann mehr brauchen.

### M-9: Firmware 0.7.1 mit Diagnose für WLAN-Ausfälle (2026-12-30)

| Größe | 0.7.0 | 0.7.1 |
|---|---|---|
| `phase2.bin` | 119 148 Byte | 121 984 Byte |

Der Zuwachs im RAM (rund 1 300 Byte) ist vor allem der Puffer für das Chipprotokoll. Frei bis zur Grenze sind 9 088 Byte. Reserven: Die meisten Dateien werden mit `-O3` übersetzt, darunter lwIP. Ein Wechsel auf `-Os` ist bewusst zurückgestellt, bis die Messungen zu den WLAN-Ausfällen fertig sind, denn er ändert den zeitlichen Ablauf.

Firmware 0.7.2: `phase2.bin` 122 544 Byte, frei 8 528 Byte.

### M-10: Firmware 0.8.0 und 0.9.0 (2026-12-31)

| Größe | 0.8.0 | 0.9.0 mit eigener WPA2-Anmeldung |
|---|---|---|
| `phase2.bin` | 123 204 Byte | 126 724 Byte |
| frei bis Sektor 5 | 7 868 Byte | 4 348 Byte |

Mit `-O3` für alle neuen Dateien wären es 135 104 Byte, also zu viel. Deshalb werden `wpa2.c` und `bcm_drv.c` mit `-Os` übersetzt. `sys_sha1.c` und `sys_aes.c` nutzen `-O2 -fno-inline-small-functions`, weil sie sonst am Board zu lange rechnen. lwIP bleibt bei `-O3`, dort liegt mit gemessenen 14 680 Byte die nächste Reserve.

### M-11: Firmware 0.10.0 mit eigenem Displaytreiber und lwIP `-Os` (2026-12-31)

| Größe | 0.9.0 | 0.10.0 |
|---|---|---|
| `phase2.bin` | 126 724 Byte | 111 052 Byte |
| frei bis Sektor 5 | 4 348 Byte | 20 020 Byte |
| `.bss` samt Stapelreserve | 45 712 Byte | 45 704 Byte |

Den größten Anteil hat lwIP mit `-Os` (14 684 Byte), der eigene Displaytreiber spart 1 736 Byte. Der Zugriff auf den externen Flash kostet einen kleinen Teil davon wieder. Unter einer Stunde Last sind die Höchststände von Netzpuffer (1 848 von 8 192 Byte) und Stapel (2 544 Byte) gleich geblieben `[BEWIESEN]`. Modbus antwortete im Mittel nach 7,2 ms, vorher nach 7,6 ms.

### M-12: Firmware 0.11.0 mit fernverstellbarer Sendeleistung (2026-12-31)

| Größe | 0.10.0 | 0.11.0 |
|---|---|---|
| `phase2.bin` | 111 052 Byte | 115 964 Byte |
| frei bis Sektor 5 | 20 020 Byte | 15 108 Byte |
| `.bss` samt Stapelreserve | 45 704 Byte | 45 968 Byte |

### M-13: Firmware 0.12.0 mit weiteren Messwerten, Tasten und Displayseiten (2026-12-31)

| Größe | 0.11.0 | 0.12.0 |
|---|---|---|
| `phase2.bin` | 115 968 Byte | 119 732 Byte |
| frei bis Sektor 5 | 15 104 Byte | 11 340 Byte |
| `.bss` samt Stapelreserve | 45 968 Byte | 51 720 Byte |

Der Zuwachs an RAM kommt vor allem von vier weiteren Anmeldungen für Home Assistant und vier weiteren Plätzen in der MQTT-Warteschlange, je rund 0,5 KB. Von den 256 KB des Chips nutzt die Firmware 128 KB.

### M-14: Firmware 0.13.0 mit zuschaltbarem IPv6 (2026-12-31)

| Größe | 0.12.0 | 0.13.0 |
|---|---|---|
| `phase2.bin` | 119 732 Byte | 121 812 Byte |
| frei bis Sektor 5 | 11 340 Byte | 9 260 Byte |
| `.bss` samt Stapelreserve | 51 720 Byte | 53 212 Byte |

IPv6 mit MLD kostet in lwIP rund 15 KB. Mit der bisherigen Übersetzung (`-O3` für die meisten eigenen Dateien) wäre das Abbild mit 134 884 Byte schon ohne Bedienung und Anzeige zu groß gewesen. Deshalb gilt `-Os` jetzt für alles außer `sys_aes.c`, `sys_sha1.c` und `sys_sha256.c`. IGMP hätte in der Messung weitere 1 344 Byte gekostet und ist nicht enthalten.

### M-15: Firmware 0.14.0 mit Statusanzeige (2027-01-01)

| Größe | 0.13.0 | 0.14.0 |
|---|---|---|
| `phase2.bin` | 121 812 | 122 200 |
| frei bis Sektor 5 | 9 260 | 8 872 |
| fester RAM (`.bss`) | 53 212 | 53 216 |

SHA-256 des Abbilds: `3241702583ed1e9c4a65a3064ee730b60876c60fa1a988aa079e3501abe5f86f`. Im Kurztest am Board meldete `status` dieselben 122 200 Byte und einen Stapel-Höchststand von 2 608 Byte, wie bei 0.13.0.

## Überholt: Rechnungen aus der Planung (2026-12-14)

> Diese Rechnungen gingen von ThreadX, NetX Duo, WICED und einer Spracherkennung aus. Nichts davon ist gebaut worden. Sie bleiben nur als Nachweis stehen. Die Abschnitte zu Audio gelten weiter als Ausgangspunkt, falls die Spracherkennung wieder aufgenommen wird ([ADR-04](adr/ADR-04-keyword-spotting.md)).

Stand: 2026-12-14. Werte mit Status. Rechnungen sind `[BEWIESEN]` nur als Rechnung, die Messung auf dem Board fehlt noch.

### Stand 2026-12-14 (damals maßgeblich)

- Hardware: 256 KB SRAM laut RM0402 Rev 7 und CMSIS (E-062). Der Linker nutzt vorerst **128 KB**; die oberen 128 KB sind auf diesem Board ungetestet.
- Die Prozentangaben unten beziehen sich auf 128 KB. Die Netzwerkwerte (~47 KB) sind Schätzungen ohne WICED-Puffer.
- Messung M-2 (Korrekturlauf): Release 3160 B Flash, iwdg-test 3768 B Flash, je 40 B statisches RAM (E-063). Stack ungemessen.
- Sektor 0 (16 KB) ist die Grenze von `tools/flash.sh`. Mit Treibern (Phase 2) wird sie voraussichtlich überschritten (G5).

### SRAM (256 KB)

| Verbraucher | Rechnung | Richtwert | Status |
|---|---|---|---|
| Stack Haupt-/ISR | festzulegen | 8–16 KB | [UNBEKANNT] |
| WLAN-Puffer (EMW3166) | Datenblatt DS0047EN prüfen. Liegt der Puffer im Modul oder im STM32-SRAM? | offen | [UNBEKANNT] |
| MQTT Senden/Empfangen | 2 × 1 KB | 2 KB | [PLAUSIBEL] |
| OLED-Framebuffer 128 × 64, 1 Bit/Pixel | 128 × 64 / 8 | 1 KB | [BEWIESEN] (Rechnung) |
| Audio-Ringpuffer 16 kHz, 16 Bit, 1 s | 16000 × 2 B | 32 KB | [PLAUSIBEL] |
| Audio-Frames 20 ms, Doppelpuffer | 320 × 2 B × 2 | 1,3 KB | [PLAUSIBEL] |
| KWS-Arbeitspuffer | modellabhängig | offen | [UNBEKANNT] |
| Sensor-Historie | Struktur × Anzahl | < 2 KB | [PLAUSIBEL] |
| Diagnose-Ringpuffer | festzulegen | 4 KB | [UNBEKANNT] |

### Flash (1 MB intern)

| Verbraucher | Wert | Status |
|---|---|---|
| Firmware | offen | [UNBEKANNT] |
| Sprachmodell | offen | [UNBEKANNT] |
| Konfiguration | offen | [UNBEKANNT] |
| Externes SPI-Flash (1 MB + 2 MB laut Quelle) | Zuordnung offen, möglicher Ablageort für Sprachmodell und Konfiguration | [PLAUSIBEL] |

### Wichtig: SRAM-Grenze auf 128 KB gesetzt (2026-12-14)

Der Referenz-Linker nutzt 128 KB SRAM ab 0x20000000 (REF-012). Das Firmware-Linker-Skript übernimmt diese Grenze. Die Rechnungen unten sind dagegen zu prüfen:

- Netzwerkpfad ≈ 47 KB entspricht rund **37 %** von 128 KB (zuvor bezogen auf 256 KB: 18 %).
- Verbleibend für Stacks, Audio, KWS, Anwendung und Reserve: ≈ 80 KB, ohne Puffer für Fehlerdiagnose.
- Die Speichermessung (ADR-01, Vorbehalt) ist damit dringlicher. Eine Erweiterung auf 256 KB ist nur nach Prüfung im Referenzhandbuch möglich [UNBEKANNT].
- **Revisionsbedingung:** ADR-01 wird revidiert, wenn die Messung eines der Kriterien in ADR-01 erfüllt (WLAN-Stack > 64 KB ohne Audio/KWS; Summe > 120 KB; Stack-Reserve < 1 KB). Dann gilt der Bare-Metal-Fallback mit reduzierten Puffern.
- **Messung:** `tools/build.sh` gibt jetzt Flash- und RAM-Belegung gegen die 1024-KB/128-KB-Grenze aus (`arm-none-eabi-size -B`). Die `.map`-Datei wird in `build/<typ>/speicher-*.map.txt` gesichert.

### Revision 2026-12-14: Netzwerkpfad und Audio

**Korrektur:** Die Annahme „WLAN-Socket-Offloading entlastet den SRAM“ ist widerlegt. Der WLAN-Treiber (WICED) und der TCP/IP-Stack (NetX Duo) laufen auf dem MCU (REF-003). Der Netzwerkpfad belegt daher SRAM. Die Größe ist noch nicht gemessen.

| Verbraucher | Berechnung | Richtwert | Status |
|---|---|---|---|
| NetX-Duo-Paketpuffer TX (16 Pakete) | 16 × (MTU + sizeof(NX_PACKET)), MTU ≈ 1500 angenommen, NX_PACKET ≈ 100 B angenommen | ≈ 25,6 KB | [PLAUSIBEL] (Annahmen) |
| NetX-Duo-Paketpuffer RX (12 Pakete) | 12 × (MTU + sizeof(NX_PACKET)) | ≈ 19,2 KB | [PLAUSIBEL] (Annahmen) |
| NetX-IP-Stack | fest 2048 B (Quelle REF-003) | 2 KB | [BEWIESEN] |
| ARP-Cache | fest 512 B (Quelle REF-003) | 0,5 KB | [BEWIESEN] |
| Netzwerkpfad gesamt | Summe der obigen Werte | ≈ 47 KB, rund 18 % des SRAM | [PLAUSIBEL] |
| Thread-Stack Hauptanwendung | 4096 B (SampleX, REF-009) | 4 KB | [BEWIESEN] als Quellenaussage |
| MQTT-Client-Stack und Puffer | Werte in `cloud_config.h` nicht gelesen | offen | [UNBEKANNT] |
| WLAN-Treiber (WICED) Laufzeitpuffer | nicht gelesen | offen | [UNBEKANNT] |

**Wichtig:** Die Paketgröße `WICED_LINK_MTU` ist nicht bekannt. Die Rechnung ist eine Annahme und wird durch die erste Speichermessung auf dem Board ersetzt.

**Audio-Pufferstrategie (Rechnungen):**

| Abtastrate | Bytes pro Sekunde (16 Bit mono) | 1 s Ringpuffer | 2 s Ringpuffer |
|---|---|---|---|
| 8 kHz | 16 000 | 16 KB | 32 KB |
| 16 kHz | 32 000 | 32 KB | 64 KB |

**Sliding-Window-Strategie (auf Basis der ELL-Parameter, REF-008):**

Nur Merkmale werden über das Fenster gehalten, nicht das Rohsignal. Die Rohdaten werden blockweise verarbeitet.

| Größe | Rechnung (16 kHz) | Ergebnis | Status |
|---|---|---|---|
| Rohblock (Hop 512 Samples, int16) | 512 × 2 B | 1 KB, Dauer 32 ms | [BEWIESEN] als ELL-Parameter |
| Merkmalsframe (80 Mel-Werte, int8) | 80 × 1 B | 80 B pro Frame | [PLAUSIBEL] |
| Fenster 40 Frames, int8 | 40 × 80 B | 3,2 KB | [PLAUSIBEL] |
| Fenster 40 Frames, float32 (Vergleich) | 40 × 80 × 4 B | 12,8 KB | [PLAUSIBEL] |
| Entscheidungsfenster | 40 × 32 ms | 1,28 s | [BEWIESEN] als ELL-Parameter |

**Bei 8 kHz:** Gleiche Merkmalsgröße, aber doppelte Dauer pro Block (64 ms) und Fenster 2,56 s. Speicher bleibt gleich, die Frequenzauflösung halbiert sich. Im Test vergleichen.

Hinweis: Die Tabelle nimmt ELL-Parameter als Startpunkt. Die Werte für das eigene Modell werden durch Training bestimmt.

Status aller Rechnungen: [PLAUSIBEL] (Auslegung), nicht gemessen.
