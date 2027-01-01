# Konfigurationsablauf, ccode-Befund und Voraussetzungen für den Board-Lauf (reine Planung)

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Der Board-Lauf hat stattgefunden, seit 2026-12-24 mit eingeschaltetem Funk. Seit 0.8.0 läuft eine andere Chip-Firmware ([chip-firmware-extern.md](chip-firmware-extern.md)). Datensatz heute: [ADR-07](../adr/ADR-07-konfigurationsspeicher.md). Der Text bleibt als Nachweis unverändert.

Stand: Host-Prüfung auf dem Entwicklungsrechner (CM4). **Es gab keinen Board-, SWD-, ST-LINK-, OpenOCD-, USB- oder Flash-Zugriff und keinen Funkbetrieb.** Dieses Dokument gibt nichts frei. Marken: `[BEWIESEN]`, `[PLAUSIBEL]`, `[UNBEKANNT]`, `[WIDERSPRUCH]`.

## 1. Konfigurationsablauf (Fassung 2, 316 Byte)

### 1.1 Datensatz
`firmware/app/config/edge_config.c` (Aufbau im Kopfkommentar), Zahlen niederwertiges Byte zuerst:

| Offset | Inhalt |
|---|---|
| 0 | Kennung `EDGC` |
| 4 / 6 | Fassung **2** / Länge **316** |
| 8 / 12 | laufende Nummer / CRC-32 über Byte 4–11 und 16–315 |
| 16 | Land (2), Leistung dBm (1), IP-Art (1), Broker-Port (2), reserviert 0 (2) |
| 24 | IP, Maske, Gateway, DNS (je 4) |
| 40 / 72 / 136 / 200 / 236 | SSID (32) / WLAN-Kennwort (64) / Broker (64) / Benutzer (36) / Broker-Kennwort (64) |
| 300 | **Knotenkennung (16)** |

Texte sind mit Nullen aufgefüllt; jedes Byte hinter einem Text muss 0 sein. Sätze der Fassung 1 (300 Byte) werden abgelehnt `[BEWIESEN]` (Host-Test). Es wurde nie ein Satz geschrieben.

### 1.2 Pflichtfelder und Prüfung (`cfg_check`, keine Vorgaben)
| Feld (Konsole / Werkzeug) | Regel | Fehler |
|---|---|---|
| `knoten` | 1–16 Zeichen aus `a-z`, `0-9`, `-`, `_` | Knoten |
| `land` | genau zwei Großbuchstaben, nicht `XX` | Land |
| `leistung` | 1–127 dBm (Treiber kürzt: höchstens 13,5 dBm EU, sonst 10) | Leistung |
| `ssid` | 1–32 Zeichen | SSID |
| `kennwort` | 8–63 druckbare ASCII-Zeichen | Kennwort |
| `broker` + Port | Name oder IPv4 (nicht 0/127/Multicast), Port 1–65535 | Broker / Port |
| `benutzer`, `brokerkennwort` | optional; Kennwort nur mit Benutzer | Anmeldung |
| `ip` | `dhcp` oder IP, Maske, Gateway, DNS (ein Name braucht DNS) | IP |

Meldungen nennen nur den Feldnamen, nie den Inhalt. Fehlt etwas, gibt es keine Konfiguration und der Funk bleibt aus (`NA_OFF_NOCONFIG`).

### 1.3 Wege
1. **Werkzeug** `firmware/tools/config_record.py <Ziel> [<Quelle>]`: baut den Satz außerhalb jedes Git-Repos, Rechte 600, überschreibt nichts. Beispiel siehe 3.
2. **Konsole** (`config_console.c`): `knoten`, `land`, `leistung`, `ssid`, `kennwort`, `broker <host> <port>`, `benutzer`, `brokerkennwort`, `ip`, `zeigen`, `speichern`, `verwerfen`, `loeschen ja`, `status`, `entsperren`.
3. **Flash** (`config_store.c`, ADR-07): zwei Kopien in den Sektoren 10 (`0x080C0000`) und 11 (`0x080E0000`). Speichern: prüfen, Netz beenden, andere Kopie löschen, ab Byte 4 schreiben, Kennung zuletzt, zurücklesen und vergleichen. Laden: gültige Kopie mit der höchsten laufenden Nummer.

