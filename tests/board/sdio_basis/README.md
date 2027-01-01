# SDIO-Basistest STM32F412 ↔ BCM43362 (Stufe 3, Schritt 1)

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Erster SDIO-Test im RAM. Heute betreibt der eigene Treiber den WLAN-Chip im Dauerbetrieb ([Evidenzregister](../../../docs/evidenz.md), E-080). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-15. Läuft auf dem AZ3166 **nur im RAM**. Polling ohne DMA und ohne Interrupts. Kein Firmware-Upload, kein Funk, kein WPA2, kein MQTT.

**Ergebnis `[BEWIESEN]`:** Der STM32F412 erreicht den BCM43362 über SDIO, mit 1 und 4 Bit, von 400 kHz bis 8 MHz. 125 von 125 Prüfungen bestanden (dritter Lauf).

## Dateien

| Datei | Zweck |
|---|---|
| `sdio_basis.c` | Testprogramm, ohne Bibliotheken |
| `../common/sdio_*.h` | SDIO-Host, Kernsteuerung und Einsprung, gemeinsam mit `../fw_upload/schritt_a.c`, `schritt_b.c`, `schritt_c.c`, `schritt_d.c` und `schritt_e.c` |
| `../common/ram.ld` | Linkerskript, alles ab `0x20000000` |
| `../common/build.sh` | Bau mit `arm-none-eabi-gcc`, Prüfung auf Flash-Adressen, Prüfsumme. Kein Board-Zugriff |
| `../common/run.sh` | Ablauf auf dem Board über OpenOCD |

**Geprüftes Programm:** 15 056 Byte, gebaut mit arm-none-eabi-gcc 10.3.1.
SHA-256 `9baa6f8cf593ae04d7673209a06c87ea31ee0292010480014bd96872d91f34ad`, Einsprung `0x20000290`.

## Ablauf

`run.sh` greift über ST-LINK/SWD auf das Board zu und braucht **jedes Mal eine ausdrückliche Freigabe**. Während des Tests läuft die normale Firmware nicht.

    sh ../common/build.sh sdio_basis.c <Ordner>
    sudo bash ../common/run.sh <Ordner>/sdio_basis <SHA-256 von sdio_basis.bin> <SHA-256 Basisstand> <Größe Basisstand> [Dienst ...]

1. Prüfsumme des Programms und freie Schnittstelle prüfen. Für die angegebenen systemd-Dienste wird der Zustand vorher und nachher angezeigt. Ihre Namen gehören nicht ins Repo.
2. `reset halt`, 1 MiB Flash lesen. Abbruch, wenn der Basisstand nicht stimmt.
3. `reset halt`, Programm ins RAM laden, starten. Ausgabe über `/dev/ttyACM0`, 115200 Bd.
4. `reset halt`, Flash erneut lesen und byteweise vergleichen.
5. `reset run`: Die normale Firmware startet wieder, auch nach einem Abbruch.

Befehle zum Löschen oder Schreiben des Flash kommen nicht vor.

## Pins

| Signal | Pin |
|---|---|
| CLK / CMD | PC12 / PD2 |
| D0 / D1 / D2 | PC8 / PC9 / PC10 |
| D3 | **PB5** (nicht PC11) |
| Reset des WLAN-Chips | PA9, aktiv low |
| 32-kHz-Takt | PA8, fest low |

- **Quelle:** `MXCHIP/mico-os`, Commit `9b09de78164940ff3876d2053f8e7dd42ca2b8ba`, `board/AZ3166`. Nur gelesen, nichts übernommen. Alternativfunktion AF12 laut den Pindaten von ST.
- **Durch den Test bestätigt:** die sechs SDIO-Leitungen und PA9. Dass PA8 low sein muss, ist nicht geprüft, nur so übernommen.
- Datenblatt und Schaltplan zeigen diese Pins nicht, weil die Leitungen im Modul liegen.

## Takt und Busbreite

- Systemtakt HSI 16 MHz, ohne PLL. SDIO nutzt den Systemtakt (`RCC_DCKCFGR2`, Bit 28).
- SDIO-Takt = 16 MHz / (CLKDIV + 2): 400 kHz für die Erkennung, dann 1, 2, 4 und 8 MHz.
- Mehr als 8 MHz sind mit diesem Teiler bei 16 MHz nicht möglich.

## FIFO-Regel bei 16 MHz

**Das Sende-FIFO in einem Zug füllen.** Bei 8 MHz und 4 Bit verbraucht SDIO ein 32-Bit-Wort in 1 µs, also in 16 CPU-Takten. Eine Statusabfrage nach jedem Wort ist zu langsam.

- Erster Lauf: 16 Byte schreiben mit 4 Bit bei 4 und 8 MHz scheiterte in 50 von 50 Fällen mit `TXUNDERR`.
- Abhilfe: warten, bis das FIFO halb leer ist (8 Worte frei), dann bis zu 8 Worte ohne Zwischenabfrage schreiben. Danach kein Fehler mehr.
- Beim Lesen gilt dasselbe in Gruppen zu 8 Worten.
- Eine Unterbrechung mitten in der Übertragung wäre ein Risiko. Der Test lief mit gesperrten Interrupts.

