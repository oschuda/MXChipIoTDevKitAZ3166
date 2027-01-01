# Plan: Weitergebbare Chip-Firmware und eigene WPA2-Anmeldung

> **Vermerk 2027-01-01:** Der Plan ist bis Stufe B4 umgesetzt (Firmware 0.8.0 bis 0.10.0). Die Dauerprüfung erfolgte mit 0.13.0: 11 Stunden unter Last mit Weg B, siehe [modbus.md](modbus.md). Mit Weg A gibt es nur eine Laststunde. Stufe B5 ist nicht begonnen und nur bei Bedarf vorgesehen.

Stand 2026-12-30. Status: **Reihenfolge freigegeben am 2026-12-30** (8-Stunden-Lauf, Teil A, Teil B). Am selben Abend auch die Freigaben für Teil A und Teil B im Voraus erteilt (Boardzugriffe in A2, A4 und B4, Testwerkzeuge in B2). Die Bedingungen zwischen den Stufen gelten unverändert: Ist eine nicht erfüllt, wird angehalten. Nicht umfasst ist Stufe B5. Grundlage ist Firmware 0.7.2.

> **Kurzfassung:** Die Suche nach Vorarbeiten hat den Plan geändert. Für das EMW3166 gibt es eine Chip-Firmware in einer Bibliothek von Mbed OS, deren Lizenz die Weitergabe der unveränderten Bibliothek erlaubt. Die passenden Kalibrierdaten liegen ab Werk im Flash des Boards und müssen nicht mitgeliefert werden. Das Projekt wird damit voraussichtlich **ohne** WPA2-Umbau weitergebbar (Teil A). Die eigene WPA2-Anmeldung folgt danach als eigener Schritt (Teil B) und wird gegen Referenzen getestet.

Marken wie im übrigen Projekt: `[BEWIESEN]`, `[PLAUSIBEL]`, `[UNBEKANNT]`.

## 1. Ziel

Das AZ3166-Projekt soll sich an andere weitergeben lassen, ohne dass eine Datei mit ungeklärter Lizenz beiliegt.

| Baustein | heute | nach Teil A | nach Teil B |
|---|---|---|---|
| Treiber auf dem STM32 | eigener Code, MIT | unverändert | unverändert |
| Firmware im WLAN-Chip | `43362A2`, 5.90.230.38, Lizenz ungeklärt | 5.90.230.24 aus Mbed OS, externer Bezug | unverändert |
| Kalibrierdaten (NVRAM) | Datei von MXCHIP, als proprietär gekennzeichnet | aus dem Werksbestand des jeweiligen Boards gelesen, **nicht mitgeliefert** | unverändert |
| WPA2-Anmeldung | im Chip | im Chip | **eigener Code auf dem STM32** |

**Grundsatz (Vorgabe):** Was sich selbst schreiben lässt, schreiben wir selbst und testen es gegen eine unabhängige Referenz. Das betrifft Treiber, WPA2-Anmeldung, Krypto und Werkzeuge. Nicht selbst schreiben lassen sich die Firmware im Chip (keine Unterlagen zum Funkteil) und die Kalibrierwerte (Messwerte des Moduls, nur im HF-Labor zu ermitteln).

**Nicht Teil des Plans:** WPA3, geschützte Verwaltungsrahmen (PMF), TKIP, eigene Chip-Firmware, Funkzulassung.

**Lohnt sich das?** Für den privaten Betrieb mit HomeSphere nicht: Dort reicht 0.7.2, sobald der 8-Stunden-Lauf bestanden ist. Der Umbau lohnt sich nur, wenn das Projekt für das AZ3166 an andere weitergegeben wird. Für ein verkauftes Gerät ist ein vorzertifiziertes Funkmodul (z. B. ESP32) der bessere Weg, siehe Abschnitt 6.

## 2. Was gesichert ist

| Aussage | Marke | Beleg |
|---|---|---|
| Chip-Firmware 5.90.230.24 aus Mbed OS passt samt Kalibrierdaten in den Flash-Bereich (262 144 Byte) und in das RAM des Chips (245 760 Byte) | `[BEWIESEN]` (Rechnung) | 215 312 + 1 066 Byte |
| Die Kalibrierdaten liegen im Werksinhalt unseres Boards in Sektor 8 | `[BEWIESEN]` | Vergleich mit der Originalsicherung |
| Rückfallweg: `cyfmac43362-sdio.bin` gehört zum offiziellen Paket linux-firmware: 202 623 Byte, SHA-256 `24e9c2eb18628f855e8d9453cdef2cf66ba06ee0dcfa9c664adce144e7ca2c5f` | `[BEWIESEN]` | geladen und geprüft 2026-12-30 |
| `LICENCE.cypress` erlaubt Vervielfältigung und Verteilung in Binärform, „solely for use in connection with Cypress integrated circuit products“. Ändern und Zurückentwickeln sind verboten | `[BEWIESEN]` (Text) | `WHENCE` und Lizenztext |
| Kennung der Datei aus linux-firmware: `43362a2-roml/sdio-g-cdc-11n-p2p-pno-nosupwpa`: gleicher Chip, gleicher Protokollstil (CDC), **ohne WPA2-Anmeldung** | `[BEWIESEN]` (Kennung) | Versionstext in der Datei |
| Die Datei aus linux-firmware passt in den vorhandenen Flash-Bereich (Sektoren 6 und 7) und in das RAM des Chips | `[BEWIESEN]` (Rechnung) | 202 623 < 213 732 Byte |
| Linux betreibt den Chip so: Anmeldung auf dem Host, Schlüssel per `wsec_key` an den Chip | `[BEWIESEN]` (Quelltext) | `brcmfmac`, v6.6, ISC-Lizenz, nur gelesen |
| Der Kryptoteil braucht rund 1,8 KB Programm und 0,5 KB RAM (`-Os`) | `[BEWIESEN]` für einen Versuch | Cortex-M4-Übersetzung; PBKDF2 und Key Unwrap rechnen je ein bekanntes Prüfbeispiel richtig |
| Frei bis zur Grenze von 131 072 Byte: 8 528 Byte | `[BEWIESEN]` | 0.7.2 hat 122 544 Byte |
| Reserve: Nur lwIP mit `-Os` statt `-O3` übersetzt (23 Dateien) spart im fertigen Abbild 14 680 Byte | `[BEWIESEN]` (Größe), Verhalten am Board ungeprüft | Probe-Build 2026-12-30: 122 480 → 107 800 Byte |
| Bereits im Abbild: SHA-256 und Hardware-Zufall. Nicht vorhanden: SHA-1, HMAC, AES | `[BEWIESEN]` | Symboltabelle von 0.7.2 |
| Für den BCM43362 führt linux-firmware keine eigene Datei mit Regulierungsdaten (CLM) | `[BEWIESEN]` | `WHENCE` |
| Die Sende- und Kanaltabellen stecken daher in der Chip-Firmware und können von 5.90.230.38 abweichen | `[PLAUSIBEL]` | Folgerung, Prüfung in Stufe A2 |
| Eine Sicherung des heutigen Chip-Bereichs liegt vor. Firmware und Kalibrierdaten darin haben die erwarteten Prüfsummen | `[BEWIESEN]` | geprüft 2026-12-30, 262 144 Byte auf dem CM4 |
| Eine der beiden Dateien läuft auf dem EMW3166 des AZ3166 | `[UNBEKANNT]` | erst am Board prüfbar |