### 1.4 Start und Bezug zum Blob
`sys_netapp` lädt die Konfiguration, `edge_net_start()` prüft sie erneut (`cfg_check`), baut Topics und Discovery aus der Knotenkennung (`discovery_build`) und startet den Treiber. Die Chip-Firmware und das NVRAM kommen **nie** aus dem Repo, sondern aus dem Blob-Bereich ab `0x08040000` (Kopf `WBLB`, SHA-256-Prüfung in `sys_blob`; Sektoren 6 und 7). Ohne gültigen Blob und ohne gültige Konfiguration startet der Funk nicht. Sektoren 10/11 sind ein **eigener** Freigabepunkt (F-10/11, `flash-restore-checkliste.md` Abschnitt 5).

## 2. `ccode`-Widerspruch `[WIDERSPRUCH]`
| Stelle | Schreibweise |
|---|---|
| `docs/compliance/nvram-b.params`: `ccode = de` (Entscheidung Projektinhaber 2026-12-17, D11) | Kleinbuchstaben |
| `bcm_country_valid()` (`bcm_drv.c:1092`), `cfg_check` (`edge_config.c`), `config_record.py` (`[A-Z]{2}`) | zwei **Großbuchstaben**; `de` wird abgelehnt (Host-Tests `no_land`, S26) |

**Prüfpfad:** Der Treiber setzt das Land vor dem Einschalten des Funks selbst per iovar `country` (aus `cfg.country`, z. B. `DE`) und liest es zurück; weicht der Wert ab, scheitert die Initialisierung (`C_COUNTRY_READ`, `bcm_drv.c` ca. 873–890). Der NVRAM-Wert `ccode` ist damit nur ein **Standardwert** des Chips.
**Offene Risiken:**
- `[UNBEKANNT]` Ob der Chip den NVRAM-Schlüssel `ccode=de` in Kleinschreibung annimmt, ist nur mit laufender Firmware prüfbar. Eine Ablehnung oder ein abweichender Standard könnte die Rücklesung `country` verfälschen oder den Chip auf ein anderes Land stellen.
- `[UNBEKANNT]` Ob Groß- und Kleinschreibung gleich behandelt werden.
- Der Konflikt betrifft nur die Doku/NVRAM-Vorlage; im Code ist nichts zu ändern, solange `DE` in der Konfiguration steht. Eine Anpassung des NVRAM-Werts auf `DE` ist eine Entscheidung des Projektinhabers (D11) und ist **nicht** vorgenommen. Gegenprobe erst mit laufender Firmware (nach Funkfreigabe).

### 2.1 Umschaltpunkt `ccode` (Entscheidung D11 offen, Stand: Option (b) gilt)
| Option | Was zu ändern wäre (nur nach Ihrer Entscheidung) | Prüfung danach |
|---|---|---|
| (a) NVRAM auf `DE` | `docs/compliance/nvram-b.params` (`ccode = DE`), Texte in `nvram-gruppe-a-eingaben.md` (2.1, Fragment-Prüfsumme in Abschnitt 6 ändert sich), `nvram-variante-b.md`, `gate-entscheidungen.md` D11 | `python3 tools/nvram_b.py check`; Code bleibt unverändert |
| (b) `de` belassen (heutiger Stand) | nichts | Verhalten des Chips erst mit laufender Firmware prüfen (nach Funkfreigabe) |
| (c) Treiber/Konfiguration akzeptieren Kleinbuchstaben | `bcm_country_valid()` (`bcm_drv.c`), `cfg_check` (`edge_config.c`), `config_record.py`, Tests `no_land` (`test_edge_config.c`), S26 (`test_bcm_drv.c`), Abbild-Prüfsumme ändert sich | **nicht empfohlen**: würde die Ländertabelle (`bcm_tx_qdbm`, Großbuchstaben) und die Leistungsbegrenzung berühren |

