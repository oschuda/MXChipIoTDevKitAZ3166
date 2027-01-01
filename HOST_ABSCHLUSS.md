# Abschluss der Host-Arbeit: WLAN und MQTT (kein Projektabschluss)

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Seitdem läuft der Netzbetrieb am Board: Firmware 0.13.0 lief 11 Stunden unter Last ohne Ausfall. Aussagen wie „nie auf dem Board gelaufen“ gelten nicht mehr. Heutiger Stand: [README](README.md) und [Evidenzregister](docs/evidenz.md), Messwerte in [modbus.md](docs/modbus.md). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-16 · Projekt HomeSphere.EdgeNode, Board MXChip AZ3166

**Dies ist nicht der Projektabschluss.** Ein `ABSCHLUSS.md` entsteht erst, wenn die Läufe auf dem Board, auch die von `phase2.elf`, gemessen sind. Bis dahin gilt dieses Dokument.

**Ergebnis:** Der Weg von den Zugangsdaten über die WLAN-Anmeldung bis zur MQTT-Nachricht ist geschrieben und auf dem Host geprüft. **Auf dem Board ist davon nur der Start des WLAN-Chips belegt** (Schritte A bis D). Das Gerät funkt noch nicht: Board-Läufe bleiben zurückgestellt. Der Netzbetrieb ist in `phase2.elf` eingebaut, aber nur mit dem Schalter `EDGE_NET_PORT` (Standard OFF) und nie auf dem Board gelaufen.

| Meilenstein | Ergebnis auf dem Host | Beschreibung |
|---|---|---|
| M1, Schritt E: Funk ein, passiv suchen | fertig | `tests/board/fw_upload/SCHRITT_E.md` |
| M2, Schritt F: WLAN-Anmeldung | fertig | `tests/board/fw_upload/SCHRITT_F.md` |
| M3, lwIP und MQTT | fertig | `tests/host/net_sim/README.md` |
| M4, Zugangsdaten und Konfiguration | fertig | `docs/adr/ADR-07-konfigurationsspeicher.md`, Nachtrag |
| Einbau in `phase2.elf` | gebaut, **nicht gelaufen** | `firmware/sys/README.md` |

## Was jetzt geht

- **Konfiguration ohne Vorgaben:** Land, Sendeleistung, Netz, Broker und IP-Art sind Pflicht. Fehlt etwas oder ist es ungültig, bleibt der Chip stromlos. Die Sendeleistung kürzt der Treiber auf höchstens 13,5 dBm in der EU und 10 dBm in anderen Ländern.
- **WLAN:** Anmeldung mit WPA2, Erkennen von Abmeldung, hängendem Chip und ausgefallenem Funk, Neustart mit wachsenden Wartezeiten. Nach drei gescheiterten Starts oder fünf Ausfällen sperrt der Treiber, bis ein Mensch ihn freigibt.
- **Netz:** DHCP oder feste Adresse, Namensauflösung, MQTT mit Anmeldung, letztem Willen und Home-Assistant-Discovery. Nach jeder geprüften Störung verbindet sich das Gerät von selbst wieder.
- **Sensorabbruch:** Netz und WLAN-Chip werden geordnet abgeschaltet, die Konsole bleibt bedienbar (nur Host-Stand).
- **Geräteseite (nur Host-Stand):** SDIO mit DMA, Flashzugriff mit Watchdog-Budget, Konsolenempfang, Zufallsgenerator, Anzeige der Sperre und Prüfung der Chipfirmware (`firmware/sys/`). Die Logik ist getestet, die Register- und DMA-Zugriffe nur gegen ein Registermodell.
- **Vorbereitete Board-Läufe:** Die Programme für E und F liegen bereit. `run.sh` verweigert beide ohne ausdrückliche Freigabe.

## Prüfung

Alles am 2026-12-16 auf dem Raspberry Pi übersetzt und ausgeführt, ohne Zugriff auf das Board. Aufruf: `sh tests/host/build.sh`. Jeder Test läuft zweimal: mit ASan/UBSan und mit `-O2`.

