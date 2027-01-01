# ADR-06: Flashweg

**Status:** umgesetzt · **Stand:** 2026-12-14

## Aktueller Stand (2027-01-01, maßgeblich)

- **Für Anwender:** `phase2.bin` auf das USB-Laufwerk `AZ3166` kopieren, danach das Board stromlos machen. Am Board erprobt. MXFlash nutzt denselben Weg.
- **Für Entwickler:** Skripte über SWD in `tools/` (`flash-phase2.sh` für das Abbild, `write-config-sector10.sh`, `restore-*.sh`). Jeder Einsatz braucht eine ausdrückliche Freigabe.
- **Option A gilt:** Das Abbild beginnt bei `0x08000000`, die Herstellerfirmware ist ersetzt. Ein vollständiger Rückweg zu ihr ist nicht erprobt `[UNBEKANNT]`.
- **Flash-Aufteilung:** [firmware/sys/README.md](../../firmware/sys/README.md).

## Stand vom 2026-12-14 (überholt, soweit oben anders)

Spätere Abschnitte sind der Verlauf und bleiben als Protokoll stehen. Wo sie abweichen, galt damals dieser Block.

- **Entscheidung:** Option A, eigener Start ab `0x08000000`.
- **RDP:** Level 0 (E-052). Die frühere Aussage „Level 1“ war falsch. Die Bitlage ist am RM0402 Rev 7 bestätigt.
- **Schreiben:** `sudo EDGE_FLASH_EXECUTE=1 tools/flash.sh <bin> <sha256>`, nur Sektor 0 (bis 16 KB), mit Pflicht-Hash, Vektorprüfung und Holder-Check (ttyACM und ST-LINK-USB).
- **Wiederherstellung:** `tools/restore-backup.sh` (nur Sektor 0) oder `--full`. Beide sind **nicht am Board erprobt**.
- **Backup:** nur auf der SD-Karte des Pi. Eine zweite Kopie außerhalb von Git und eingeschränkte Rechte stehen aus.
- **Debug-Zugriff:** `init` schreibt DBGMCU-Bits (E-061). Für Abnahmen danach Kaltstart.
- **Ungeprüft:** LSI-Toleranz (DS11139), Errata ES0305, externer SPI-Flash (nicht gesichert).
- Das Skript gehört `<host-user>` und läuft als root; OpenOCD braucht root, weil `<host-user>` keinen USB-Zugriff über udev hat [PLAUSIBEL] (G2, offen).

## Kontext

Das AZ3166 ist per USB am Pi angeschlossen (Nutzerangabe). Der Pi zeigt einen **ST-LINK/V2.1** (`0483:374b`) und `/dev/ttyACM0` (E-007). Ob dies der Onboard-ST-Link des AZ3166 ist, ist [PLAUSIBEL]. USB-DFU ist nicht geprüft.

## Optionen

1. ST-Link über OpenOCD oder `st-flash` vom Pi
2. USB-DFU mit `dfu-util` vom Pi
3. Flashen von einem Windows-Rechner

## Vorläufige Empfehlung

**Option 1 (ST-Link über OpenOCD, Fallback `st-flash`) wird zuerst geprüft.** Begründung: Der Pi erkennt einen ST-LINK/V2.1 (E-007). OpenOCD 0.11.0 und stlink-tools 1.7.0 sind verfügbar (E-009). Option 2 (`dfu-util`) ist Fallback, falls der ST-Link nicht zum AZ3166 gehört.

Keine Flash- oder Debug-Befehle, bevor die Belegung von `/dev/ttyACM0` durch `<dienst-A>` geklärt und freigegeben ist (Nutzerentscheidung).

### Ergänzung 2026-12-14: Flash-Adresse und Konfiguration