## 3. Beispielkonfiguration (nur Platzhalter)
Quelle für `config_record.py` (außerhalb des Repos ablegen, Zugangsdaten **nie** im Chat):
```
knoten = edge-demo1
land = DE
leistung = 10
ssid = BEISPIEL-SSID
kennwort = PLATZHALTER-KENNWORT
broker = broker.example
port = 1883
benutzer = edgedev
brokerkennwort = PLATZHALTER-BROKER
ip = dhcp
```
Geprüft auf dem Host: Werkzeug schreibt 316 Byte (Rechte 600), `cfg_decode` meldet `ok`. Negativfälle (`knoten = Edge`, `land = de`, fehlendes `knoten`) brechen mit `ABBRUCH: knoten ungueltig`, `land ungueltig` und `knoten fehlt` ab. Der Testbroker-Lauf (Port 18883) steht in `docs/mqtt-homeassistant.md` (Block 5).

## 4. Voraussetzungen für den Board-Lauf (Status, nichts freigegeben)
| Nr. | Voraussetzung | Status |
|---|---|---|
| 1 | **Lizenz/Gate G-B** für den Funkbetrieb mit Herstellerfirmware; D12: keine Anfragen an MXCHIP/Infineon | offen, Funkbetrieb **nicht freigegeben** |
| 2 | Stabile Stromversorgung (kein `get_throttled`-ähnlicher Befund am Baurechner des Boards; letzte Abfrage `0x50005`) | offen |
| 3 | Zweite und dritte Backup-Kopie (`flash-restore-checkliste.md` Abschn. 2) | offen |
| 4 | Restore-Beweis: Herstellerfirmware startet nach Restore; Teil-Restore-Skript (Abschn. 6) fehlt | offen |
| 5 | Option Bytes nur als Werte dokumentiert (`0x0FFFAAED`, `5510aaef`), keine Datei; OTP nie gelesen; 2-MB-SPI-Flash des Moduls nicht gesichert | offen `[UNBEKANNT]` |
| 6 | Mehrsektor-Schreiber für Blob (Sektoren 6/7) und Konfiguration (10/11) | offen |
| 7 | F-10/11: ausdrückliche Freigabe „Sektoren 10 und 11 dürfen gelöscht werden“; Löschzeit und Watchdog (Gate G-F) | offen |
| 8 | Eigenes NVRAM (Variante B): 69 offene Punkte; `ccode`-Schreibweise | offen |
| 9 | Antenne/HF: Leistungsgrenzen, EN 300 328 (unter 10 dBm bleiben) | offen |
| 10 | Abbild neu bauen und Prüfsumme freigeben: aktuelles `phase2.bin` (Netz-Port, GCC 14.2.1) hat SHA-256 `6ec952cb72cba01435cdf2c4ad24b7f2ffac95fdddd201f91e19d96570d065f9`; bitgleich mit der früheren Freigabe `76c63bae…` nur mit GCC 10.3.1 | offen; frühere Freigaben ungültig |
| 11 | HA-Gegenprüfung (`val_tpl`, `stat_cla`, `avty_t`, Entitäten, Last Will) in einer echten Home-Assistant-Instanz | offen `[UNBEKANNT]`; Broker-Seite am Testbroker geprüft |
| 12 | Konfigurationssatz mit `config_record.py` außerhalb des Repos erzeugt, Zugangsdaten vom Nutzer | offen |