| Prüfung | bestanden / fehlgeschlagen (`-O2`) |
|---|---|
| WLAN-Treiber gegen simulierten Chip | 107 277 / 0 |
| Testprogramm Schritt E | 17 180 / 0 |
| Testprogramm Schritt F | 13 795 / 0 |
| Konfiguration, Speicher, Konsole | 612 / 0, dazu 27 Ablehnungen des Werkzeugs wie erwartet |
| Netzbetrieb mit lwIP und MQTT | 2 609 / 0 |
| Bausteine für `phase2.elf` und Gesamtablauf (`test_sys.c`) | 242 030 / 0 |
| Hardwareschichten gegen Registermodell (`test_hw.c`) | 464 / 0 |
| Hauptschleife von `phase2_main.cpp` (`test_phase2_main.cpp`) | 12 / 0 |
| Flash-Layout (`test_layout.py`) | 0 Fehler |
| Gesamtlauf mit allen älteren Tests | Rückgabe 0, beide Durchgänge |
| Vergleich mit dem NuttX-Treiber am selben Simulator | 72 / 0, 0 Regelverstöße |
| Trockenlauf `run.sh` mit Attrappen | E 15 von 15, F 21 von 21 |

**Gegenprobe:** 82 Fehler absichtlich eingebaut, in Konfiguration (22), Testprogramm F (16), Treiber (12) und Netzbetrieb (32). 80 werden erkannt. Zwei sind wirkungslos, weil eine zweite Prüfung oder der Ablauf denselben Fall abdeckt. Mehrere blieben zunächst unentdeckt, vor allem im Netzteil. Dafür sind Tests ergänzt. Die Skripte dieser Gegenprobe liegen nicht im Repository. Für die Geräteseite kommen 74 Fehler hinzu (`tests/host/gegenprobe_sys.py`, liegt im Repository), alle erkannt.

**Dabei gefunden und behoben:**

- Zwei Fehler im MQTT-Client von lwIP 2.2.1: Ein fehlerhafter oder feindlicher Broker konnte Speicher überschreiben oder das Gerät in eine Endlosschleife bringen (`firmware/third_party/lwip/NOTICE.md`). Sie sind nicht an das lwIP-Projekt gemeldet.
- Nach dem Abschalten stand das Broker-Kennwort noch in freigegebenen Puffern von lwIP. Sie werden jetzt überschrieben.
- Antwortete das Netz nie, brauchte der Treiber sein Sendeguthaben auf und startete den Chip unnötig neu. Jetzt bleibt ein Rahmen für Steuerbefehle frei.
- Nach einem Verbindungsverlust behielt lwIP alte Zuordnungen von IP- und Geräteadressen.

## Abbilder und Prüfsummen

| Datei | Größe | SHA-256 | Stand |
|---|---|---|---|
| `schritt_e.bin` | 19 608 Byte | `93d1f4b3160b47fc52fba6e57dcc6a889c7772aa6a84e3e9747daeded1de3d11` | unverändert, nie auf dem Board gelaufen |
| `schritt_f.bin` | 23 284 Byte | `3975b07e302db1b7b123376291e65dd7b4796d377cc55b6a5ed24bf3517e8a93` | neu, nie auf dem Board gelaufen |
| `phase2.bin` mit `EDGE_NET_PORT` | 108 996 Byte | `76c63bae9165fd9625298c3fce5fd8fa77c26949096c046485883d9ff219db73` | neu, nie auf dem Board gelaufen |
| Flash auf dem Board | 1 MiB | `5b1c0705…` | unberührt |

Mit ausgeschaltetem Netz-Port baut `phase2.elf` bytegleich wie vorher (geprüft in vier Varianten gegen `61ee41e`).

Die Abbilder liegen nicht im Repository. Sie lassen sich mit der Toolchain 10.3.1 bytegleich bauen. **Jede Änderung am Treiber ändert die Prüfsumme und macht eine Freigabe ungültig.**

## Gate G-B: Dateien des Herstellers

Das Gate bleibt **offen**. Der Hersteller hat keinen Lizenztext geliefert.

| Datei | Größe | SHA-256 |
|---|---|---|
| Firmware des WLAN-Chips | 213 732 Byte | `bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f` |
| NVRAM von MXCHIP | 1 066 Byte | `e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4` |

