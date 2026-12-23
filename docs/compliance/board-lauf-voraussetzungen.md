# Konfigurationsablauf, ccode-Befund und Voraussetzungen für den Board-Lauf (reine Planung)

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