### Freigabeformular (nur vorausgefüllt, **nicht freigegeben**)
| Feld | Eintrag |
|---|---|
| Datum, Freigebender | *(leer)* |
| Ziel | *(leer; Sektoren 6, 7, 10, 11 getrennt benennen)* |
| Art | *(leer)* |
| Dateien mit vollständigem SHA-256 | `phase2.bin` `6ec952cb72cba01435cdf2c4ad24b7f2ffac95fdddd201f91e19d96570d065f9` (Entwurf, GCC 14.2.1) |
| Nachweis Kopien / Versorgung | ☐ / ☐ |
| Rückweg | Backup `495b6cf96140ca1e2c033a4b0e159ff9737612dcaa71b54b765d8c8d0caeeb8f`, Stufe und Skript offen |
| Abbruchkriterien | Unterspannung, ST-LINK-Abbruch, abweichende Prüfsumme, unerwartete Ausgabe |

### Trockenprüfung der Schreibwerkzeuge für `phase2.bin` (2026-12-23, Host, ohne Gerätezugriff)
`phase2.bin` (Netz-Port, GCC 14.2.1): 105 268 Byte, SHA-256 `6ec952cb72cba01435cdf2c4ad24b7f2ffac95fdddd201f91e19d96570d065f9`, Stack-Startwert `0x20020000`, Reset-Vektor `0x08000B55`.
- **Belegung:** `0x08000000` bis `0x08019B34` = **Sektoren 0 bis 4** (4 × 16 KB + 64 KB), 25 804 Byte frei im Sektor 4. Sektor 5 bleibt unberührt, Sektor 6/7 (Blob ab `0x08040000`) und Sektoren 10/11 (`0x080C0000`/`0x080E0000`, Abstand 681 164 Byte) werden nicht berührt.
- **`tools/flash.sh`:** bricht planmäßig mit `ABBRUCH: Abbild 105268 B liegt nicht zwischen 8 und 16384 B (Sektor 0)` ab, **vor** Backup-, Root- und Holder-Prüfung (kein Gerätezugriff; als `kiroot` ohne `EDGE_FLASH_EXECUTE` aufgerufen). Das Skript kann also dieses Abbild nicht schreiben; ein neues Skript oder eine eigene Freigabe ist nötig (siehe `OFFENE-PUNKTE.md` Abschnitt 4).
- **`tools/restore-backup.sh`:** Standardmodus stellt nur Sektor 0 (16 KB) wieder her. Nach einem Abbild über Sektoren 0 bis 4 reicht das **nicht**: Sektoren 1 bis 4 blieben auf dem Projektstand. Der Weg ist `--full` (nie erprobt) oder ein Teil-Restore-Skript für Sektoren 0 bis 4 (existiert nicht). Beides gehört zu Punkt 4 und 6 der Tabelle oben.
- **Neue Entwurfsskripte (2026-12-23, nicht erprobt, nicht freigegeben):** `tools/flash-phase2.sh` (nur `phase2.bin` mit genau 105 268 Byte und SHA-256 `6ec952cb…`, nur Sektoren 0 bis 4, Ende `0x08019B33` einschließlich) und `tools/restore-sectors-0-4.sh` (nur `0x08000000` bis `0x0801FFFF`, kein `--full`). Beide haben `--dry-run` ohne Gerätezugriff und ohne root; Trockenläufe (positiv und 6 Negativfälle je Skript) bestanden, Gerätezugriffe per `strace` gezählt: 0. Das Skript für die Wiederherstellung wurde nur mit einer **Testsicherung** (zufällige 1 MiB, geänderte Prüfsumme in einer Kopie der Bibliothek) positiv getestet; mit dem echten Backup (`495b6cf9…`, liegt nur auf dem Rechner am Board) steht der Positivlauf aus. `tools/flash.sh` und `tools/restore-backup.sh` sind unverändert.
- Sektor 10/11 werden vom Abbild nie geschrieben; sie werden erst beim Speichern der Konfiguration durch die Firmware gelöscht (Freigabepunkt F-10/11).

