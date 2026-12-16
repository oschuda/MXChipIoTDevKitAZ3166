# Schritt E: Funk zum ersten Mal einschalten und passiv suchen (Plan)

Stand: 2026-12-16, Grundlage Commit `112c876`. **Nur ein Plan. Nichts davon ist gebaut, freigegeben oder ausgeführt. Der Lauf ist gesperrt**, bis die Vorbereitung (unten) fertig ist **und** eine eigene Lizenz- und SWD-Freigabe für genau einen Lauf vorliegt. Die Freigaben für A bis D sind verbraucht und galten nie für Funk.

**Ziel:** Drei Fragen am echten Chip beantworten:

1. Nimmt die Firmware Ländercode und Sendeleistung **vor** `UP` an, und liefert sie beides zurück?
2. Lässt sich der Funk kontrolliert ein- und ausschalten?
3. Hört der Chip Netze, ohne selbst zu senden?

**Nicht enthalten:** Join, Zugangsdaten, SSID-Eingabe, aktive Suche, Datenrahmen, Dauerbetrieb, Änderungen am Flash.

## Grenzen

| Punkt | Festlegung |
|---|---|
| **Ländercode** | der Aufstellort des Boards. Offene Entscheidung, siehe unten. Der Code steht fest im Testprogramm und in der Freigabe |
| **Sendeleistung** | `tx_dbm = 3`, an den Chip gehen 12 (Viertel-dBm). Mit bis zu 6 dB Antennengewinn sind das höchstens 9 dBm Strahlungsleistung, also unter den 10 dBm, ab denen EN 300 328 eine Reaktion auf belegte Kanäle verlangt (`NVRAM.md`, Punkt 2) |
| **Suche** | **nur passiv**: zuhören, keine Suchanfragen senden. Kanäle 1 bis 13, je 150 ms, einmal |
| **Funk eingeschaltet** | höchstens **8 s**, erwartet rund 2,5 s |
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
| **Gate G-G, Strom** | offen. Laut `docs/phase2-vorbereitung.md`, 2.52 A, gibt es keinen Messaufbau. Nötig ist deshalb eine ausdrückliche Risikoentscheidung des Nutzers, siehe „Strom und Laufzeit“ |
| **`D7`, `EDGE_WLAN_ENABLE`** | bleiben gesperrt. Das Testprogramm ist eigenständig |

## Entscheidungen des Nutzers vor der Freigabe

| Nr. | Frage | Vorschlag |
|---|---|---|
| 1 | In welchem Land steht das Board? | `DE` oder `SI`, je nach Aufstellort. Nicht raten |
| 2 | Welche Antenne ist bestückt? | Sichtprüfung: Widerstand am Modul auf Leiterplattenantenne (Standard laut Datenblatt, Abschnitt 4.1). Steht er auf Buchse und ist keine Antenne angeschlossen: **kein Lauf** |
| 3 | Lauf ohne Strommessung? | vertretbar für höchstens 8 s bei passiver Suche, mit der Spannungsüberwachung unten. Die Entscheidung liegt beim Nutzer |

## Vorbereitung (alles auf dem Host, eigener Auftrag)

Der Treiber kann heute weder suchen noch den Funk abschalten. Vor einer Freigabe ist nötig:

| Nr. | Arbeit | Warum |
|---|---|---|
| V1 | **Suchmodus im Treiber** (`cfg.scan_only`): Ablauf unten, jeder Join abgelehnt | Im normalen Betrieb bleibt der Funk nach `UP` an und der Treiber wartet auf einen Join |
| V2 | **Letzten Befehl, Fehlerstatus und zurückgelesenen Wert merken** | Heute steht nach einem Fehler nur `BCM_ERR_CTRL_STATUS` da. Wie die Firmware auf `country` und `qtxpower` reagiert, wäre aus dem Protokoll nicht zu erkennen |
| V3 | **Ereignismaske nur mit Nr. 69** (Suchergebnis) und Auswertung der Suchergebnisse | Das Ereignis ist heute nicht abonniert |
| V4 | **Testprogramm `schritt_e.c`** mit eigener Rahmenprüfung `scan_ok()` | zweite Sperre, unabhängig vom Treiber |
| V5 | **Sofort abschalten, danach ausgeben** | In Schritt D liest und druckt das Programm den Zustand **vor** dem Abschalten. Mit Funk muss PA9 zuerst low sein |
| V6 | **Abschaltzeitgeber** als einzige Ausnahme von „keine Interrupts“: setzt nach 8 s PA9 low und ein Merkzeichen, sonst nichts | wirkt auch, wenn das Hauptprogramm hängt. Transfers sperren Interrupts weiterhin, aber nur bis zu ihrer eigenen Frist |
| V7 | **Spannungsüberwachung** über die interne Referenz des STM32 | einziger Hinweis auf Stromspitzen ohne Messgerät |
| V8 | **Simulator und Tests**: Suche, `DOWN`, alle Reaktionen unten, verlorene Antworten und Busfehler an jeder Stelle, Programm hängt mit eingeschaltetem Funk, Gegenprobe mit eingebauten Fehlern | jeder Abbruchweg muss nachweislich mit PA9 low enden |
| V9 | **`run.sh`**: eigener Zweig `schritt_e` mit `FREIGABE_E`, Prüfsummen und Pfadprüfung wie bei D | **Ohne diesen Zweig wäre `schritt_e` nicht gesperrt**, weil das Skript unbekannte Programmnamen ohne Freigabeprüfung durchlässt |
| V10 | Aus festem Commit bauen, Prüfsumme hier und in der Freigabe eintragen, Trockenlauf mit Attrappen | Freigabe gilt für genau dieses Abbild |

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
| 9 | Passive Suche | 49 = 1 (nur passiv), dann `escan`: Suchart passiv, keine SSID, Kanäle 1 bis 13, je 150 ms |
| 10 | Ergebnisse zählen, bis die Firmware das Ende meldet | keine |
| 11 | Funk aus | 3 (`DOWN`), 162 lesen, erwartet 0 |
| 12 | **PA9 low**, erst danach Auswertung und Ausgabe | keine |

Ohne Wiederholungen sind das **20 Anfragen**.

- Die Schritte 3 bis 5 laufen mit ausgeschaltetem Funk. Scheitert dort etwas, wird er nie eingeschaltet.
- Die 162 heißt in NuttX `WLC_GET_UP`. Sie gibt Auskunft über `UP`, ist aber **keine** Messung der Abstrahlung.
- `DOWN` ist der saubere Weg. **Die Abschaltung, auf die sich der Test verlässt, ist PA9.** Bei jedem Fehler entfällt `DOWN`, PA9 geht sofort auf low.

### Zweite Sperre vor dem Bus (`scan_ok()`)

Prüft jeden Rahmen für Funktion 2 vor dem Senden, unabhängig vom Treiber:

- Nur die Befehle der Tabelle, nur in dieser Reihenfolge, je höchstens zweimal (`country` lesen: sechsmal, also drei Versuche mit je einer Wiederholung).
- Schreibwerte müssen **Byte für Byte** stimmen: Ländercode aus der Freigabe, Leistung genau 12 ohne Bit 31, Suche passiv, keine SSID, Kanäle 1 bis 13.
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
3. PA9 geht auf low bei: Fehler des Treibers, Busfehler, gesperrtem Rahmen, unerwartetem Rücklesen, fehlender Antwort, Spannung unter 3,0 V, Ablauf der 8 s, Absturz des Testprogramms, normalem Ende.
4. Kein zweites Einschalten in einem Lauf. Auch das Programm lehnt es ab.
5. Falsche Prüfsumme von Firmware, NVRAM, Programm oder Flash-Basisstand: Der Chip wird nicht angefasst.
6. **Von Hand:** USB-Kabel des Boards ziehen bei Rauch, Geruch, auffälliger Wärme oder wenn 15 s nach der Ausgabe `FUNK AN` kein `FUNK AUS` erscheint. Jemand muss den Lauf vor Ort beobachten.
7. Vorher abbrechen, wenn einer der beiden Hintergrunddienste nicht läuft oder der Pi Unterspannung meldet.