- **Flash-Startadresse:** 0x08000000. Der Referenz-Linker legt das Vektorfeld dort ab, ohne Bootloader-Versatz (REF-012). Das ist [BEWIESEN] als Quellenaussage. Ob das MXChip-System beim Auslieferungszustand einen eigenen Bootloader mitbringt, ist nicht geprüft. Dazu hilft nur ein Lesezugriff auf den Flash des Boards. Das wäre ein Hardwareschritt, dafür ist die Freigabe nötig.
- **Konfiguration:** Zephyr startet OpenOCD für dieses Board über die allgemeine Board-Datei (`boards/common/openocd.board.cmake`). Der J-Link-Runner ist mit `STM32F412ZG` angegeben. Die Gerätevariante im Zephyr-Board-Eintrag stimmt damit nicht mit `STM32F412RG` überein. Der Runner ist deshalb nicht übernehmbar. [PLAUSIBEL]
- **OpenOCD-Konfiguration, geprüft gegen Tag v0.11.0** (Quelle: `openocd-org/openocd`, Ubuntu-Paketversion 0.11.0-1):
  - `tcl/interface/stlink.cfg`: Treiber `hla` mit `hla_layout stlink`. VID/PID-Liste enthält `0x0483 0x374b` (= unser ST-LINK/V2.1, E-007). [BEWIESEN] als Quellenaussage.
  - `tcl/target/stm32f4x.cfg`: CPU `cortex_m`, Flash-Bank `stm32f2x` bei 0x08000000, OTP bei 0x1FFF7800, Work-Area 0x20000000 mit 32 KB (`WORKAREASIZE` 0x8000). [BEWIESEN] als Quellenaussage.
  - Der Master-Stand der Datei weicht ab (Treiber `st-link`). Deshalb gilt **v0.11.0** als Referenz.
  - Die Work-Area liegt im SRAM ab 0x20000000. Sie wird nur bei Flash-Operationen genutzt, nicht beim Lesen. Das ist für den lesenden Test unkritisch.
- **Lesender Test (Schritt 2):** `tools/probe-readonly.sh` führt `init`, `mdw 0x08000000 2` (Stack-Startwert und Reset-Vektor), `mdw 0x1FFFC000 1` (Option Bytes, RDP-Stufe) und `shutdown` aus. Keine Schreib-, Lösch- oder Reset-Befehle. Der Test wird nur nach Freigabe ausgeführt.

### Ergänzung 2026-12-14: Befund am Board (E-049, E-050, E-051)

Der lesende Test und der Flash-Dump sind ausgeführt (nur `init`, `mdw`, `options_read`, `read_bank`, `shutdown`, keine Schreib-, Lösch- oder Resetbefehle). Ergebnisse:

- **Flash nicht leer.** Ein Backup des vollständigen Flash liegt auf dem Pi unter `/home/<host-user>/edgenode/backup/flash-0x08000000-1M.bin` (1 048 576 B, SHA-256 `495b6cf96140ca1e2c033a4b0e159ff9737612dcaa71b54b765d8c8d0caeeb8f`). Die Datei liegt nicht im Repository.
- **Herstellerfirmware im Flash.** Strings: `MXCHIP>`, `BOOTUPDATE`, `FWUPDATE`, `DRIVERUPDATE`, `BootLoaderImage.bin`, `ApplicationImage.bin`, `DriverImage.bin`, `MiCOKit-3166`. Der Reset-Vektor bei 0x08000004 zeigt auf 0x08000034 und gehört zum Bootloader [PLAUSIBEL]. Die Anwendung belegt etwa 0x08010000 bis 0x080F0000, letztes belegtes Byte `0xFA3B3`.
- **RF-Treiber-Image im Flash.** Lizenz ungeklärt (REF-004). Es ist nicht extrahiert und nicht Teil des Builds. ADR-08 bleibt maßgeblich.
- **RDP-Befund offen.** *(Überholt: Level 0, siehe „Aktueller Stand“.)* `0x1FFFC000` liest `5510aaef`. Das RDP-Byte `0xEF` ist nach RM0402 Level 1 (nur `0xAA` = Level 0 und `0xCC` = Level 2). Das Komplement `0x10` passt. Trotzdem war der Flash-Lesezugriff erfolgreich, was bei Level 1 nicht zu erwarten wäre. Der Widerspruch ist nicht erklärt.
  - Quelle für die Stufenzuordnung: RM0402-Tabelle „Description Of The Option Bytes“, Spiegel auf manualslib (nicht st.com; vor Verwendung am Original prüfen).
  - Nach derselben Quelle führt der Wechsel von Level 1 auf Level 0 zu einer vollständigen Löschung des Flash. Das Backup ist dann die einzige Kopie der Herstellerfirmware auf dem Board.
  - `user_options 0xEC` von `stm32f2x options_read 0` ist nicht decodiert.

