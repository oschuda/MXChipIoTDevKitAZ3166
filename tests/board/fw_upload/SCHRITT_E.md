# Schritt E: Funk zum ersten Mal einschalten und passiv suchen

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** Schrittweise Inbetriebnahme des WLAN-Chips. Der Lauf am Board wurde nicht mehr gebraucht, weil der Netzbetrieb Funk und Anmeldung abdeckt ([Evidenzregister](../../../docs/evidenz.md), E-080 und E-090). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-16, **Auf dem Host abgeschlossen: Programm gebaut und geprüft. Auf dem Board nicht ausgeführt.** Der Board-Lauf ist zurückgestellt und kein Meilenstein der Planung (`PLAN.md`, Abschnitt 8). Er braucht eine eigene Lizenz- und SWD-Freigabe für genau einen Lauf. Ein Versuch am 2026-12-16 endete vor jedem Gerätezugriff (Abschnitt „Versuch am 2026-12-16“). Die Freigaben für A bis D sind verbraucht und galten nie für Funk.

**Ziel:** Drei Fragen am echten Chip beantworten:

1. Nimmt die Firmware Ländercode und Sendeleistung **vor** `UP` an, und liefert sie beides zurück?
2. Lässt sich der Funk kontrolliert ein- und ausschalten?
3. Hört der Chip Netze, ohne selbst zu senden?

**Nicht enthalten:** Join, Zugangsdaten, SSID-Eingabe, aktive Suche, Datenrahmen, Dauerbetrieb, Änderungen am Flash.

## Grenzen

| Punkt | Festlegung |
|---|---|
| **Ländercode** | `DE`, Aufstellort des Boards laut Nutzer. Steht fest im Testprogramm und in der Freigabe |
| **Sendeleistung** | `tx_dbm = 3`, an den Chip gehen 12 (Viertel-dBm). Mit bis zu 6 dB Antennengewinn sind das höchstens 9 dBm Strahlungsleistung, also unter den 10 dBm, ab denen EN 300 328 eine Reaktion auf belegte Kanäle verlangt (`NVRAM.md`, Punkt 2) |
| **Suche** | **nur passiv**: zuhören, keine Suchanfragen senden. Kanäle, die die Firmware für das Land erlaubt (erwartet 1 bis 13), je 150 ms, einmal. Eine eigene Kanalliste wird nicht mitgegeben, das ist die Form aus NuttX |
| **Funk eingeschaltet** | höchstens **8 s**, erwartet rund 2 s |
| **Umfang** | ein Lauf, ein Chipstart, ein Upload, ein `UP`. Keine Wiederholung des Laufs |
| **Speicher** | nur RAM von STM32 und BCM43362. Flash wird nur gelesen |

- **Passiv heißt nicht bewiesen sendefrei.** Dass die Firmware bei passiver Suche nichts abstrahlt, ist `[PLAUSIBEL]` und wird nicht gemessen. Deshalb gilt die niedrige Leistung trotzdem.
- **Die abgestrahlte Leistung bleibt ungemessen.** Der Lauf zeigt nur, welchen Wert die Firmware zurückmeldet.
- Eine **aktive** Suche sendet auf jedem Kanal Anfragen. Sie wäre ein eigener Schritt nach Auswertung von E, mit eigener Freigabe.

## Sperren

| Sperre | Stand |
|---|---|
| **Gate G-B, Lizenz** | bleibt für Repository und Auslieferung **bestehen**. Firmware und NVRAM bleiben strikt außerhalb des Repos, auch als Auszug, Testdatei oder im Protokoll. Ein bestandener Lauf ändert daran nichts |
| **Lizenz für den Lauf** | nicht erteilt. Muss Betrieb der Firmware **mit Funk** ausdrücklich nennen |
| **SWD** | nicht erteilt |
| **`D7`, `EDGE_WLAN_ENABLE`** | bleiben gesperrt. Das Testprogramm ist eigenständig |

## Bekannte Randbedingungen

Festgestellte Tatsachen, **keine** Voraussetzungen für die weitere Arbeit auf dem Host.