## 5. Compilerausgaben (GCC 14.2.1, frischer Bau Netz-Port, 17 Zeilen `warning:`)
| Art | Anzahl | Stelle |
|---|---|---|
| Compiler `-Wmaybe-uninitialized` | 1 | `firmware/platform/stm32f412rg/sys_flash_stm32.c:153` (`w`), schon vor Fassung 2 vorhanden |
| Compiler `-Wstringop-overflow=` | 8 (eine Zeile, 8 Inlining-Stellen) | `firmware/third_party/lwip/src/core/ipv4/dhcp.c:1453` |
| Linker (newlib-nano) | 4 Hinweise (`_close`, `_lseek`, `_read`, `_write`), je einmal für `edgenode.elf` und `phase2.elf` = 8 Zeilen | erwartet ohne Betriebssystem |

Also **9 Compiler-Warnungen** (1 + 8) und **4 Linker-Hinweise** (jeweils doppelt: zwei ELF-Dateien). Im inkrementellen Bau erschienen davon nur 1 + 4. Ursachen der Compiler-Warnungen sind nicht untersucht `[UNBEKANNT]`; es wurde nichts geändert.

## 6. RM0402-Rasterabgleich und Sicherungslücken (2026-12-23)

### 6.1 Sektorraster STM32F412RG (Host-Abgleich, kein Gerätezugriff)
Quellen: Spiegel des RM0402 (`manualslib.com/manual/2660726/St-Stm32f412.html`, Tabelle „Flash module organization“; `stm32.dirba.io/rm0402-stm32f412/03-embedded-flash-memory-interface/`), dazu `tests/host/test_layout.py` (im Host-Lauf grün). **Das offizielle ST-PDF wurde nicht gelesen**; der Stand ist daher `PLAUSIBEL`, nicht `BEWIESEN`. Für die Schwesterfamilie F410 ist ein Adressfehler der Sektor-4-Zeile im ST-Dokument bekannt; das ist ein Grund, die F412-Tabelle am Original oder am Board (`flash info`) zu bestätigen.

| Sektor | Adressen | Größe | Annahme in den Skripten / Projekt | Befund |
|---|---|---|---|---|
| 0 bis 3 | `0x08000000` bis `0x0800FFFF` | 4 × 16 KB | Raster in `flash-phase2.sh` (`0x08000000`, `…4000`, `…8000`, `…C000`) | Treffer |
| 4 | `0x08010000` bis `0x0801FFFF` | 64 KB | Obergrenze von `restore-sectors-0-4.sh` (`0x0801FFFF`, 128 KB) und Ende von `phase2.bin` (`0x08019B33`, 25 804 Byte frei) | Treffer |
| 5 | `0x08020000` bis `0x0803FFFF` | 128 KB | erste verbotene Adresse in beiden Skripten | Treffer |
| 6, 7 | `0x08040000` bis `0x0807FFFF` | 2 × 128 KB | Blob-Bereich (`WBLB`, 262 144 Byte, `test_layout.py`) | Treffer |
| 8, 9 | `0x08080000` bis `0x080BFFFF` | 2 × 128 KB | ungenutzt | – |
| 10, 11 | `0x080C0000` bis `0x080FFFFF` | 2 × 128 KB | Konfiguration (`k_base` in `sys_flash_stm32.c`: `0x080C0000`, `0x080E0000`) | Treffer |

**Abweichungen: keine.** Beide Skripte bleiben unverändert. Offen: Bestätigung am ST-PDF und am Board (`flash probe`/`flash info`, Zeile 4.5 der Checkliste, braucht eine Freigabe).