**Offene Entscheidung: Bootloader.** *(Überholt: A gewählt.)* Zwei Wege, nicht gewählt:

| | A: Eigener Start ab 0x08000000 | B: Vendor-Bootloader behalten, Anwendung ab Offset |
|---|---|---|
| Vorgehen | Vollständiges Überschreiben des Flash (Bootloader und Vendor-App gehen verloren) | Linker-Skript verlagert die Anwendung hinter den Bootloader, Anfangsadresse vermutlich 0x08010000 |
| Vorteil | Einfach, eigene Speicherkarte wie im Referenz-Linker | Vendor-Start und USB-Update bleiben erhalten. Rückweg über den Bootloader möglich |
| Nachteil | Rückweg nur über ST-LINK und das Backup. Ohne Recovery bleibt das Board unbrauchbar, wenn der ST-LINK ausfällt | Unbekannt, wie der Bootloader eine Anwendung startet (Header, Prüfsumme, Sprungadresse). Ohne diese Kenntnis ist B nicht umsetzbar |
| Nötig vorher | Recovery-Test mit dem Backup (`flash write_image` in einen Probebereich ist nur nach Freigabe möglich) | Analyse des Bootloader-Codes, Sprungadresse und Header-Format |
| Risiko | Hoch, wenn RDP wirklich Level 1 ist (Löschung bei Wechsel auf Level 0) | Mittel, falls der Sprung nicht stimmt. Das Board startet dann nicht mehr, das Backup stellt es wieder her |

**Nächster lesender Schritt (nur mit Freigabe):**
- `mdw 0x40023C14 1` für `FLASH_OPTCR` [PLAUSIBEL, Offset aus RM0402 zu prüfen]. Damit ist klar, ob das Option-Byte-Register den RDP-Wert zeigt, den `0x1FFFC000` meldet.
- Analyse der Bootloader-Region (`0x08000000` bis ca. `0x08010000`) aus dem Backup, offline auf dem Pi, ohne Board-Zugriff. Ziel: Sprungadresse der Anwendung und Header-Format finden.

**Konsequenz für `tools/flash.sh`:** bleibt gesperrt. Ein Schreibbefehl ist erst nach Entscheidung A oder B und nach Klärung des RDP-Widerspruchs möglich.

### Ergänzung 2026-12-14: Ergebnis der Schritte 1 und 2 (E-052, E-053)