| Punkt | Stand 2026-12-16 |
|---|---|
| Versorgung des Pi | meldete eine Minute lang ununterbrochen Unterspannung (`get_throttled` = `0x50005`), fast ohne Last. Das Board hängt an seinem USB-Anschluss. `run.sh` startet Schritt E nicht, solange die Meldung ansteht |
| Strom im Funkbetrieb | nicht gemessen. Der Nutzer hat einem Lauf ohne Strommessung zugestimmt |
| Zugang zum Board | nur aus der Ferne, niemand vor Ort |
| Antenne | nicht nachgewiesen, siehe unten |

## Entscheidungen des Nutzers (2026-12-16)

| Nr. | Frage | Antwort |
|---|---|---|
| 1 | In welchem Land steht das Board? | `DE` |
| 2 | Welche Antenne ist bestückt? | Keine Antenne zu sehen. Das passt zur Leiterplattenantenne auf dem Modul, dem Standard laut Datenblatt, Abschnitt 4.1 `[PLAUSIBEL]`. Nachgewiesen ist sie nicht. Lauf trotzdem gewünscht. Vertretbar, weil passiv gesucht wird und höchstens 3 dBm gelten |
| 3 | Lauf ohne Strommessung? | ja |

Der nächste bekannte Accesspoint steht zwei Wände entfernt. **Hört der Chip gar nichts, sind zuerst Antenne und Empfangsweg verdächtig**, nicht die Umgebung. Dass rundum nur das eigene Gebäude steht, ändert an den 3 dBm nichts: Die Suche sendet nicht, und die gesetzlichen Grenzen gelten unabhängig vom Standort.

## Vorbereitung (erledigt, nur auf dem Host)

| Nr. | Arbeit | Umsetzung |
|---|---|---|
| V1–V3 | Suchmodus im Treiber, letzte Antwort merken, Ereignis 69 auswerten | `cfg.scan_only` in `bcm_drv.c`. Join abgelehnt, abonniert ist nur Ereignis 69 |
| V4, V5 | Testprogramm mit eigener Rahmenprüfung, zuerst abschalten, dann ausgeben | `schritt_e.c`, `gate_ok()` |
| V6 | Abschaltzeitgeber | SysTick, jede Millisekunde, wirkt auch bei hängendem Hauptprogramm. Transfers sperren Interrupts nur bis zu ihrer eigenen Frist |
| V7 | Spannungsüberwachung über die interne Referenz des STM32 | im selben Zeitgeber. Der Vergleichswert des Herstellers an `0x1FFF7A2A` ist `[PLAUSIBEL]`, deshalb startet der Lauf nur bei plausiblen 3,1 bis 3,6 V |
| V8 | Simulator und Tests | siehe „Prüfung auf dem Host“ |
| V9 | `run.sh` mit eigenem Zweig | `FREIGABE_E`, beide Dienste müssen laufen, keine Unterspannung am Pi. Unbekannte Programmnamen werden jetzt abgelehnt |
| V10 | Bau und Trockenlauf | siehe unten |

### Programm

| Punkt | Wert |
|---|---|
| Quelle, Linkerskript | `schritt_e.c`, `schritt_e.ld`, Treiber `firmware/drivers/bcm43362/` |
| Größe, Einsprung | 19 608 Byte, `0x200005EC` |
| Abbildsumme | `0x00F01DB5` |
| **SHA-256 `schritt_e.bin`** | `93d1f4b3160b47fc52fba6e57dcc6a889c7772aa6a84e3e9747daeded1de3d11` |

Bau: `sh tests/board/common/build.sh tests/board/fw_upload/schritt_e.c <Ordner> tests/board/fw_upload/schritt_e.ld`. Jede Änderung am Treiber ändert die Prüfsumme und macht eine Freigabe ungültig.

### Prüfung auf dem Host

Alle Läufe am 2026-12-16, ohne Board. Nach der Korrektur (siehe „Abbruchregeln“) wurden Programm, `test_schritt_e.c`, Gegenprobe des Programms und Trockenlauf wiederholt. Treiber und Simulator sind seit den übrigen Läufen unverändert.