**Befund zu den Skripten (behoben am 2026-12-23):** Die beiden Entwurfsskripte setzten die Abbruchregel 3.6 der Checkliste nicht um. Jetzt liest `check_throttled` (`tools/lib-board-checks.sh`) den Wert (zuerst `vcgencmd get_throttled`, sonst Sysfs) und bricht im echten Lauf bei ≠ `0x0` **oder** nicht lesbarem Wert ab, nach der root-Prüfung und **vor** der Holder-Prüfung. Im `--dry-run` wird die Prüfung ausdrücklich als „ÜBERSPRUNGEN (Trockenlauf, NICHT ausgeführt)“ ausgewiesen. Host-Tests: 11 Fälle der Funktion (0x0, 0x50005, 0x20000, 0x1, Rückfall auf Sysfs, nicht lesbar, Unsinn, leer, zu lang), beide Dry-Runs, beide echten Läufe als root mit simuliertem `0x50005` brechen vor jedem Zugriff auf `ttyACM`/USB/OpenOCD ab (per `strace` gezählt: 0). Der Erfolgspfad (`0x0`, weiter bis zur Holder-Prüfung) ist nur auf Funktionsebene getestet, weil der CM4 selbst ein `/dev/ttyACM0` hat und die Holder-Prüfung dort nicht ausgeführt wurde. `flash.sh` und `restore-backup.sh` sind unverändert.

### 6.2 Rechner am Board: Prüfstand 2026-12-23
- **Blocker (Stand 2026-12-23, zweiter Versuch):** Weiterhin kein Zugang bereitgestellt; es wurde kein Host geraten und keiner der vorhandenen Einträge benutzt. Offen sind drei **rein lesende** Schritte auf dem Board-Rechner: `vcgencmd get_throttled` (oder Sysfs), `sha256sum` des Backups gegen `495b6cf9…`, `EDGE_BACKUP=<Pfad> bash tools/restore-sectors-0-4.sh --dry-run`. Dafür fehlen Adresse, Benutzer, Schlüssel und Ihre ausdrückliche Freigabe.
- **Nicht erreichbar:** Für diesen Rechner gibt es auf dem Entwicklungsrechner weder Adresse noch Zugangsdaten (die vorhandene SSH-Konfiguration nennt nur einen anderen Host, der nicht benutzt wurde). `get_throttled` am Board-Rechner wurde **nicht** abgefragt; letzter bekannter Wert `0x50005`, **ungeprüft** auf heute.
- **Backup `495b6cf9…`:** auf dem Entwicklungsrechner und auf dem Windows-Arbeitsplatz **nicht vorhanden** (Suche nach `flash-0x08000000*` und `after-write-1M*` im Benutzerprofil ohne Treffer, CM4 nur mit Testsicherung). Der Dry-Run von `restore-sectors-0-4.sh` gegen die echte Datei steht aus. Befehl für den Board-Rechner, **ohne Gerätezugriff**: `EDGE_BACKUP=<Pfad> bash tools/restore-sectors-0-4.sh --dry-run`.