**Korrektur zum RDP-Befund (E-049):** `FLASH_OPTCR` (`0x40023C14`) liest `0x0FFFAAED`. Nach der Feldlage des STM32F412 (stm32-rs-Tabelle, RM0402-Mirror) liegt das RDP-Feld in Bits 15:8. Dort steht `0xAA`, also **RDP-Level 0**. nWRP (Bits 27:16) = `0xFFF`, kein Schreibschutz. Der Widerspruch „Level 1, aber Lesezugriff erfolgreich“ entfällt, weil das Byte falsch zugeordnet war. Die Zuordnung Bits 15:8 ist [PLAUSIBEL]; der Reset-Wert für F412 ist nicht bestätigt. Quelle für die Feldlage: [stm32-rs FLASH_OPTCR für STM32F412](https://stm32-rs.github.io/stm32-rs/stm32f/stm32f4/FLASH_0x40023C00_OPTCR_0x0014.html) und das RM0402-Spiegelhandbuch auf [manualslib](https://www.manualslib.com/manual/2660726/St-Stm32f412.html?page=78).

Folge für die Entscheidung: Bei Level 0 gibt es keine Massenlöschung beim Wechsel auf Level 0. Das Backup ist kein Notnagel mehr, sondern ein Wiederherstellungspunkt. Das Risiko aus E-049 ist damit deutlich kleiner. Der Schreibschutz ist nicht aktiv, und die Optionsbytes sind über OPTLOCK gesperrt.

**Offline-Analyse Bootloader (E-053):**
- Bootloader-Code mit Vektortabelle bei `0x08000000`, Reset `0x08000034`. Herstellerstrings liegen bei `0x08005342` bis `0x080055A9`.
- Bei `0x08010000` liegt **keine** Vektortabelle. Die Annahme „Anwendung ab 0x08010000 im Standardformat“ ist damit nicht belegt.
- Vektortabellen-Kandidaten: `0x0803B100` (SP `0x200018F8`, Reset `0x0803AEB5`) und `0x0803FD00` (SP `0x2000F5B0`, Reset `0x0803FCD5`). Bei `0x0803B100` liegt der Reset-Vektor vor der Tabelle, also ist die Zuordnung unklar. Ob einer davon die Anwendung ist, bleibt offen.
- Das Sprung- und Header-Format der Anwendung ist nicht gefunden.

**Konsequenz:** Option B (Bootloader behalten) ist ohne Kenntnis von Sprungadresse und Header nicht umsetzbar. Option A (vollständig überschreiben) bleibt möglich, mit dem Backup als Wiederherstellungspunkt. Das Backup muss vor jedem Schreibvorgang verifiziert werden (`flash write_image` in den Probebereich ist ein separater Schritt mit Freigabe). `tools/flash.sh` bleibt gesperrt, bis die Entscheidung A/B getroffen ist.

### Entscheidung 2026-12-14: Option A (eigener Start ab 0x08000000)

- **Gewählt:** Option A. Die Firmware startet ab `0x08000000`. Der Hersteller-Bootloader wird nicht weiterverwendet und nicht zurückentwickelt.
- **Backup bleibt erhalten:** `/home/<host-user>/edgenode/backup/flash-0x08000000-1M.bin` (SHA-256 `495b6cf96140ca1e2c033a4b0e159ff9737612dcaa71b54b765d8c8d0caeeb8f`). Es ist der einzige Wiederherstellungspunkt für die Herstellerfirmware. Vor jedem Schreibvorgang wird die Prüfsumme geprüft.
- **Gegenprüfung offen:** Die Bitlage von `FLASH_OPTCR` (RDP in Bits 15:8, nWRP in Bits 27:16) stammt aus der stm32-rs-Tabelle und einem Spiegel des RM0402. Sie ist gegen das offizielle ST-PDF RM0402 zu prüfen, bevor sie als [BEWIESEN] gilt. Die Reset-Werte für F412 sind ebenfalls zu prüfen.
- **Folge:** Der Vendor-Bootloader und die Vendor-Anwendung gehen beim Überschreiben verloren. Nur das Backup stellt sie wieder her. Der Hersteller-USB-Update-Weg entfällt.

### Ablauf des ersten Schreibtests (vorbereitet, nicht ausgeführt)

*(Überholt: Die Lücken sind behoben, E-054 und E-064.)* Das Skript `tools/flash.sh` hatte diese Lücken:

1. **Teilüberschreiben statt Vollüberschreiben.** `program <bin> 0x08000000 verify reset exit` löscht nur die Sektoren, die das Abbild belegt. Das Abbild ist 2800 B, also nur Sektor 0 (16 KB). Die Vendor-Reste ab `0x08010000` (Sektor 4) bleiben unberührt, aber unerreichbar. Ein vollständiges Löschen der Bank wäre ein eigener, ausdrücklich freizugebender Schritt (`stm32f2x mass_erase 0` oder Sektorliste).
2. **Keine Prüfsumme des Backups vor dem Schreiben.** Das Skript prüft die Backup-Datei nicht.
3. **Kein Wiederherstellungsweg im Skript.** Für den Fall eines Abbruchs mitten im Schreiben fehlt ein eigenes Skript mit `flash write_image erase <backup> 0x08000000`.
4. **Eine Konfigurationsdatei.** `OPENOCD_CFG` ist eine einzelne Datei. Der lesende Probe nutzt zwei Dateien (`interface/stlink.cfg` und `target/stm32f4x.cfg`). Vor dem Schreiben ist eine kombinierte Konfigurationsdatei festzulegen.
5. **Holder-Prüfung als `<host-user>` bricht ab.** Die Prüfung liest `/proc/*/fd` ohne Root und scheitert an den Prozessen anderer Benutzer. Der Lauf braucht deshalb `sudo` mit Freigabe pro Aufruf, wie beim Probe.
6. **Veralteter Kommentar.** Zeile 12 nennt `<dienst-A> (PID 736)`. Die aktuelle PID ist <PID-A>. Die Prüfung über den ttyACM-Halter ist davon unabhängig.

**Ablauf (Vorschlag, wenn die Freigabe erteilt wird):**

| Schritt | Aktion | Schutz |
|---|---|---|
| 1 | Prüfsumme des Backups vergleichen | Abbruch bei Abweichung |
| 2 | Holder-Prüfung als root (`fuser` und `/proc`-Scan), ohne Prozesse zu beenden | Abbruch bei Treffer oder unlesbarem Eintrag |
| 3 | `program <bin> 0x08000000 verify reset exit` mit kombinierter Konfiguration | Verify nach dem Schreiben |
| 4 | Ausgabe auf `/dev/ttyACM0` prüfen (Log-Zeile „edgenode start“) | Nur nach gesonderter Freigabe, weil das Gerät geöffnet wird |
| 5 | Bei Fehler: Wiederherstellung aus dem Backup (`flash write_image erase`) | Eigenes Skript, eigene Freigabe |

Schutz von `<dienst-A>` (PID <PID-A>) und `<dienst-B>` (PID <PID-B>): Die Prozesse laufen unverändert weiter. Das Skript beendet, startet oder ändert keinen Prozess. Die Holder-Prüfung schließt aus, dass einer von ihnen das Gerät hält.

**Stand nach Überarbeitung (E-054):**
- `tools/flash.sh` schreibt nur mit `EDGE_FLASH_EXECUTE=1`. Ohne diese Variable prüft es nur und zeigt den Befehl. Es prüft die Backup-Prüfsumme, verlangt root, prüft den ttyACM-Halter über `readlink` (mit Zählung unlesbarer Prozesse), prüft den ST-LINK und begrenzt das Abbild auf 16 KB (Sektor 0). Die Konfiguration nutzt `interface/stlink.cfg` und `target/stm32f4x.cfg` wie der Probe. Der veraltete PID-Kommentar ist entfernt.
- `tools/restore-backup.sh` schreibt nur mit `EDGE_RESTORE_EXECUTE=1`. Es prüft dieselben Punkte, hält das Target an, schreibt das Vollabbild (`flash write_image erase`, löscht den ganzen Flash), prüft mit `verify_image` und lässt das Target danach laufen.
- Beide Skripte sind im Prüfmodus auf dem Pi gelaufen. Kein OpenOCD-Schreibbefehl wurde ausgeführt.

**Befehle beim ersten freigegebenen Schreibtest (`tools/flash.sh`):**
`sudo EDGE_FLASH_EXECUTE=1 tools/flash.sh build/release/edgenode.bin`
→ `openocd -s /usr/share/openocd/scripts -f interface/stlink.cfg -f target/stm32f4x.cfg -c init -c "program <bin> 0x08000000 verify reset exit"`
→ Erwartung: Sektor 0 (16 KB) wird gelöscht, das 2800-B-Abbild geschrieben, mit Verify geprüft, dann Reset. Vendor-Reste ab 0x08010000 bleiben.

**Wiederherstellung (`tools/restore-backup.sh`):**
`sudo EDGE_RESTORE_EXECUTE=1 tools/restore-backup.sh`
→ Löscht und schreibt den gesamten Flash aus dem Backup, prüft mit `verify_image`, Target läuft danach.

**Noch offen vor einem Schreibtest:** Konsolenzugriff auf `/dev/ttyACM0` für die Log-Prüfung (eigene Freigabe), Entscheidung, ob vor dem Schreiben die ganze Bank gelöscht wird (eigene Freigabe).

## Offener Prüfbedarf

- Lesend prüfen: Erscheint das Board in `lsusb`? Welche seriellen Geräte existieren? Nutzt eine Python-Anwendung das Gerät?
- Flashweg erst nach Freigabe testen.

## Konsequenzen

Ohne Klärung blockiert dies Phase 1.