| Prüfung | Ergebnis |
|---|---|
| Ablauf mit dem echten Treiber gegen den simulierten Chip (`tests/host/test_schritt_e.c`), Zufallsbytes statt Firmware und NVRAM | `-O2`, vor `UP` jede 3. Fehlerstelle: **17 180 bestanden, 0 fehlgeschlagen**. Mit ASan/UBSan, jede 23.: 11 647 / 0. Ab den Einstellungen kurz vor `UP` wird jede Stelle geprüft. Enthalten: 1 087 Stellen mit einem einzelnen Busfehler vor `UP` (mit Sanitizern 487). Immer bleibt der Funk aus, und danach geht kein Zugriff mehr an den Chip |
| Treibertest mit Suchmodus (S28) | `bcm_drv`: 5 074 / 0, mit ASan/UBSan und mit `-O2` |
| Vollregression `tests/host/build.sh` | beendet ohne Fehler, beide Läufe |
| NuttX-Abgleich (`nuttx_ref/build_sim.sh`) | 72 / 0, 0 Regelverstöße. Den Suchmodus deckt er **nicht** ab, er vergleicht Start, Einstellungen und Join |
| Gegenprobe mit eingebauten Fehlern | 46: 23 im Treiber, 23 im Testprogramm (nach der Korrektur wiederholt). Acht blieben zunächst unentdeckt, dafür sind Tests ergänzt. Jetzt werden **45 erkannt**. Der letzte (Suchereignis im normalen Betrieb) ist wirkungslos, weil eine zweite Prüfung im Treiber denselben Fall abfängt |
| Trockenlauf `run.sh` mit Attrappen statt OpenOCD, Firmware und NVRAM | 15 von 15 Fällen wie erwartet. Falsche oder fehlende Freigabe, falsche Dateien, fehlender Dienst, Unterspannung und unbekanntes Programm enden vor dem ersten Gerätezugriff |
| Frühere Programme | Abbilder von Basistest, A, B und C unverändert |
| Nachprüfung nach Schritt F | Gemeinsame Teile von E und F liegen jetzt in `funk.h` und `funk_bus.h`, der Treiber hat den Netzbetrieb bekommen. **`schritt_e.bin` ist danach Byte für Byte gleich** (19 608 Byte, `93d1f4b3…`). `test_schritt_e.c`: 17 180 / 0 und 11 647 / 0, Trockenlauf 15 von 15 |

**Grenze:** Das Verhalten der Firmware bei Einstellungen, `UP`, Suche und `DOWN` ist im Simulator eine Annahme nach NuttX. Genau das soll der Lauf klären.

## Ablauf

SDIO wie in D: 8 MHz, 4 Bit, HSI 16 MHz, Polling. Befehlsnummern und Aufbau aus NuttX, Reihenfolge bis `UP` wie im Treiber (nur gelesen, ADR-08 Regel 4).

| Nr. | Inhalt | Befehle an die Firmware |
|---|---|---|
| 1 | SHA-256 von Firmware und NVRAM im RAM des STM32, **bevor** der Chip angefasst wird | keine |
| 2 | Chipstart durch den Treiber wie in D | keine |
| 3 | Grundeinstellungen | `bus:txglom`, 86, 110, 20, `roam_off`, `bsscfg:sup_wpa2_eapver`, `ver` (lesen), `event_msgs` |
| 4 | Land setzen und zurücklesen | `country` schreiben, `country` lesen |
| 5 | Leistung setzen und zurücklesen | `qtxpower` = 12 schreiben, lesen |
| 6 | Letzte Prüfung vor dem Funk | 162 lesen, erwartet **0** |
| 7 | **Abschaltzeitgeber starten, dann Funk ein** | 2 (`UP`) |
| 8 | Nachprüfen | 162 lesen, erwartet 1. `qtxpower` lesen |
| 9 | Passive Suche | 49 = 1 (nur passiv), dann `escan`: Suchart passiv, keine SSID, keine Kanalliste, je 150 ms |
| 10 | Ergebnisse zählen, bis die Firmware das Ende meldet | keine |
| 11 | Funk aus | 3 (`DOWN`), 162 lesen, erwartet 0 |
| 12 | **PA9 low**, erst danach Auswertung und Ausgabe | keine |