**Restrisiko `[UNBEKANNT]`:** Startet der STM32 bei eingeschaltetem Funk unerwartet neu, wird PA9 zum offenen Eingang. Ob der Chip dann weiterläuft, ist nicht geklärt. Dafür gilt Regel 6. Aus demselben Grund setzt der Plan keinen Watchdog als Abschaltweg ein.

## Strom und Laufzeit

Das Datenblatt des EMW3166 (Tabelle 8, 3,3 V, nur Modul) nennt beim Verbindungsaufbau im Mittel 77,52 mA und höchstens 95,52 mA, beim Senden höchstens 243,59 mA und im Modus Easylink höchstens 342,20 mA. Einen Wert für passive Suche nennt es nicht. Für das ganze Board gibt es keine Messung. Als Grenze gilt die Vorgabe 500 mA bei 5 V (`docs/phase2-vorbereitung.md`, 2.25).

| Beobachtung | Wie | Grenze |
|---|---|---|
| Versorgung des STM32 | interne Referenz über den AD-Wandler: vor `UP`, dann jede Millisekunde bis PA9 low. Ausgabe: Ausgangswert, Minimum, Zeitpunkt | unter **3,0 V** PA9 low (Mindestspannung des Moduls laut Datenblatt) |
| Versorgung des Pi | Unterspannungsmeldung vorher und nachher nur lesen | neue Meldung: nicht bestanden |
| Funkzeit | Zeit von `UP` bis PA9 low | höchstens **8 s** |
| Einzelzeiten | je Anfrage, Suche gesamt | nur Anzeige |
| Strom am USB-Anschluss | nur falls ein USB-Messgerät vorhanden ist, vor dem Lauf eingesetzt | über 500 mA: Kabel ziehen |

- Die Spannungsüberwachung zeigt Einbrüche, **nicht** den Strom. Spitzen unter einer Millisekunde kann sie übersehen.
- Sie schließt Gate G-G nicht. Der Lauf ist keine Grundlage für Dauerbetrieb oder einen Join.

**Fristen:** Start 15 s, Schritte 3 bis 6 zusammen 12 s, Suche 4 s, Funk gesamt 8 s. Der ganze Lauf bleibt unter 40 s. `run.sh` wartet höchstens 160 s.

## Erfolgskriterien

| Nr. | Prüfung | Bestanden, wenn |
|---|---|---|
| 1, 2 | Prüfsummen von Firmware und NVRAM | beide richtig |
| 3 | Start durch den Treiber | Firmware geladen, zurückgelesen und bereit |
| 4 | Grundeinstellungen | alle acht beantwortet, Status 0 |
| 5 | **Land vor `UP`** | angenommen und gleich zurückgelesen |
| 6 | **Leistung vor `UP`** | angenommen, zurückgelesen 1 bis 12 |
| 7 | Vor dem Einschalten | 162 meldet 0 |
| 8 | **Funk ein** | `UP` angenommen, 162 meldet 1 |
| 9 | **Grenze gilt weiter** | `qtxpower` nach `UP` 1 bis 12 |
| 10 | **Passive Suche** | angenommen, Ende von der Firmware gemeldet |
| 11 | **Funk aus** | `DOWN` angenommen, 162 meldet 0 |
| 12 | Funkzeit | höchstens 8 s, PA9 low, Abschaltzeitgeber nicht ausgelöst |
| 13 | Versorgung | nie unter 3,0 V |
| 14 | Zähler | ein Start, ein Upload, ein `UP`, kein gesperrter Rahmen, kein Busfehler, kein unlesbarer Rahmen |

Dazu prüft `run.sh` wie bisher: Flash vorher und nachher `5b1c0705…` und 1 MiB byteweise gleich, normale Firmware läuft danach, beide Dienste unverändert.