1. Beide Dateien bleiben **strikt außerhalb des Repositorys**, auch als Auszug, Array, Testdatei oder Protokoll.
2. Sie werden nicht ausgeliefert, auch nicht in einem Abbild.
3. Vor jeder Verwendung wird die Prüfsumme verglichen. Bei Abweichung: Abbruch.
4. Jeder Lauf auf dem Board braucht eine neue Lizenz- **und** SWD-Freigabe. Die Freigaben für A bis D sind verbraucht.
5. Die Tests verwenden stattdessen Zufallsbytes.

**Folge:** Solange G-B offen ist, kann kein Gerät mit WLAN ausgeliefert werden.

## Was fehlt

**Nur mit Board-Lauf zu klären.** Alle Läufe sind zurückgestellt, keiner ist freigegeben.

- **`[UNBEKANNT]` Wie die echte Firmware reagiert.** Belegt sind Start und drei Leseabfragen. Alles danach beruht auf NuttX und Annahmen: Antworten auf Land und Leistung vor dem Einschalten, Funk, Ereignisse beim Verbinden und Trennen, Vergabe des Sendeguthabens. Reihenfolge: erst E auswerten, dann F.
- **Strom beim Senden.** Nicht gemessen. Der Pi meldete zuletzt Unterspannung, `run.sh` startet dann nicht.
- **Antenne.** Nicht nachgewiesen.
- **Die neue Geräteseite:** SDIO mit DMA, Karteninterrupt, Flash aus dem RAM, 48-MHz-Takt für den Zufallsgenerator, Konsolenempfang, LED, Dauer der Prüfsumme über die Chipfirmware, Zeitverhalten der Hauptschleife.
- **Löschzeit der Flash-Sektoren** gegen die Watchdog-Frist von 2 s (Gate G-F).

**Auch nach einem Board-Lauf noch offen:**

- **Chipfirmware im Flash:** `phase2.elf` erwartet sie ab `0x08040000`. Kein Werkzeug schreibt sie dorthin, und das bräuchte eine Lizenz- und eine Flash-Freigabe. Ohne sie bleibt das Netz aus.
- **Out-of-Band-Meldung:** nicht angeschlossen, weil der Pin nicht belegt ist. Der Treiber fragt den Karteninterrupt ab und sieht alle 100 ms nach.

**Noch nicht geprüft:** ein echter MQTT-Broker. Der Test benutzt einen eigenen, einfachen Broker.

## Bekannte Schwächen

| Schwäche | Folge |
|---|---|
| Kein TLS (ADR-03) | Das Broker-Kennwort geht im Klartext durch das Netz, und das Gerät kann den Broker nicht prüfen. Nur im eigenen Netz einsetzen, mit einem Broker-Konto, das nur die Themen dieses Geräts schreiben darf |
| Konfiguration unverschlüsselt im Flash (ADR-07) | Wer das Board in der Hand hat, kann die Kennwörter auslesen |
| Nur WPA2 mit AES | kein WPA3, kein Firmennetz mit Benutzeranmeldung |
| Keine Suche nach doppelten Adressen | Eine falsch gewählte feste Adresse fällt nicht auf |

## Regeln, die weiter gelten

- Keine Zugangsdaten, Netznamen, vollständigen MAC-Adressen, internen Adressen, Dienstnamen oder PIDs im Repository. Zugangsdaten entstehen nur mit `firmware/tools/config_record.py` außerhalb des Repos oder später an der Konsole.
- Kein Zugriff über ST-LINK/SWD, kein Löschen, Schreiben oder Wiederherstellen des Flash ohne ausdrückliche Freigabe mit Ziel.
- Die beiden Hintergrunddienste auf dem Pi laufen ungestört weiter.

## Nächste Entscheidungen

| Entscheidung | Wer |
|---|---|
| Freigabe für Schritt E, Text in `SCHRITT_E.md` | Projektinhaber |
| Anfrage an MXCHIP zur Lizenz von Firmware und NVRAM | Projektinhaber |
| Lokale, nicht versionierte Dateien mit Zugangsdaten entfernen und Kennwörter wechseln, wie für das Projektende vorgemerkt | Projektinhaber |
| Veröffentlichen der lokalen Commits | Projektinhaber |
| Die beiden lwIP-Fehler an das lwIP-Projekt melden | Projektinhaber |