Ohne Wiederholungen sind das **20 Anfragen**.

- Die Schritte 3 bis 5 laufen mit ausgeschaltetem Funk. Scheitert dort etwas, wird er nie eingeschaltet.
- Die 162 heißt in NuttX `WLC_GET_UP`. Sie gibt Auskunft über `UP`, ist aber **keine** Messung der Abstrahlung.
- `DOWN` ist der saubere Weg. **Die Abschaltung, auf die sich der Test verlässt, ist PA9.** Bei jedem Fehler entfällt `DOWN`, PA9 geht sofort auf low.

### Zweite Sperre vor dem Bus (`gate_ok()`)

Prüft jeden Rahmen für Funktion 2 vor dem Senden, unabhängig vom Treiber:

- Nur die Befehle der Tabelle, nur in dieser Reihenfolge, je höchstens zweimal (`country` lesen: sechsmal, also drei Versuche mit je einer Wiederholung).
- Schreibwerte müssen **Byte für Byte** stimmen: Ländercode aus der Freigabe, Leistung genau 12 ohne Bit 31, Suche passiv, keine SSID, keine Kanalliste.
- `UP` nur, wenn Land und Leistung vorher auf den Bus gingen und das Programm beide Antworten selbst geprüft hat.
- Alles andere wird nicht gesendet und beendet den Lauf mit `GESPERRT`. Das gilt ausdrücklich für Join (26), Kennwort (268), Anmeldeart (22, 134, 165), jede andere Variable und jeden Datenrahmen.

## Reaktion der Firmware auf `country` und `qtxpower`

Wie Firmware 5.90.230.38 hier antwortet, ist `[UNBEKANNT]`. NuttX setzt das Land erst **nach** `UP`, Linux `brcmfmac` die Leistung ebenso. Jede Zeile ist deshalb ein mögliches und verwertbares Ergebnis.

| Reaktion | Verhalten im Lauf | Funk war an? | Bedeutung |
|---|---|---|---|
| `country` setzen: Fehlerstatus | Abbruch, PA9 low | nein | Land vor `UP` oder in der 4-Byte-Form nicht angenommen. Status steht im Protokoll (V2) |
| `country` lesen: Fehlerstatus | höchstens drei Versuche, dann Abbruch | nein | Firmware noch beschäftigt oder Lesen nicht unterstützt |
| `country` lesen: anderes Land, leer oder unter 2 Byte | Abbruch | nein | Land nicht übernommen |
| `qtxpower` setzen: Fehlerstatus | Abbruch | nein | Leistung vor `UP` nicht annehmbar. **Kein** Versuch nach `UP`: Das bräuchte einen neuen Plan, weil der Funk dann kurz ohne Grenze liefe |
| `qtxpower` lesen: 1 bis 12 | weiter | – | angenommen, bei weniger als 12 begrenzt die Firmware stärker |
| `qtxpower` lesen: 0, über 12, Bit 31 gesetzt oder unter 4 Byte | Abbruch | nein | Grenze gilt nicht |
| 162 vor `UP` meldet 1 | Abbruch | unklar | Widerspruch zu Schritt D. Kein weiterer Lauf mit gestarteter Firmware, bis das geklärt ist |
| `UP`: Fehlerstatus | PA9 sofort low | unklar | Einschalten abgelehnt |
| 162 meldet nach `UP` weiter 0 | PA9 sofort low, keine Suche | unklar | `UP` wirkt nicht wie angenommen |
| `qtxpower` nach `UP`: 0, über 12, Bit 31 gesetzt oder unter 4 Byte | PA9 sofort low, **keine Suche** | ja, kurz | `UP` setzt die Grenze zurück. Reihenfolge im Treiber ist dann nicht ausreichend |
| Suche: Fehlerstatus | PA9 sofort low | ja | Suche so nicht möglich. Fragen 1 und 2 sind trotzdem beantwortet |
| Suche meldet kein Ende | nach 4 s PA9 low | ja | Firmware hängt oder Ereignis kommt anders |
| `DOWN`: Fehlerstatus, oder 162 meldet danach 1 | PA9 low | ja | Funk lässt sich nur über PA9 sicher abschalten |
| **Keine Antwort** auf irgendeine Anfrage | eine Wiederholung nach 1 s, Abbruch nach 3 s, PA9 low | je nach Stelle | nach `UP` begrenzt zusätzlich der Abschaltzeitgeber |

