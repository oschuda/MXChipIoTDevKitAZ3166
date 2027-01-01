# Schritt F: einmal mit dem WLAN verbinden, halten, trennen

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Schrittweise Inbetriebnahme des WLAN-Chips. Der Lauf am Board wurde nicht mehr gebraucht, weil der Netzbetrieb Funk und Anmeldung abdeckt ([Evidenzregister](../../../docs/evidenz.md), E-080 und E-090). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-16, **auf dem Host abgeschlossen. Auf dem Board nicht ausgeführt und nicht freigegeben.** Ein Board-Lauf ist erst nach Auswertung von Schritt E sinnvoll und braucht eine eigene Lizenz- und SWD-Freigabe.

**Ziel:** Drei Fragen am echten Chip beantworten:

1. Verbindet sich der Treiber mit einem WPA2-Netz, so wie im Simulator?
2. Hält die Verbindung kurze Zeit ohne eigenen Datenverkehr?
3. Lässt sie sich geordnet trennen und der Funk sicher abschalten?

**Nicht enthalten:** IP-Adresse, MQTT, eigene Datenrahmen, aktive Suche, Dauerbetrieb, Flash. Netz und MQTT sind nur auf dem Host geprüft (`../../host/README.md`, „Netzbetrieb“).

## Grenzen

| Punkt | Festlegung |
|---|---|
| **Land** | Pflichtfeld im Datensatz, ohne Vorgabe. Fehlt es, bleibt der Chip im Reset |
| **Sendeleistung** | Pflichtfeld im Datensatz. Der Treiber kürzt den Wert: höchstens 13,5 dBm in der EU, 10 dBm in anderen Ländern |
| **Funk eingeschaltet** | höchstens **30 s**, der Zeitgeber schaltet dann hart ab |
| **Verbinden** | ein Versuch, höchstens 15 s, danach 5 s halten |
| **Umfang** | ein Lauf, ein Chipstart, ein Upload, ein `UP`, 23 Anfragen |
| **Sendet** | Anders als E sendet F auf jeden Fall: Anmeldung, Schlüsselaustausch und Bestätigungen macht die Chip-Firmware selbst |

## Zugangsdaten

Der Datensatz ist derselbe, den Konsole und Flash-Speicher der Firmware verwenden (`firmware/app/config/edge_config.h`): 316 Byte (Fassung 2, seit der Knotenkennung `knoten` bei Offset 300) mit Kennung, Fassung, Zähler und Prüfsumme.

1. Auf dem Rechner, an dem das Board hängt, **außerhalb jedes Git-Repositorys**: `python3 firmware/tools/config_record.py <Ziel>`. Das Werkzeug fragt die Werte ab, Kennwörter unsichtbar. Es nimmt keine Werte als Argument an, gibt keine aus und setzt die Rechte auf 600.
2. `run.sh` bekommt die Datei über `CONFIG=<Ziel>`. Es prüft Ort, Länge, Rechte und Kennung und lädt sie nach `0x2003F800`. Eine Prüfsumme gibt es nicht aus, weil sie ein Merkmal des Kennworts wäre.
3. Das Testprogramm prüft den Datensatz, **bevor** es den Chip einschaltet, und löscht ihn danach sofort aus dem RAM. Benutzer und Kennwort des Brokers verwirft es ungenutzt.
4. Das WLAN-Kennwort verschwindet, sobald der Chip es angenommen hat, auch aus Sende- und Empfangspuffer. Am Ende werden alle Kopien gelöscht.
5. `run.sh` überschreibt zum Schluss das ganze RAM des STM32, auch nach einem Abbruch. Gelingt das nicht, meldet es das ausdrücklich.
6. **Danach die Datei löschen.**

Abbild, Protokoll und Repository enthalten keine Zugangsdaten. Das Protokoll nennt auch keinen Netznamen, keine MAC-Adresse und keine Länge von Kennwort oder Netzname.

**Was bleibt:** Die Datei liegt bis zum Löschen unverschlüsselt auf dem Rechner. Während des Laufs stehen die Werte im RAM. Wer SWD-Zugriff hat, kann sie lesen.

## Programm