### Byte-Budget

| Posten | Byte | Marke |
|---|---|---|
| Grenze (Sektoren 0 bis 4) | 131 072 | selbst gesetzt: In Sektor 5 liegen noch Herstellerdaten |
| Firmware 0.7.2 | 122 544 | gemessen |
| **frei** | **8 528** | gemessen |
| Krypto (SHA-1, HMAC, PBKDF2, PRF, AES-Entschlüsselung, Key Unwrap) | 1 781 | gemessen am Versuch |
| Aushandlung, Einbau, Texte | etwa 2 500 bis 3 500 | **geschätzt** |
| **bleibt ohne weitere Maßnahme** | **etwa 3 200 bis 4 200** | geschätzt |
| **bleibt mit lwIP auf `-Os`** | **etwa 18 000** | aus gemessener Einsparung |

- Der Bedarf ist kleiner als bei einem üblichen Supplicant, weil AES-CCM für die Daten in der Hardware des Chips bleibt und TKIP, WPA3, EAP-Verfahren und Zertifikate entfallen.
- 8 KB reichen voraussichtlich, aber mit wenig Luft. Deshalb entscheidet ein festes Tor (Stufe B3) und nicht die Schätzung.
- Der STM32F412RG hat 1 MB Flash. Die nächste harte Grenze ist der Chip-Bereich ab `0x08040000` (262 144 Byte). Sektor 5 ließe sich freigeben, das wäre aber eine eigene Entscheidung.
- Einen Bootloader oder Wiederherstellungsbereich gibt es nicht. Wiederhergestellt wird über ST-LINK, dafür muss kein Platz frei bleiben.

## 3. Lizenz und Kalibrierdaten: was andere Projekte liefern

| Quelle | Inhalt | Ergebnis |
|---|---|---|
| **Mbed OS**, `TARGET_WICED`, Ziel `WIO_EMW3166` | Chip-Firmware `43362A2`, Version 5.90.230.24, 215 312 Byte, SHA-256 `bf861ab4a3fcae44…` | **Verwendbar.** Permissive Binary License 1.0, 2018 von Arm eingebracht. Weitergabe in Binärform erlaubt, **ohne** Beschränkung auf Cypress-Chips `[BEWIESEN]` (Lizenztext) |
| dieselbe Bibliothek | Kalibrierdaten, 965 Byte | **Nicht verwenden.** Es sind die Werte des Broadcom-Referenzboards WCD4, nicht die des EMW3166. 13 Funkwerte weichen ab, darunter Leistungskurve und Antennenschalter `[BEWIESEN]` (Vergleich) |
| **MXCHIP-for-WICED**, `EMW3166` | Kalibrierdaten | Gleiche Werte wie heute, aber als „unpublished proprietary“ gekennzeichnet. Nicht mitliefern `[BEWIESEN]` |
| **Werksinhalt des AZ3166** | Kalibrierdaten bei `0x080942AA`, Sektor 8, 1 066 Byte | **Byte für Byte gleich** mit den heute benutzten `[BEWIESEN]` für unser Board (Originalsicherung) |
| **linux-firmware** | Chip-Firmware 5.90.254 ohne WPA2-Anmeldung | Rückfallweg, Lizenz auf Cypress-Produkte beschränkt |
| Kalibrierdaten in linux-firmware | Cubietruck, WC121 und andere | andere Platinen, nicht verwenden |

**Lösung für die Chip-Firmware:** die Fassung aus Mbed OS. Sie stammt aus derselben Versionsreihe wie die heutige. Der Mbed-Treiber schaltet ihre eingebaute WPA2-Anmeldung über `sup_wpa` ein, also genau wie unserer. Dass sie auf unserem Board läuft, ist `[PLAUSIBEL]` und wird in Stufe A2 geprüft.

**Lösung für die Kalibrierdaten:** Unsere Firmware sucht sie im Werksbestand des Boards und nimmt sie nur bei passender Prüfsumme an. Wir verteilen sie nicht, der Besitzer nutzt die Daten, die mit dem Gerät gekommen sind.

- Unsere Werkzeuge beschreiben Sektor 8 nicht. Ob der Bereich auf dem heutigen Board noch unverändert ist, wird vorher nur lesend geprüft.
- Andere Lieferungen oder früher aktualisierte Boards können einen anderen Werksinhalt haben `[UNBEKANNT]`, denn es gibt nur ein Testboard.
- Werden keine passenden Daten gefunden, bleibt der Funk aus und `status` nennt den Grund. Dann kann der Empfänger die Datei selbst aus der öffentlichen Quelle von MXCHIP laden, MXFlash prüft die Prüfsumme und setzt den Bereich lokal zusammen.

**Offen bleibt rechtlich:**