## Ergebnisse (dritter Lauf)

| Bereich | Ergebnis |
|---|---|
| Erkennung | 16 ms nach dem Reset, OCR `0xA0FFFF00`, zwei Funktionen |
| Kennung `0x18000000` | `0x1591A962`, untere 16 Bit = 43362, 1000-mal gleich |
| CCCR | Version `0x32`, Fähigkeiten `0x02`, High-Speed wird als möglich gemeldet (`0x13` = `0x01`), nicht genutzt |
| CIS | Hersteller `0x02D0`, Produkt `0xA962`, Blockgröße höchstens 64 (F1) und 512 (F2) Byte |
| Register | 600 Schreib-/Lesepaare und 1000 × CMD52 ohne Fehler |
| Chip-RAM | 5 Takte × 2 Busbreiten × 10 Längen (4 bis 1024 Byte) zu je 50 Runden, kein Fehler |
| Durchsatz 8 MHz, 4 Bit, 1024 Byte | schreiben 357 µs (2,9 MB/s), lesen 334 µs (3,1 MB/s) |
| Neustart über PA9 | 50 von 50, rund 19,5 ms bis zur Kennung |
| Neustart über CCCR `0x06` | 20 von 20, 4,6 bis 7,6 ms |

| Fehlerfall | Meldung |
|---|---|
| Funktion 7 (gibt es nicht) | Fehlerbits in der Antwort (R5) |
| CMD17, abgewählte Karte, Chip im Reset | `CTIMEOUT` |
| Funktion 2 nicht bereit, Datenfrist 1 Takt | `DTIMEOUT` |
| Host 1 Bit, Chip 4 Bit | `DCRCFAIL` |
| FIFO nicht geleert | `RXOVERR` |

Nach jedem Fehler war der Chip wieder ansprechbar.

**Läufe:** Lauf 1 mit 122 bestanden und 3 nicht bestanden; Ursache waren zwei Fehler im Testprogramm (FIFO-Regel oben, vorzeitig gelöschte Meldung der Datenfrist). Lauf 2 mit dem korrigierten Programm: Protokoll vor der Auswertung verloren, zählt nicht. Lauf 3 mit demselben Programm: 125 von 125.

**Flash:** In Lauf 1 und 3 vorher und nachher gelesen, 1 MiB byteweise gleich. Die ersten 14 836 Byte entsprechen `5b1c0705…`.

## Abweichungen zum simulierten Chip (`tests/host/chip_sim/chip_sim.c`)

Spalte „Simulator“: Stand vor dem Abgleich. Seitdem bildet der Simulator diese Punkte nach, außer der letzten Zeile.

| Punkt | Simulator | Echter Chip |
|---|---|---|
| Kennung, obere 16 Bit | `0x0001` | `0x1591`. Der Treiber prüft nur die unteren |
| Kerne nach dem Reset | ARM- und RAM-Kern laufen (ARM im Reset nur als Schalter) | beide im Reset, IOCTL 0 |
| ALP-Takt nach Zurücknahme der Anforderung | sofort weg | nach 1 ms noch vorhanden (CSR `0x40`) |
| Register `0x18000508` | 0 | `DCRCFAIL` beim Lesen. Der eigene Treiber nutzt es nicht |
| Interrupt-Status `0x18002020` | 0 | `0x00020000` |
| Registerzugriff ohne 32-Bit-Kennung | Verstoß | liefert für die Kennung den richtigen Wert |
| Funktion 0, Adresse `0x1FFFF` | Fehler | kein Fehler gemeldet |
| Kartensuche (CMD5, CMD3, CMD7), CRC, Busbreite | nicht nachgebildet | getestet |

Keine Abweichung spricht gegen den Treiberablauf.

**Nachtrag:** Kernregister und Chip-RAM wurden hier mit angefordertem ALP-Takt geprüft. Den Fall ohne Anforderung, wie ihn der Treiber nutzt, hat Schritt A belegt: Das Taktbit bleibt stehen, RAM-Zugriffe gehen bis mindestens 500 ms nach der Rücknahme (`../fw_upload/SCHRITT_A.md`).

## Offen

- Einstellungen an der Firmware, Funk und Join. Firmware-Upload, Start des ARM-Kerns und der Treiber mit drei Leseabfragen sind in Schritt B, C und D bestanden (`../fw_upload/SCHRITT_B.md`, `SCHRITT_C.md`, `SCHRITT_D.md`)
- Funktion 2 im Betrieb, Interrupts (SDIO-DAT1 oder PC0)
- DMA
- Funk, WPA2-Join
- Takte über 8 MHz (brauchen PLL oder Bypass)
- Pegel im Reset: In Lauf 1 lagen alle Leitungen trotz Pull-up auf low, in Lauf 3 auf high. Ursache `[UNBEKANNT]`