## Abbruchregeln

1. Der erste Fehler beendet den Lauf. Ausnahmen sind nur die Wiederholungen oben.
2. **Abschalten heißt PA9 low, sofort und vor jeder Ausgabe.** Danach geht nichts mehr an den Chip, auch keine Zustandsabfrage.
3. PA9 geht auf low bei: Fehler des Treibers, jedem Busfehler (vor und nach `UP`), gesperrtem Rahmen, unerwartetem Rücklesen, fehlender Antwort, zwei Messungen in Folge unter 3,0 V, Ablauf der 8 s, Absturz des Testprogramms, normalem Ende.
4. Kein zweites Einschalten in einem Lauf. Auch das Programm lehnt es ab.
5. Falsche Prüfsumme von Firmware, NVRAM, Programm oder Flash-Basisstand: Der Chip wird nicht angefasst.
6. `run.sh` startet nicht, wenn einer der beiden Hintergrunddienste nicht läuft oder der Pi Unterspannung meldet.

**Behoben am 2026-12-16:** In der ersten Fassung (SHA-256 `2ffa23c2…`, 19 620 Byte, nie auf dem Board gelaufen) wiederholte der Treiber einen einzelnen Busfehler vor `UP`, und der Funk ging danach trotzdem an. Jetzt setzt der erste Busfehler PA9 sofort auf low und sperrt jeden weiteren Zugriff. Eine Freigabe für die alte Prüfsumme gibt es nicht und darf es nicht geben.

**Restrisiko `[UNBEKANNT]`:** Startet der STM32 bei eingeschaltetem Funk unerwartet neu, wird PA9 zum offenen Eingang. Ob der Chip dann weiterläuft, ist nicht geklärt. Aus der Ferne bleibt dann nur der Reset über SWD, dessen Startprogramm PA9 wieder auf low setzen müsste. Das ist nicht geprüft. Aus demselben Grund setzt der Plan keinen Watchdog als Abschaltweg ein.

## Strom und Laufzeit

Das Datenblatt des EMW3166 (Tabelle 8, 3,3 V, nur Modul) nennt beim Verbindungsaufbau im Mittel 77,52 mA und höchstens 95,52 mA, beim Senden höchstens 243,59 mA und im Modus Easylink höchstens 342,20 mA. Einen Wert für passive Suche nennt es nicht. Für das ganze Board gibt es keine Messung. Als Grenze gilt die Vorgabe 500 mA bei 5 V (`docs/phase2-vorbereitung.md`, 2.25).

| Beobachtung | Wie | Grenze |
|---|---|---|
| Versorgung des STM32 | interne Referenz über den AD-Wandler: vor `UP`, dann jede Millisekunde bis PA9 low. Ausgabe: Ausgangswert, Minimum, Zeitpunkt | zwei Messungen in Folge unter **3,0 V**: PA9 low (Mindestspannung des Moduls laut Datenblatt). Eine einzelne: nicht bestanden |
| Versorgung des Pi | Unterspannungsmeldung nur lesen, vorher und während des Laufs alle 0,5 s | vorher: kein Lauf. Währenddessen: nicht bestanden |
| Funkzeit | Zeit von `UP` bis PA9 low | höchstens **8 s** |
| Einzelzeiten | je Anfrage, Suche gesamt | nur Anzeige |

- Die Spannungsüberwachung zeigt Einbrüche, **nicht** den Strom. Spitzen unter einer Millisekunde kann sie übersehen.
- Sie ersetzt keine Strommessung. Der Lauf ist keine Grundlage für Dauerbetrieb oder einen Join.