- Die Lizenz verlangt Weitergabe „ohne Änderung“ und verbietet Zurückentwickeln. Damit wir auf der sicheren Seite sind, liefern wir die **unveränderte Bibliotheksdatei** samt Lizenztext. MXFlash entnimmt die Chip-Firmware erst auf dem Rechner des Empfängers.
- Ob Arm die Rechte in vollem Umfang weitergeben durfte, können wir nicht prüfen. Das README nennt „Cypress WICED SDK … released under Permissive Binary License“.
- Dies ist keine Rechtsberatung. Vor einem Verkauf bleibt eine fachkundige Prüfung nötig.

**Stand je Bestandteil:**

| Bestandteil | Weitergabe kostenlos | Verkauf |
|---|---|---|
| Eigener Code (MIT) | frei | frei |
| Bibliothek von Mbed OS, unverändert, mit Lizenztext | nach Lizenztext erlaubt, wird trotzdem nicht beigelegt | vorher prüfen lassen |
| Daraus entnommene Chip-Firmware | nicht ausdrücklich geregelt `[UNBEKANNT]`, wird nicht weitergegeben | vorher prüfen lassen |
| Kalibrierdaten | werden nicht mitgeliefert | werden nicht mitgeliefert, Nutzung vorher prüfen lassen |
| Heutige Chip-Firmware 5.90.230.38 | **blockiert** | **blockiert** |
| Regulierungsdaten (CLM) | keine eigene Datei gefunden | keine eigene Datei gefunden |

## 4. Eigene WPA2-Anmeldung im Überblick (Teil B)

```
WLAN-Kennwort ──► PMK (einmal, etwa 2 s Rechenzeit, in kleinen Stücken)
                    │
Chip: Netz suchen, verbinden ──► Router schickt Nachricht 1
                    │
STM32: Nachricht 1 prüfen ► Schlüssel ableiten ► Nachricht 2
       Nachricht 3 prüfen ► Gruppenschlüssel auspacken ► Nachricht 4
                    │
Schlüssel per "wsec_key" in den Chip ──► verbunden, DHCP startet
                    │
im Betrieb: Router erneuert den Gruppenschlüssel ► prüfen, antworten, setzen
```

Verschlüsselt werden die Daten weiterhin von der Hardware im Chip. Auf dem STM32 läuft nur die Aushandlung.

### Neue Dateien

| Datei | Inhalt |
|---|---|
| `firmware/sys/sys_sha1.c/.h` | SHA-1, HMAC-SHA1, PBKDF2 in Teilschritten, Schlüsselableitung (PRF) |
| `firmware/sys/sys_aes.c/.h` | AES-128-Entschlüsselung, Key Unwrap nach RFC 3394 |
| `firmware/drivers/bcm43362/wpa2.c/.h` | Zustandsautomat der Aushandlung. Kennt weder Bus noch Chip: bekommt Rahmen, liefert Rahmen und Schlüssel. Dadurch vollständig am Host prüfbar |

### Geänderte Dateien

| Datei | Änderung |
|---|---|
| `bcm_drv.c/.h` | Beim Join Anmeldung im Chip abschalten, Netzbeschreibung `wpaie` setzen, kein `J_PMK` mehr. EAPOL-Rahmen (Typ `0x888E`) auch während des Join annehmen und senden. Schlüssel setzen. „Verbunden“ erst, wenn beide Schlüssel im Chip sind |
| `sys_netapp.c`, `phase2_main.cpp` | Zufallsgenerator an `wpa2` anbinden, Statuszeile `WPA2:` |
| `tests/host/chip_sim`, `build.sh`, `gegenprobe_sys.py` | Simulierter Router mit echter WPA2-Aushandlung, neue Tests |

### Festlegungen

1. **Am Ende gibt es einen Anmeldeweg.** Im Abbild für die Auslieferung steckt nur die eigene Anmeldung. Für den Vergleich am Board bleibt die Version aus Teil A der Bezugspunkt und zugleich die Rückfallversion.
2. **Der PMK wird vor dem Verbinden berechnet**, denn der Router wartet nur kurz auf Nachricht 2. Der Prozessor läuft mit 16 MHz. 16 384 Rechenblöcke dauern geschätzt 1,5 bis 2,6 s `[PLAUSIBEL]`. Deshalb rechnet jeder Schritt der Hauptschleife nur wenige Runden (Ziel: unter 5 ms). Das Ergebnis bleibt bis zur nächsten Änderung der WLAN-Daten im RAM. Wiederverbinden kostet dann nichts.
3. **Nur WPA2-PSK mit AES (CCMP).** Router im Mischbetrieb mit TKIP als Gruppenschlüssel werden mit klarer Meldung abgelehnt.
4. **Texte in `status` bleiben, wie sie sind**, weil MXFlash sie auswertet. `WPA2:` kommt als neue Zeile dazu.
5. **Register, Topics und Konfigurationssatz ändern sich nicht.** HomeSphere merkt vom Umbau nichts.

### Warum sich Teil B trotzdem lohnt

- Die Anmeldung im Chip lässt sich weder prüfen noch aktualisieren. Ob 5.90.230.24 oder 5.90.230.38 gegen den KRACK-Angriff von 2017 geschützt ist, ist `[UNBEKANNT]`.
- Mit eigener Anmeldung ließe sich auch die Chip-Firmware aus linux-firmware von 2019 einsetzen.
- Er kostet Speicher und bringt neue Risiken. Deshalb kommt er erst, wenn Teil A stabil läuft.

### Sicherheitsregeln für die Anmeldung

Fehler wären hier Sicherheitslücken. Jede Regel bekommt deshalb einen eigenen Test und eine Gegenprobe:

- Prüfsumme (MIC) jeder Nachricht ab Nummer 3 prüfen, Vergleich ohne vorzeitigen Abbruch.
- Wiederholungszähler muss steigen, alte Nachrichten verwerfen.
- **Wiederholte Nachricht 3 beantworten, den Schlüssel aber nicht neu setzen** (Schutz gegen KRACK). Dasselbe gilt für den Gruppenschlüssel.
- Zufallszahl nur aus dem geprüften Hardware-Generator. Liefert er nicht, gibt es keine Verbindung.
- Rahmen nur vom verbundenen Router annehmen, alle Längen vor dem Lesen prüfen.
- Netzbeschreibung in Nachricht 3 muss AES verlangen (Schutz gegen Herabstufung).
- Bis zum gesetzten Schlüssel geht außer EAPOL nichts hinein oder hinaus.
- Schlüssel nach Gebrauch und beim Trennen löschen, nie in Ausgaben oder Protokolle schreiben.