| Punkt | Wert |
|---|---|
| Quelle, Linkerskript | `schritt_f.c`, `schritt_f.ld`. Gemeinsame Teile mit E: `funk.h`, `funk_bus.h` |
| Größe | 23 284 Byte |
| Abbildsumme | `0x1772D930` |
| ~~**SHA-256 `schritt_f.bin`** (Freigabestand)~~ | **VERALTET seit Fassung 2 (316 Byte, `722e798`):** `3975b07e302db1b7b123376291e65dd7b4796d377cc55b6a5ed24bf3517e8a93` (23 284 Byte, Abbildsumme `0x1772D930`). Nicht mehr gültig, nicht gelöscht |
| SHA-256 `schritt_f.bin`, Arbeitswert GCC 14.2.1 (CM4, 2026-12-23) | `1d65f62af91e8943296e3e1419a96891caf66ac6ee87f9e4d212443373da2c48` (23 336 Byte, Abbildsumme `0xF71F33D8`). **Ungeprüft, nicht freigegeben:** gebaut nur auf dem Host mit einer anderen Toolchain als der des früheren Freigabestands; kein Lauf am Board. Eine Freigabe braucht einen neuen Bau mit der freigegebenen Toolchain und eine neue Eintragung |

Bau: `sh tests/board/common/build.sh tests/board/fw_upload/schritt_f.c <Ordner> tests/board/fw_upload/schritt_f.ld`. Jede Änderung am Treiber oder an `edge_config.c` ändert die Prüfsumme und macht eine Freigabe ungültig.

| Bereich im RAM | Adresse | Größe |
|---|---|---|
| Programm, Daten, Stack | `0x20000000` | 40 KB |
| Chip-Firmware | `0x2000A000` | 212 KB reserviert |
| NVRAM | `0x2003F000` | 2 KB |
| Datensatz | `0x2003F800` | 2 KB |

## Ablauf

| Nr. | Inhalt | Anfragen |
|---|---|---|
| 1 | Prüfsummen von Firmware und NVRAM, Datensatz, Leistungsgrenze, Versorgung. Bei jedem Mangel bleibt der Chip im Reset | keine |
| 2 | Chipstart durch den Treiber wie in D | keine |
| 3 | Grundeinstellungen | 8 |
| 4 | Land und Leistung setzen und zurücklesen | 4 |
| 5 | **Zeitgeber starten, Funk ein**, Leistung noch einmal lesen, MAC-Adresse lesen und prüfen | 3 |
| 6 | Verbinden: WPA2-PSK mit AES, Kennwort, Netzname | 7 |
| 7 | 5 s halten, dann trennen | 1 |
| 8 | **PA9 low**, erst danach Ausgabe | keine |

### Zweite Sperre vor dem Bus (`gate_ok()`)

Unabhängig vom Treiber, wie in E. Nur die 23 Anfragen in dieser Reihenfolge gehen durch, jede höchstens zweimal (`country` lesen: sechsmal). Jedes Byte muss stimmen. Land, Leistung, Netzname und Kennwort müssen dem Datensatz gleichen. Jeder andere Befehl und jeder Datenrahmen beendet den Lauf mit `GESPERRT`.

## Abbruchregeln

1. Der erste Fehler beendet den Lauf, **PA9 geht sofort auf low**. Das gilt auch für jeden Busfehler, einen Verbindungsverlust in der Haltezeit, zwei Messungen unter 3,0 V, den Ablauf der 30 s und einen Absturz.
2. Kein zweiter Verbindungsversuch in einem Lauf.
3. Scheitert das Verbinden, nennt die Ausgabe den Grund: Netz nicht gefunden, Netz lehnt ab, Schlüssel abgelehnt, Chip lehnt eine Einstellung ab, Verbindung verloren.
4. `run.sh` startet nicht ohne Freigabe, mit falschen Dateien, mit fehlendem oder unpassendem Datensatz, ohne laufende Hintergrunddienste oder bei Unterspannung am Pi.

## Erfolgskriterien