**Fristen:** Start 15 s, Schritte 3 bis 6 zusammen 12 s, Suche 4 s, Funk gesamt 8 s. Der ganze Lauf bleibt unter 40 s. `run.sh` wartet höchstens 160 s.

## Erfolgskriterien

| Nr. | Prüfung | Bestanden, wenn |
|---|---|---|
| 1, 2 | Prüfsummen von Firmware und NVRAM | beide richtig |
| 3 | Versorgung vor dem Start | messbar, 3,1 bis 3,6 V |
| 4 | Start durch den Treiber | Firmware geladen, zurückgelesen und bereit |
| 5 | Grundeinstellungen | alle acht beantwortet, Status 0 |
| 6 | **Land vor `UP`** | angenommen und gleich zurückgelesen |
| 7 | **Leistung vor `UP`** | angenommen, zurückgelesen 1 bis 12 |
| 8 | Vor dem Einschalten | 162 meldet 0 |
| 9 | **Funk ein** | `UP` angenommen, 162 meldet 1 |
| 10 | **Grenze gilt weiter** | `qtxpower` nach `UP` 1 bis 12 |
| 11 | **Passive Suche** | angenommen, Ende von der Firmware gemeldet |
| 12 | **Funk aus** | `DOWN` angenommen, 162 meldet 0 |
| 13 | Funkzeit | höchstens 8 s, PA9 low, Abschaltzeitgeber nicht ausgelöst |
| 14 | Versorgung | nie unter 3,0 V |
| 15 | Zähler | ein Start, ein Upload, ein `UP`, kein gesperrter Rahmen, kein Busfehler, kein unlesbarer Rahmen |

Dazu prüft `run.sh` wie bisher: Flash vorher und nachher `5b1c0705…` und 1 MiB byteweise gleich, normale Firmware läuft danach, beide Dienste unverändert.

**Wie viel gehört wird, entscheidet nicht über das Bestehen.** Keine einzige Suchmeldung erscheint als `HINWEIS`. Weil ein Accesspoint in der Nähe steht, sind dann Antenne, Empfangsweg und NVRAM zu klären, bevor es weitergeht.

Ein Abbruch vor `UP` ist kein Schaden, sondern beantwortet Frage 1 mit Nein. Der Treiber schaltet den Funk in diesem Fall auch im normalen Betrieb nicht ein.

## Daten im Protokoll

- **Ausgegeben werden:** Anzahl der Suchmeldungen je Kanal (ein Netz kann mehrfach gemeldet werden) und stärkstes Signal je Kanal, Zeiten, Status und zurückgelesene Werte von `country` und `qtxpower`.
- **Nie ausgegeben:** Netznamen (SSID), Adressen fremder Geräte (BSSID), die volle eigene MAC-Adresse, Inhalte von Firmware und NVRAM. Fremde Netznamen sind Daten Dritter.
- Die Ergebnisse werden beim Empfang gezählt, nicht gespeichert. Der Puffer wird am Ende gelöscht.
- Das Protokoll bleibt außerhalb des Repos, weil `run.sh` Dienstnamen und PIDs anzeigt.

## Dateien des Herstellers

Dieselben wie in C und D, **strikt außerhalb des Git-Repositories**. Nach dem Lauf auf Pi und PC löschen. Herkunft und offene Lizenzfragen: `SCHRITT_C.md`, `NVRAM.md`.

| Datei | Länge | SHA-256 |
|---|---|---|
| Firmware | 213 732 Byte | `bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f` |
| NVRAM, nur die Datei von MXCHIP | 1 066 Byte | `e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4` |

## Versuch am 2026-12-16: nicht ausgeführt

Der Nutzer hat den RAM-Lauf in einem Arbeitsauftrag als freigegeben bezeichnet, mit Programm, Prüfsumme, `DE` und 3 dBm. **Der Lauf fand nicht statt.** Es gab keinen Zugriff über ST-LINK/SWD, kein Funk war an, und es gibt keine Messwerte.