## 5. Ablauf in Stufen

Jede Stufe endet mit einem prüfbaren Ergebnis. Bei „Freigabe“ warte ich auf deine ausdrückliche Zustimmung.

### Teil A: Weitergebbar machen

#### Stufe 0: Ausgangslage sichern

- 8-Stunden-Lauf mit 0.7.2 abschließen. Gestartet am 2026-12-30 um 19:27 Uhr. Nach 4,9 Stunden durch Ausschalten des PCs unterbrochen, bis dahin ohne Ausfall, gewertet als bestanden (2026-12-31, siehe [modbus.md](modbus.md)). Die Fortsetzung wurde am 2026-12-31 auf Wunsch beendet: Zuerst kommen Teil A und B, der 8-Stunden-Lauf folgt am Ende.
- Nachweis: Protokoll über volle 8 Stunden, getrennt nach WLAN-Ausfällen, gescheiterten Verbindungsversuchen und Modbus-Fehlern.
- MXFlash mit 0.7.2 bauen. Damit gibt es eine fertige Rückfallversion.
- ADR-08 ergänzen: Chip-Firmware aus Mbed OS mit Herkunft, Lizenz und Prüfsumme, dazu der Weg für die Kalibrierdaten. Bibliothek und entnommene Datei liegen nicht im Repository, siehe [chip-firmware-extern.md](compliance/chip-firmware-extern.md).

**Ergebnis:** bekannte, wiederherstellbare Grundlage.

#### Stufe A1: Werkzeuge und Suche nach den Kalibrierdaten (nur Host)

- `sys_blob`: die neue Chip-Firmware mit Länge und SHA-256 zulassen. Enthält der Bereich keine Kalibrierdaten, durchsucht die Firmware die übrigen Sektoren und prüft die Prüfsumme. Statuszeile nennt die Herkunft.
- Eigenes Werkzeug, das die Chip-Firmware aus der unveränderten Bibliotheksdatei entnimmt.
- Tests: Werksabbild als Eingabe (nur lokal, nie im Repository), verschobene, beschädigte, doppelte und fehlende Daten, jeweils mit Gegenprobe.

**Weiter, wenn:** die Suche in der Originalsicherung genau die bekannten 1 066 Byte findet und sonst nichts annimmt.

**Ergebnis (2026-12-31): bestanden, nur Host.** Firmware 0.8.0. Aus der echten Bibliothek entsteht die Chip-Firmware mit der erwarteten Prüfsumme. Die Suche in der Originalsicherung findet genau eine Stelle, `0x080942AA`. Mit einem gekippten Bit oder leerem Sektor 8 lehnt sie ab. Der heutige Chip-Bereich wird weiter angenommen. Am Board ist davon noch nichts geprüft.

#### Stufe A2: Neue Chip-Firmware am Board · **Freigabe 1**

1. Nur lesen: Sektor 8 mit der Originalsicherung vergleichen, ebenso den heutigen Chip-Bereich mit seiner Sicherung.
2. Schreibweg festlegen. Vorhanden ist `tools/write-blob-area.sh` (OpenOCD), dafür muss das Board voraussichtlich an den CM4.
3. **Abfragemodus:** SDIO-Start, Laden und Rücklesen, Version und Adresse. Funk bleibt aus.
4. **Suchmodus:** einmal passiv suchen, kein Senden.
5. Land und Sendeleistung setzen und zurücklesen, Kanalliste mit der alten Fassung vergleichen. **Bestätigt der Chip die Begrenzung nicht, bleibt der Funk aus.**
6. Verbinden, falsches Kennwort, Router aus und ein.

**Rückweg:** alten Bereich und 0.7.2 zurückspielen, beides liegt geprüft vor.

**Ergebnis (2026-12-31): bestanden bis auf den Router-Versuch.** Board am PC, aufgespielt über das USB-Laufwerk des ST-LINK. Geprüft mit eigenen Prüffassungen ([tests/board/chipdaten](../tests/board/chipdaten/README.md)), danach mit Firmware 0.8.0.

| Prüfung | alt, 5.90.230.38 | neu, 5.90.230.24 |
|---|---|---|
| Sektoren 5, 8, 9 gleich der Originalsicherung | ja | ja, auch nach dem Schreiben |
| Kalibrierdaten | Chip-Bereich | **Werksbestand, `0x080942AA`** |
| Start, Zurücklesen, Funk danach aus | ja, 536 ms | ja, 541 ms |
| Land `DE` und Leistungsgrenze bestätigt | ja | ja |
| Kanalliste | 1 bis 13 | 1 bis 13 |
| passive Suche, stärkstes Signal | −39 dBm | −40 dBm |
| richtiges Kennwort | 3 von 3, rund 3 s | 3 von 3, rund 3 s |
| falsches Kennwort abgelehnt, mit Grund | 3 von 3 | 3 von 3 abgelehnt, Grund in 2 von 3 |
| SDIO-Fehler | 0 | 0 |

- Firmware 0.8.0 verbindet sich mit der neuen Fassung, MQTT und Modbus liefern Werte. Die Konfiguration blieb erhalten `[BEWIESEN]`.
- **Offen:** Einmal nannte die neue Fassung bei falschem Kennwort keinen Grund, der Versuch endete nach 25 s durch Zeitablauf. Bei drei Versuchen ist das kein belegter Unterschied.
- Beide Fassungen melden den Funk nach dem Setzen von Land und Leistung schon vor dem Einschaltbefehl als an. Der Suchmodus des Treibers bricht deshalb am Board ab. Der Netzbetrieb fragt diesen Wert an dieser Stelle nicht ab.
- Router aus und ein ist nicht geprüft.

#### Stufe A3: Dauerprüfung

- Eine Stunde Last. Der 8-Stunden-Lauf folgt erst nach Teil B in Stufe B6 (Entscheidung vom 2026-12-31).

**Ergebnis (2026-12-31): bestanden.** Firmware 0.8.0 mit Chip-Firmware 5.90.230.24, 1,0 h Last mit zwei Modbus-Gegenstellen und MQTT `[BEWIESEN]`:

| Messwert | 0.8.0, 1 h Last | 0.7.2, 8 h (davon 4,9 h Last) |
|---|---|---|
| WLAN-Ausfälle, Abmeldungen | 0, 0 | 0, 0 |
| Lücken bei den Messwerten | keine | längster Abstand 3,2 s |
| Modbus-Fehler, längste Antwort | 0 von 7 200, 163 ms | längste 227 ms |
| Netzpuffer, Höchststand | 1 848 von 8 192 Byte | 1 848 Byte |
| SDIO-Fehler | 0 | – |
- 5.90.230.24 ist **älter** als die heutige Fassung. Fehler, die dazwischen behoben wurden, können wieder auftreten.

**Bestanden, wenn:** nicht schlechter als 0.7.2.

#### Stufe A4: Weitergabe · **Freigabe 2** für den Versuch am Board

- MXFlash bekommt „Board vollständig einrichten“: ein Abbild aus eigener Firmware und Chip-Firmware für die Sektoren 0 bis 7, lokal zusammengesetzt. Sektor 8 (Kalibrierdaten) sowie 10 und 11 (Einstellungen) bleiben dabei unberührt.
- Sektor 5 wird überschrieben. Vorher klären, ob dort bei anderen Boards Kalibrierdaten liegen könnten.
- Gegenprobe am Board: Werksabbild herstellen, dann nur mit MXFlash einrichten. Das entspricht dem Weg eines Empfängers.
- Bibliotheksdatei, Lizenztext und Herkunftsangabe liegen dem Installer bei, als Fremdbestandteil gekennzeichnet. `THIRD-PARTY-NOTICES`, Hilfe, README und Changelog nachziehen.

**Ergebnis:** Installer, dem keine Datei mit ungeklärter Lizenz beiliegt.

**Stand (2026-12-31): umgesetzt in MXFlash 0.11.0, am Board geprüft bis auf den Weg vom Werkszustand.**

- MXFlash entnimmt die Chip-Firmware aus der beiliegenden Bibliothek, prüft beide Prüfsummen und setzt das Abbild (512 KB) zusammen. Der Chip-Bereich ist bytegleich mit dem aus `tools/blob_area.py` `[BEWIESEN]`.
- Aufgespielt mit dem Programmteil von MXFlash: Das Board startet mit 0.8.0, findet die Kalibrierdaten im Werksbestand, verbindet sich, die Einstellungen sind erhalten `[BEWIESEN]`.
- **Nicht geprüft:** der Weg vom Werksabbild. Er löscht die Zugangsdaten, und die liegen nur auf dem Board. Dafür muss jemand sie danach neu eintragen.
- **Sektor 5:** Beim Testboard liegen dort keine Kalibrierdaten. Bei anderen Boards ist das `[UNBEKANNT]`. Der Hersteller schreibt sie an eine feste Stelle seiner Firmware, deshalb ist es unwahrscheinlich.

#### Stufe A5: Chip-Firmware aus dem Werksbestand des externen Flash · geprüft am 2026-12-31

**Ergebnis: bestanden.** Im externen Flash des Testboards liegt ab Werk die Chip-Firmware 5.90.230.10. Sie läuft mit unserem Treiber und der eigenen WPA2-Anmeldung. Damit ist ein Weg offen, bei dem **keine** Chip-Firmware weitergegeben wird. In 0.9.0 ist er **nicht** enthalten, geprüft wurde nur mit einer Testfassung.

| Merkmal | Wert |
|---|---|
| Lage | externer QSPI-Flash, ab `0x2000`, eingeblendet ab `0x90002000`, nur gelesen |
| Länge | 208 660 Byte |
| SHA-256 | `390cf25532da2549e6d013432b86eed4e07b10e817f6bdb972001b6657ef54ee` |
| Version | 5.90.230.10 vom 10.09.2014 |

**Stufe 1, Funk aus:** Prüfsumme richtig, Land `DE` und die Leistungsgrenzen 1, 9, 10 und 13 dBm gesetzt und genau so zurückgelesen, 0 SDIO-Fehler.

**Stufe 2, Funk an, 1 Stunde Last:**

| Kriterium | Gefordert | Gemessen |
|---|---|---|
| Ausfälle des WLAN-Chips | 0 | 0 |
| SDIO-Fehler | 0 | 0 |
| Wartezeit auf DAT0 | deutlich unter 1 ms | höchstens 82 µs |
| Lücken in den Messwerten | keine über 30 s | größter Abstand 3,1 s, 1 212 Messwerte |
| Modbus, zwei Gegenstellen | fehlerfrei | 7 200 Anfragen, 0 Fehler |
| WPA2 | funktioniert | Nachricht 1: 4,96 ms, Nachricht 3: 9,34 ms, wie mit 5.90.230.24 |

**Auffällig, ohne Folgen:** Die Kennung `FWID` im Versionstext schwankt von Start zu Start um einzelne Bits. Im Abbild steht an ihrer Stelle 0, die Chip-Firmware schreibt den Wert erst beim Start. Bei 5.90.230.24 kam das auch vor. Die Ursache ist `[UNBEKANNT]`. Zur Erkennung taugt nur die SHA-256-Prüfsumme.

**Bedingungen für den Einbau:**
- Zugelassen ist nur die Prüfsumme oben. Stimmt sie nicht, bleibt der Funk aus, und die Konsole nennt den Grund.
- Der externe Flash wird nie beschrieben.
- Eine Chip-Firmware im internen Bereich ab `0x08040000` geht vor.

**Grenzen:** Eine Stunde an einem Board ersetzt keinen Dauerlauf. Ob andere Boards denselben Werksbestand haben, ist `[UNBEKANNT]`. Für Boards ohne ihn bleibt der externe Bezug der Bibliothek von Mbed OS nötig, mit Prüfsumme in MXFlash.

#### Stufe A6: Einbau in Firmware 0.10.0 · geprüft am 2026-12-31

Das Board sucht die Chip-Firmware in fester Reihenfolge:

| Chip-Bereich ab `0x08040000` | Verhalten |
|---|---|
| zugelassene Chip-Firmware mit Kopf `WBLB` | wird benutzt (**Weg B**), der externe Flash wird nicht gefragt |
| leer oder Werksinhalt ohne Kopf | externer Flash, nur 5.90.230.10 mit der Prüfsumme aus Stufe A5 (**Weg A**) |
| Kopf `WBLB`, aber Inhalt beschädigt | Funk bleibt aus, kein stiller Ersatz durch Weg A |
| leer, und im externen Flash passt nichts | Funk bleibt aus. **Rückfall auf Weg B:** zugelassene Chip-Firmware aufspielen |

Weg B bleibt damit vollständig erhalten. `status` zeigt den benutzten Weg: Bei Weg A steht in der Zeile `Chipfirmware:` der Zusatz „externer Flash“.

**1 Stunde Last am Board** mit neuem Displaytreiber und lwIP `-Os`, zwei Modbus-Gegenstellen, MQTT und Konsole:

| Kriterium | Gefordert | Gemessen |
|---|---|---|
| Ausfälle des WLAN-Chips | 0 | 0 |
| SDIO-Fehler | 0 | 0 |
| Wartezeit auf DAT0 | deutlich unter 1 ms | höchstens 62 µs |
| Lücken in den Messwerten | keine über 30 s | größter Abstand 3,2 s, 1 214 Messwerte |
| Modbus | fehlerfrei | 7 200 Anfragen, 0 Fehler |

**Wie geprüft wurde:** Im Chip-Bereich des Testboards liegt 5.90.230.24. Für Weg A lief deshalb eine Testfassung (`EDGE_BLOB_EXT_TEST`), die diesen Bereich übergeht. Nach der Laststunde wurde die Auswahl der Chip-Firmware für die Tests umgebaut. Diese überarbeitete Fassung lief am Board mit Weg A rund eine Minute und mit Weg B 11 Minuten, davon 5 Minuten unter Last mit 600 Modbus-Anfragen: 0 Fehler, größter Abstand der Messwerte 3,1 s. Die Anzeige und ein Testbild mit allen leicht verwechselbaren Zeichen hat der Projektinhaber am Display abgenommen.

**Erledigt am 2027-01-01:** der ungestörte lange Lauf auf dem endgültigen Abbild (0.13.0, Weg B). **Offen:** Ein Board mit wirklich leerem Chip-Bereich wurde nicht geprüft.

### Teil B: Eigene WPA2-Anmeldung

**Teil B beginnt erst, wenn beides erfüllt ist:**

1. Teil A ist auf der Hardware belegt: Stufen A2 und A3 bestanden, Ergebnis dokumentiert.
2. Das lwIP-Budget steht fest: Die Größe ist mit der Firmware aus Teil A neu gemessen, und es ist entschieden, ob lwIP auf `-Os` umgestellt wird. Falls ja, ist das als eigene Version am Board unter Last geprüft.

#### Stufe B1: Kryptobausteine (nur Host)

- SHA-1, HMAC, PBKDF2, PRF, AES und Key Unwrap schreiben, eigener Code nach den Normen.
- Prüfen gegen veröffentlichte Beispiele: FIPS 180, RFC 2202, RFC 3394, FIPS 197 und die PBKDF2-Beispiele aus IEEE 802.11.
- Zusätzlich gegen Python auf dem CM4 mit mindestens 1 000 zufälligen Eingaben.

**Weiter, wenn:** alle Beispiele stimmen und der Code unter 2,5 KB bleibt.

**Ergebnis (2026-12-31): bestanden.** 441 Prüfungen, dazu 5 100 Zufallsfälle gegen Python/OpenSSL ohne Abweichung. Größe 2 144 Byte (`sys_sha1.c` 1 312, `sys_aes.c` 832).

#### Stufe B2: Aushandlung (nur Host)

- `wpa2.c` mit allen Regeln aus Abschnitt 4.
- Gegenstelle: ein im Test selbst geschriebener Router, der `wpa2.c` nicht mitbenutzt.
- **Unabhängige Gegenprüfung:** Aushandlung gegen das echte Programm `hostapd` auf dem CM4 mit einer rein virtuellen Funkkarte (`mac80211_hwsim`), ohne echten Funk. Das Kernelmodul ist auf dem CM4 vorhanden, `hostapd` fehlt. Modul laden und `hostapd` installieren braucht deine Zustimmung. Ersatz: Vergleich mit einer veröffentlichten Beispielaufzeichnung.
- Zufällig verfälschte Rahmen mit Speicherprüfung (ASan, UBSan).

**Weiter, wenn:** Anmeldung und Schlüsselwechsel fehlerfrei laufen und jede Sicherheitsregel ihre Gegenprobe erkennt.

**Ergebnis (2026-12-31): bestanden.**

- Eigener Testrouter mit der Krypto von OpenSSL: 603 368 Prüfungen, davon 300 000 Zufallsrahmen, kein Fehler.
- **Echtes `hostapd` 2.10** mit simulierten Funkkarten (`tests/host/hostapd/lauf.sh`), sechs Fälle, alle bestanden `[BEWIESEN]`:

| Fall | Ergebnis |
|---|---|
| Verbinden | verbunden, kein Paket verloren |
| Neuer Gruppenschlüssel alle 2 s | 5 Wechsel, kein Paket verloren, Rundsendungen lesbar |
| Neuer Paarschlüssel alle 3 s | 3 Wechsel ohne Trennung, höchstens 5 % der Pakete verloren |
| Falsches Kennwort | nie verbunden, kein Schlüssel gesetzt |
| Antwort auf Nachricht 1 verloren | verbunden nach der Wiederholung |
| Antwort auf Nachricht 3 verloren | Router trennt einmal, danach verbunden. Der Linux-Kern verschlüsselt die Wiederholung schon, `hostapd` kann sie nicht lesen. Ob es der WLAN-Chip ebenso macht, ist `[UNBEKANNT]`, der Weg über die neue Anmeldung fängt es ab |

- **Bewusst weggelassen:** Der Vergleich der Netzbeschreibung aus Nachricht 3 mit der aus dem Beacon. Er schützt davor, dass ein Angreifer eine schwächere Verschlüsselung aushandelt. Das ist hier ausgeschlossen, weil nur WPA2-PSK mit AES für beide Schlüssel angenommen wird.

#### Stufe B3: Einbau in den Treiber (nur Host)