### 6.3 Sicherungslücken: was konkret fehlt (nichts davon ausgeführt)
| Lücke | Fehlender Schritt | Befehlsskizze / Hinweis |
|---|---|---|
| 2. und 3. Backup-Kopie (Checkliste 2.1 bis 2.5) | Kopie auf Arbeitsplatz und weiteren Datenträger, Prüfsumme je Kopie, Schreibschutz | `sha256sum flash-0x08000000-1M.bin` (muss `495b6cf96140ca1e2c033a4b0e159ff9737612dcaa71b54b765d8c8d0caeeb8f` ergeben), Kopie per `scp`/Datenträger, Prüfsumme der Kopie, `chmod a-w`; Ablage außerhalb des Repos; `after-write-1M.bin` als „Zustandsdatei, kein Backup“ beschriften. Braucht Zugang zum Board-Rechner |
| Option Bytes (4.1) | lesender Abzug als Datei mit Prüfsumme | `probe-readonly.sh` liest nur ein Wort (`0x1FFFC000`). Entwurf: `openocd … -c init -c "mdw 0x40023C14 2" -c "dump_image optbytes.bin 0x1FFFC000 16" -c shutdown` (Registeradressen und Bereich `PLAUSIBEL`, gegen RM0402 klären). Schreibt Debug-Bits (E-061), danach Kaltstart. Zugriff am Board: Freigabe nötig |
| OTP (4.2) | lesender Abzug | Entwurf: `dump_image otp.bin 0x1FFF7800 528` (512 Byte OTP plus 16 Sperrbytes, `PLAUSIBEL`). **Nie schreiben.** Zugriff am Board: Freigabe nötig |
| 2-MB-SPI-Flash des Moduls (4.3) | kein Weg über ST-LINK | braucht ein RAM-Programm mit SPI-Treiber auf dem Mikrocontroller oder ein externes Lesegerät; Chip-Typ und Befehlssatz `UNBEKANNT`. Entscheidung über Sicherung oder Verzicht offen |
| Rücklesen aller 12 Sektoren (4.4) | Vergleich mit dem Backup vor dem ersten Mehrsektor-Schreiben | `read_bank`, Prüfsummen je Sektor; nur lesend, Freigabe nötig |
| Stromversorgung (3.2, 3.6) | 30 Minuten `get_throttled` am Board-Rechner, Abbruchregel in den Skripten | siehe 6.1 Befund; Abfrage am Board-Rechner steht aus |

### 6.4 Zustandsabzug des Boards über den CM4 (2026-12-23, lesend)

Der CM4 ist jetzt der Rechner am Board (der frühere Ubuntu-Rechner scheidet wegen Unterspannung aus). Auf Freigabe des Auftraggebers wurde einmal der gesamte interne Flash gelesen: Vorprüfung `get_throttled` `0x0` und kein Halter von ttyACM oder ST-LINK, dann `init` und `dump_image 0x08000000 0x100000`, ohne Erase, Write oder Reset und ohne das Target anzuhalten. OpenOCD 0.12.0 wurde dafür per `apt` auf dem CM4 installiert. Die Debug-Bits (DBGMCU) bleiben bis zum nächsten Power-on-Reset gesetzt.

| Angabe | Wert |
|---|---|
| Datei | `zustandsabzug-flash-0x08000000-1M-20261223-1653.bin`, 1 048 576 Byte, Rechte 600, **nicht im Repository** |
| SHA-256 | `64e0ce957266c1b4c0ac734bc1dda75e57188ec8d9e61b69ad687bfd5cef9527` |
| Ablage | CM4 (`~/zustandsabzug/`) eine Spiegelkopie außerhalb des Repos auf dem Windows-Rechner und eine dritte Kopie auf dem NAS (Netzlaufwerk, nicht im Repo); SHA-256 bei allen drei Kopien gleich und nach dem Kopieren geprüft |
| Einordnung | **Zustandsabzug, kein Backup.** Er ersetzt das Original `495b6cf9…` nicht |

**Belegt durch den Abzug `BEWIESEN`:**
- Sektor 0 trägt das Projektabbild (`5b1c0705…` über die ersten 14 836 Byte, Rest 0xFF).
- Sektor 1 ist zu 48 % 0xFF, Sektor 2 ganz 0xFF, Sektor 9 bis auf die ersten 512 Byte leer.
- Sektoren 3 bis 8 sind voll belegt.
- Sektor 10 (`71c7489d`) ist voll belegt, Sektor 11 (`4a2e12ed`) zu rund 81 %: beide tragen Daten und sind **nicht frei**. Der Freigabepunkt F-10/11 bleibt gesperrt.

**Offen `UNBEKANNT`:**
- Gegenprüfung der Sektoren 1 bis 11 gegen das Original `495b6cf9…` (es liegt nicht auf dem CM4).
- Ob zwischen dem Original und dem Abzug Laufzeitänderungen stattgefunden haben.
- Eine zweite Kopie des Originals; der Hersteller-Bootloader in Sektor 0 steckt nur im Original.