| Vorbedingung | Befund |
|---|---|
| `schritt_e.bin`, neu gebaut aus `d2a0c67` | 19 608 Byte, SHA-256 `93d1f4b3160b47fc52fba6e57dcc6a889c7772aa6a84e3e9747daeded1de3d11`: stimmt |
| Firmware und NVRAM außerhalb des Repos | **nicht vorhanden**, weder auf dem Pi noch auf dem PC. Nach Schritt D gelöscht und nicht neu beschafft. Ihre Prüfsummen konnten nicht geprüft werden |
| Versorgung des Pi | **Unterspannung**, `get_throttled` = `0x50005`, über eine Minute ununterbrochen und auch unmittelbar vor und nach dem Aufruf |
| Hintergrunddienste | beide liefen, danach unverändert |
| ST-LINK, serielle Schnittstelle | vorhanden, nicht benutzt |

**Reaktion von `run.sh`**, mit gesetztem `FREIGABE_E`, ohne Herstellerdateien und ohne root: `ABBRUCH: BLOB fehlt`, Rückgabe 1. Das Skript prüft die Dateien vor der Versorgung. Mit den Dateien hätte es an der Unterspannung abgebrochen (Zeile „der Pi meldet Unterspannung“, so im Skript, nicht so ausgeführt).

**Nicht beantwortet:** die Reaktion der Firmware 5.90.230.38 auf `country` und `qtxpower` vor `UP`, die Suchergebnisse je Kanal. Beides bleibt `[UNBEKANNT]`.

**Vor einem neuen Versuch:**

1. Stromversorgung des Pi so ändern, dass `get_throttled` keine Unterspannung meldet. Braucht jemanden vor Ort.
2. Firmware und NVRAM außerhalb des Repos neu bereitstellen (`blob_vorbereiten.py`, Prüfsummen unten).
3. Die Freigabe im vollen Wortlaut des Vorschlags bestätigen. Der Auftrag nannte den Betrieb der Firmware mit Funk und das Restrisiko nicht ausdrücklich.

## Textvorschlag für die Freigabe

**Entwurf, nicht erteilt.** Programm `schritt_e.bin`, 19 608 Byte.

> Freigabe für **einen** Lauf von Schritt E aus `tests/board/fw_upload/SCHRITT_E.md` auf dem AZ3166 über ST-LINK/SWD, nur im RAM, mit dem Programm `schritt_e.bin` (19 608 Byte), SHA-256 `93d1f4b3160b47fc52fba6e57dcc6a889c7772aa6a84e3e9747daeded1de3d11`.
>
> **Lizenz für diesen Lauf:** Die WLAN-Firmware (213 732 Byte, SHA-256 `bdda2ad3…`) und das NVRAM von MXCHIP (1 066 Byte, SHA-256 `e2fca9d5…`) dürfen außerhalb des Repos bereitgestellt, in den BCM43362 geladen und dort **mit eingeschaltetem Funk** ausgeführt werden. Keine Weitergabe; G-B bleibt für Repository und Auslieferung bestehen.
>
> **Funk:** Ländercode `DE` als Aufstellort, Sendeleistung höchstens 3 dBm, eine **passive** Suche auf den für das Land erlaubten Kanälen, Funk höchstens 8 s eingeschaltet. Keine aktive Suche, kein Join, keine Zugangsdaten, keine Ausgabe fremder Netznamen oder Adressen.
>
> **Restrisiko:** Mir ist bekannt, dass der Strom nicht gemessen und eine Antenne nicht nachgewiesen ist, und dass niemand vor Ort eingreifen kann. Ich akzeptiere das für diesen einen Lauf.
>
> Flash nur lesen. Kein Löschen, Schreiben oder Restore.

## Danach

- **Bestanden:** Ergebnis hier eintragen, Simulator an die Messwerte anpassen. Ein Join ist damit **nicht** freigegeben. Er braucht einen eigenen Plan, einen Weg für die Zugangsdaten (`docs/phase2-vorbereitung.md`, 2.52 B und C) und neue Freigaben.
- **Nicht bestanden:** nicht wiederholen. Ursache auf dem Host klären, Plan anpassen, neue Freigabe.