- Join-Folge umbauen, Simulator erweitern: Chip mit und ohne eigene Anmeldung, verlorene und doppelte Nachrichten, falsches Kennwort, Schlüsselwechsel unter Last, Ausfall mitten in der Aushandlung.
- Alle bisherigen Tests und Gegenproben, Crossbuild, Größe und RAM messen.

**Entscheidungstor vor dem ersten Flashen.** Zuerst muss alles grün sein, dann zählt die gemessene Größe:

| Frei bis 131 072 Byte | Entscheidung |
|---|---|
| mindestens 4 096 Byte | **Go**, lwIP bleibt unverändert |
| weniger, oder zu groß | lwIP auf `-Os`. Das ändert den zeitlichen Ablauf, deshalb **eigene Version** ohne WPA2-Umbau und eigene Laststunde am Board (mit Freigabe), erst danach weiter |
| auch mit `-Os` unter 4 096 Byte | **No-Go.** Kein stilles Streichen von Funktionen. Dann entscheidest du zwischen Sektor 5, weniger Umfang und Zielmodul |

**Ergebnis (2026-12-31): Go.** Firmware 0.9.0 mit 126 340 Byte, frei 4 732 Byte, lwIP unverändert. Dafür wird `bcm_drv.c` mit `-Os` übersetzt. Alle 64 Testteile ohne Fehler, 232 von 232 eingebauten Fehlern erkannt, davon 45 zur neuen Anmeldung. Nach der Beschleunigung in B4 sind es 126 724 Byte, frei 4 348 Byte.

Dazu die Rechenzeit: höchstens 5 ms je Schritt der Hauptschleife. Am Host geht das nur über die Zahl der Runden je Schritt, der echte Wert kommt in Stufe B4.

#### Stufe B4: Am Board · **Freigabe 3**

Hier ändert sich nur unser Code, die Chip-Firmware bleibt die aus Teil A. **Referenz ist die Anmeldung im Chip:** gleiche Prüfungen, gleiche Last, einmal mit ihr und einmal mit unserer. Die eingebaute Anmeldung des Chips wird mit `sup_wpa = 0` abgeschaltet.

1. Neue Firmware aufspielen, Konfiguration bleibt erhalten.
2. Verbinden, falsches Kennwort, Router aus und ein, Rechenzeit des PMK messen.
3. Schlüsselwechsel des Routers abwarten oder auslösen.
4. Rechenzeit je Schritt (Grenze 5 ms) und Zeit von Nachricht 1 bis Nachricht 2 messen.
5. Eine Stunde Last wie bei 0.7.2.

**Weiter, wenn:** keine Ausfälle, kein Messwertverlust durch die Anmeldung und mindestens ein überstandener Schlüsselwechsel. **Rückweg:** Version aus Teil A aufspielen.

**Ergebnis am Board (2026-12-31), Punkte 1, 2 und 4:** `[BEWIESEN]`, gemessen mit `tests/board/wpa2/patch.py`.

- Die Chip-Firmware reicht EAPOL-Rahmen durch und nimmt unsere Schlüssel an. Stufe B5 entfällt damit.
- Zwei Anmeldungen mit falschem Kennwort wurden abgewiesen, danach verband sich das Board mit dem richtigen.
- Nach einer selbst ausgelösten Trennung verband es sich in unter 6 s neu, ohne den PMK neu zu rechnen. „Router aus und ein“ ist durch Updates am WLAN-Controller belegt: Der Router meldete das Board zweimal ab, nach je 37 s war es wieder am Broker.

| Rechenzeit je Schritt | erste Fassung | beschleunigt | Grenze |
|---|---|---|---|
| PMK, 8 Runden | 4,5 ms | 3,6 ms | 5 ms |
| Nachricht 1 | 8,6 ms | 4,96 ms | 5 ms |
| Nachricht 1 bis Nachricht 2 gesendet | nicht notiert | 5,1 ms | nur Messwert |
| Nachricht 3 | 21,6 ms | **9,3 ms** | 5 ms |

**Abweichung:** Nachricht 3 überschreitet die Grenze. Sie kommt einmal je Anmeldung vor. Aufteilen hieße, einen Rahmen mit Schlüsseln über mehrere Schritte halb verarbeitet zu halten. Dieses Risiko im sicherheitskritischen Teil ist größer als der Nutzen. Der Schlüsselwechsel (Gruppennachricht) ist noch nicht gemessen. Der PMK braucht insgesamt 3,6 s Rechenzeit, geschätzt waren 1,5 bis 2,6 s.

**Vorher unsicher, jetzt geklärt:** Ob diese Chip-Firmware EAPOL-Rahmen nach dem Abschalten an den STM32 weiterreicht, war `[UNBEKANNT]`. Täte sie das nicht, bliebe für die eigene Anmeldung nur die Chip-Firmware aus linux-firmware (Stufe B5).

#### Stufe B5: Chip-Firmware aus linux-firmware · nur bei Bedarf, eigene Freigabe

Nur wenn B4 an der Chip-Firmware scheitert oder die Fassung von 2019 Vorteile verspricht. Ablauf und Abbruchregeln wie in Stufe A2. Vorher ist die Lizenzbeschränkung auf Cypress-Produkte zu klären.

#### Stufe B6: Dauerprüfung

- Eine Stunde Last, dann 8 Stunden unter denselben Bedingungen wie der Vergleichslauf aus Teil A.
- Verglichen werden Ausfälle, SDIO-Fehler, Modbus-Antwortzeiten, verlorene Messwerte und die Zahl der Schlüsselwechsel.

**Bestanden, wenn:** nicht schlechter als Teil A und jeder Schlüsselwechsel ohne Verbindungsabbruch.

**Ergebnis (2026-12-31): Laststunde bestanden, langer Lauf ohne Fehler der Firmware, aber nicht ungestört.** Neun Stunden Last ohne Chip-Ausfall und ohne SDIO-Fehler. Zwei Abmeldungen kamen vom Router. Werte und Einschränkungen stehen in [modbus.md](modbus.md).