| Nr. | Prüfung | Bestanden, wenn |
|---|---|---|
| 1, 2 | Firmware und NVRAM | Prüfsummen richtig |
| 3, 4 | Datensatz, Leistung | vollständig und gültig, Grenze eingehalten |
| 5 | Versorgung vor dem Start | 3,1 bis 3,6 V |
| 6 | Start durch den Treiber | Firmware geladen, zurückgelesen, bereit |
| 7–9 | Grundeinstellungen, Land, Leistung | angenommen und vor `UP` bestätigt |
| 10, 11 | Funk ein, MAC-Adresse | Leistung weiter begrenzt, Adresse gültig |
| 12, 13 | **verbunden, gehalten** | innerhalb von 15 s, 5 s ohne Verlust |
| 14 | **getrennt** | Trennen angenommen |
| 15, 16 | Funkzeit, Versorgung | unter 30 s, PA9 low, nie unter 3,0 V |
| 17 | Zähler | ein Start, ein Upload, nichts gesperrt, kein Busfehler |

Dazu prüft `run.sh` wie bisher Flash und Dienste vorher und nachher.

## Prüfung auf dem Host

Alle Läufe am 2026-12-16, mit erfundenen Zugangsdaten und Zufallsbytes statt Firmware und NVRAM.

| Prüfung | Ergebnis |
|---|---|
| `tests/host/test_schritt_f.c`, ganzer Ablauf gegen den simulierten Chip | `-O2`: **13 795 bestanden, 0 fehlgeschlagen**. Mit ASan/UBSan (weniger Fehlerstellen): 6 379 / 0 |
| Was darin vorkommt | jeder Mangel im Datensatz; Fehlerstatus, verlorene Antwort, fremder Rahmen und 40 s Stillstand bei jeder Anfrage; Busfehler um `UP` und Join an jeder Stelle; falsches Kennwort, kein Netz, Ablehnung; Verlust in der Haltezeit |
| Nach **jedem** Lauf | Chip aus, kein weiterer Zugriff möglich, weder Kennwort noch Netzname noch MAC-Adresse im Speicher des Programms oder in der Ausgabe |
| Trockenlauf `run.sh` mit Attrappen | 21 Fälle für F und 15 für E wie erwartet |
| Gegenprobe | 16 eingebaute Fehler im Testprogramm, alle erkannt. Einer blieb zunächst unentdeckt, dafür ist ein Test ergänzt |

**Grenze `[UNBEKANNT]`:** Ereignisse, Reihenfolge und Zeiten beim Verbinden sind im Simulator eine Annahme nach NuttX. Ob die echte Firmware sich so verhält, zeigt erst ein Board-Lauf.

## Textvorschlag für die Freigabe

**Entwurf, nicht erteilt.** Vorher Schritt E auswerten. Ändert sich dadurch der Treiber, gilt die Prüfsumme nicht mehr.

> Freigabe für **einen** Lauf von Schritt F aus `tests/board/fw_upload/SCHRITT_F.md` auf dem AZ3166 über ST-LINK/SWD, nur im RAM, mit dem Programm `schritt_f.bin` (23 284 Byte), SHA-256 `3975b07e302db1b7b123376291e65dd7b4796d377cc55b6a5ed24bf3517e8a93`.
>
> **Lizenz für diesen Lauf:** Die WLAN-Firmware (213 732 Byte, SHA-256 `bdda2ad3…`) und das NVRAM von MXCHIP (1 066 Byte, SHA-256 `e2fca9d5…`) dürfen außerhalb des Repos bereitgestellt, in den BCM43362 geladen und dort mit eingeschaltetem Funk ausgeführt werden. Keine Weitergabe; G-B bleibt für Repository und Auslieferung bestehen.
>
> **Funk:** Land `<Land>`, Sendeleistung höchstens `<Wert>` dBm, eine Anmeldung an meinem eigenen WLAN, Funk höchstens 30 s eingeschaltet.
>
> **Zugangsdaten:** Ich lege den Datensatz selbst mit `config_record.py` außerhalb des Repos an und lösche ihn nach dem Lauf.
>
> **Restrisiko:** Mir ist bekannt, dass der Strom beim Senden nicht gemessen ist und niemand vor Ort eingreifen kann. Ich akzeptiere das für diesen einen Lauf.
>
> Flash nur lesen. Kein Löschen, Schreiben oder Restore.