**Wie viele Netze gehört werden, entscheidet nicht über das Bestehen.** Null Netze wird als `HINWEIS` gemeldet. Dann sind Empfang, Antennenweg und NVRAM offen, bevor es weitergeht.

Ein Abbruch vor `UP` ist kein Schaden, sondern beantwortet Frage 1 mit Nein. Der Treiber schaltet den Funk in diesem Fall auch im normalen Betrieb nicht ein.

## Daten im Protokoll

- **Ausgegeben werden:** Anzahl der Netze je Kanal und stärkstes Signal je Kanal, Zeiten, Status und zurückgelesene Werte von `country` und `qtxpower`.
- **Nie ausgegeben:** Netznamen (SSID), Adressen fremder Geräte (BSSID), die volle eigene MAC-Adresse, Inhalte von Firmware und NVRAM. Fremde Netznamen sind Daten Dritter.
- Die Ergebnisse werden beim Empfang gezählt, nicht gespeichert. Der Puffer wird am Ende gelöscht.
- Das Protokoll bleibt außerhalb des Repos, weil `run.sh` Dienstnamen und PIDs anzeigt.

## Dateien des Herstellers

Dieselben wie in C und D, **strikt außerhalb des Git-Repositories**. Nach dem Lauf auf Pi und PC löschen. Herkunft und offene Lizenzfragen: `SCHRITT_C.md`, `NVRAM.md`.

| Datei | Länge | SHA-256 |
|---|---|---|
| Firmware | 213 732 Byte | `bdda2ad334081d5394bb7a3c8b731eb7cfad73a0f5c89cd4f463ffd95022b51f` |
| NVRAM, nur die Datei von MXCHIP | 1 066 Byte | `e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4` |

## Textvorschlag für die Freigabe

**Entwurf, nicht erteilt.** Er ist erst verwendbar, wenn alle Platzhalter in spitzen Klammern ersetzt sind. Die Prüfsumme gibt es erst nach V10.

> Freigabe für **einen** Lauf von Schritt E aus `tests/board/fw_upload/SCHRITT_E.md` auf dem AZ3166 über ST-LINK/SWD, nur im RAM, mit dem Programm SHA-256 `<vollständige Prüfsumme>`, gebaut aus Commit `<Commit>`.
>
> **Lizenz für diesen Lauf:** Die WLAN-Firmware (213 732 Byte, SHA-256 `bdda2ad3…`) und das NVRAM von MXCHIP (1 066 Byte, SHA-256 `e2fca9d5…`) dürfen außerhalb des Repos bereitgestellt, in den BCM43362 geladen und dort **mit eingeschaltetem Funk** ausgeführt werden. Keine Weitergabe; G-B bleibt für Repository und Auslieferung bestehen.
>
> **Funk:** Ländercode `<DE oder SI>` als Aufstellort, Sendeleistung höchstens 3 dBm, eine **passive** Suche auf den Kanälen 1 bis 13, Funk höchstens 8 s eingeschaltet. Keine aktive Suche, kein Join, keine Zugangsdaten, keine Ausgabe fremder Netznamen oder Adressen.
>
> **Strom:** Mir ist bekannt, dass der Strom nicht gemessen ist (Gate G-G offen). Ich akzeptiere das für diesen einen Lauf. Antenne geprüft: `<Leiterplattenantenne oder angeschlossene externe Antenne>`. Vor Ort beobachtet: `<ja>`.
>
> Flash nur lesen. Kein Löschen, Schreiben oder Restore.

## Danach

- **Bestanden:** Ergebnis hier eintragen, Simulator an die Messwerte anpassen. Ein Join ist damit **nicht** freigegeben. Er braucht einen eigenen Plan, einen Weg für die Zugangsdaten (`docs/phase2-vorbereitung.md`, 2.52 B und C) und neue Freigaben.
- **Nicht bestanden:** nicht wiederholen. Ursache auf dem Host klären, Plan anpassen, neue Freigabe.