- **Schlüsselwechsel am Board: nicht beobachtet.** Der Router erneuerte den Gruppenschlüssel in neun Stunden nie. Auf einen Versuch mit eigenem Testrouter wurde verzichtet (Entscheidung vom 2026-12-31). Belegt ist der Wechsel nur gegen `hostapd`.
- Nachtrag 2027-01-01: Der ungestörte Lauf liegt vor, 11 Stunden mit 0.13.0 ohne Lücke und ohne Ausfall. Ergebnis Stufe A für den geprüften Umfang, siehe [modbus.md](modbus.md).

## 6. Risiken

| Risiko | Einschätzung | Gegenmaßnahme |
|---|---|---|
| Neue Chip-Firmware läuft mit unseren Kalibrierdaten nicht oder schlecht | gering bis mittel, gleiche Versionsreihe | Stufe A2 beginnt ohne Senden, Rückweg liegt bereit |
| Einzelne Befehle verhalten sich anders als bei 5.90.230.38 | mittel | jede Antwort wird schon heute geprüft, Fehler nennen den Schritt |
| Alte WLAN-Ausfälle kehren zurück, weil sich das Zeitverhalten ändert | mittel | gleiche Messung wie bei 0.7.2, Auslesen des Chip-Speichers ist eingebaut |
| Sicherheitsfehler in der eigenen Anmeldung | gering, aber folgenschwer | Regeln aus Abschnitt 4, unabhängige Gegenstelle, Gegenproben |
| Schlüsselwechsel scheitert erst nach Stunden | mittel | kurzer Wechselabstand am Testrouter, danach Dauerlauf |
| Speicher reicht nicht | mittel ohne `-Os`, gering mit | Entscheidungstor in Stufe B3, gemessene Reserve von 14 680 Byte |
| Andere Boards haben einen anderen Werksinhalt | `[UNBEKANNT]`, nur ein Testboard | Prüfsumme, Funk bleibt sonst aus, Datei von Hand nachladbar |
| Lizenz von Mbed OS trägt rechtlich nicht | gering | unveränderte Datei mit Lizenztext, vor Verkauf prüfen lassen |

**Grenze des Plans:** Auch danach fehlt für ein verkaufbares Gerät die Funk- und EMV-Zulassung. Das WLAN-Modul ist beim Händler Seeed als eingestellt geführt, der Chip wird für Neuentwicklungen nicht mehr empfohlen. Für ein Produkt bleibt ein zugelassenes ESP32-Modul die bessere Grundlage.

## 7. Was du entscheiden oder beitragen musst

| Wann | Was |
|---|---|
| erledigt | Reihenfolge und 8-Stunden-Lauf freigegeben (2026-12-30) |
| Stufe A2, A4, B4 | Freigabe für das Board erteilt (2026-12-30). Umstecken an den CM4 nur, falls der Weg über den PC nicht geht |
| Stufe B2 | `hostapd` und virtuelle Funkkarte auf dem CM4: Zustimmung erteilt (2026-12-30) |
| Stufe B3 | Entscheidung nur, falls das Tor „No-Go“ ergibt |
| Stufe B4 bis B6 | Schlüsselwechsel am Router verkürzen, falls er das zulässt |

Reihenfolge: Alle Stufen beginnen **nach** dem 8-Stunden-Lauf. Auf dem CM4 laufen Broker und Messung, Übersetzen und Testen würden den Vergleich verfälschen.

## 8. Eingearbeitete Gegenprüfung

| Einwand | Ergebnis | Folge im Plan |
|---|---|---|
| 8 KB sind zu knapp für WPA2 | **Teilweise richtig.** Die Krypto braucht gemessen 1,8 KB, AES-CCM und TKIP entfallen auf dem STM32. Die Luft ist aber gering | Byte-Budget, Entscheidungstor |
| Einsparung bei lwIP wird zu spät eingerechnet | **Berechtigt.** Jetzt am fertigen Abbild gemessen: 14 680 Byte | fester Teil des Tors, eigene Version |
| Neue Datei ist kein einfacher Tausch | **Richtig.** Startfolge, Kalibrierdaten und Regulierungstabellen sind am Board ungeprüft | Stufe A2 in Teilschritten, Funk zuerst aus |
| Kalibrierdaten sind das eigentliche Hindernis | **Richtig**, aber lösbar: Sie liegen ab Werk auf dem Board | Abschnitt 3, Stufe A1 |
| „Nur für Cypress-Chips“ bleibt ein Blocker | **Entfällt** mit der Fassung aus Mbed OS, deren Lizenz diese Beschränkung nicht hat | Abschnitt 3 |
| Für den privaten Stand unnötig, für den Verkauf besser ein fertiges Funkmodul | **Richtig** | Abschnitte 1 und 6 |
| Erst den laufenden 8-Stunden-Lauf beenden | **Richtig**, gestartet am 2026-12-30 | Stufe 0, alle Arbeiten danach |
| Handshake zuerst am Host, dann Tor vor dem Flashen | **Übernommen** | Stufen B1 bis B3 |

## 9. Quellen

- Mbed OS 6.17.0: `https://github.com/ARMmbed/mbed-os/tree/mbed-os-6.17.0/connectivity/drivers/wifi/TARGET_WICED` (README, `LICENSE-permissive-binary-license-1.0.txt`, `libwiced_drivers.a` für `WIO_EMW3166`, SHA-256 `aad283f694c5e6d120ff7f1f9b6842f93f091912736b19a1a855ef5ef790965c`)
- MXCHIP: `https://github.com/MXCHIP/MXCHIP-for-WICED` (`patchs/EMW3166/wifi_nvram_image.h`, nur verglichen)

- linux-firmware: `https://gitlab.com/kernel-firmware/linux-firmware` (`WHENCE`, `LICENSES/LICENCE.cypress`, `cypress/cyfmac43362-sdio.bin`)
- Linux `brcmfmac` v6.6, `cfg80211.c` und `fwil_types.h` (ISC, nur gelesen)
- IEEE 802.11 (Aushandlung und Schlüsselableitung), RFC 2202, RFC 3394, FIPS 180-4, FIPS 197
- Projektintern: [ADR-08](adr/ADR-08-lizenzpruefung.md), [NVRAM Variante B](compliance/nvram-variante-b.md), [WLAN-Diagnose](wlan-diagnose.md), [Speicherbudget](speicherbudget.md)
