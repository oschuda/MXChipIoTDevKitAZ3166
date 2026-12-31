# Diagnose der WLAN-Verbindung

Ab Firmware 0.5.1. `status` zeigt zwei Zeilen, und das Board schreibt sie bei jedem Abbruch auch von selbst auf die Konsole:

```
WLAN: Ausfaelle gesamt 2 Grund 11 Schritt 41 Zustand 5 Abmeldungen 1 Ereignis 6 Status 0 Grund 7 Nachfragen 3 wiederholt 0 verworfen 0
SDIO: Fehler gesamt 12 Suche 0 zuletzt lesen Funktion 2 Adresse 0 Laenge 64 Code 2
```

Ab 0.5.2 kommen Angaben zur Erholung des Busses dazu. Sie erscheinen auch dann von selbst, wenn die Erholung gelang und die Verbindung bestehen blieb:

```
Bus: erholt 3 beim zweiten Mal 0 nicht erholt 0 Abbruch gescheitert 0 Register 1 bereit 6 Takt 210 Nachrichten 1 letzte 262152
SDIO: … Abbrueche 3 Ergebnis 0
SDIO-Folge: 812345r1/40992/4=8 …
```

Die Zähler beginnen nach dem Speichern der Konfiguration neu, die der SDIO-Zeile erst nach einem Neustart.

| Angabe | Bedeutung |
|---|---|
| Ausfaelle gesamt | So oft hat der Treiber den WLAN-Chip aufgegeben und neu gestartet. In der Zeile `Treiber:` steht dagegen nur die Zahl seit dem letzten stabilen Betrieb |
| Grund (erster) | `bcm_err_t` in `bcm_drv.h`: 1 Busfehler, 11 Chip antwortet nicht auf einen Befehl, 12 Chip lehnt ab, 13 unlesbare Rahmen |
| Schritt | laufender oder zuletzt beantworteter Befehl, Nummer aus der Aufzählung `C_NONE…` in `bcm_drv.c`, 41 = Nachfrage bei stiller Verbindung (bis 0.8.0: 38) |
| Zustand | `bcm_state_t` vor dem Ausfall: 1 Start, 2 Einstellungen, 3 bereit, 4 Anmeldung, 5 verbunden |
| Abmeldungen | So oft endete eine stehende Verbindung durch eine Meldung des Chips, der Chip selbst lief weiter |
| Ereignis, Status, Grund | diese Meldung: 5/6 Deauth, 11/12 Disassoc, 16 Link, 46 Schlüssel. Bei Deauth und Disassoc ist „Grund“ der Code nach IEEE 802.11 |
| Nachfragen | So oft hat der Treiber bei stiller Verbindung oder fehlendem Sendeguthaben geprüft, ob der Chip noch antwortet |
| wiederholt, verworfen | erneut gesendete Befehle, unlesbare Rahmen |
| SDIO zuletzt | erster Fehler der letzten Fehlerfolge |
| Code | 1 Prüfsumme Befehl, 2 Prüfsumme Daten, 4 keine Antwort auf Befehl, 8 Frist Daten, 16 Sendepuffer leer, 32 Empfangspuffer voll, ab 16 777 216 Fehlerantwort des Chips, ab 33 554 432 DMA, ab 2 147 483 648 eigene Frist |

## Anmeldung (ab 0.9.0)

Seit 0.9.0 rechnet das Board die WPA2-Anmeldung selbst, der WLAN-Chip verschlüsselt nur noch.

```
WPA2: letzte 5 N1 1 N3 1 Gruppe 12 verworfen 0 Grund 0 Kennwort 2 Schritte 1024
```

| Angabe | Bedeutung |
|---|---|
| letzte | zuletzt beantwortete Nachricht: 1 = Beginn der Anmeldung, 3 = Schlüssel erhalten, 5 = neuer Gruppenschlüssel. Bleibt es bei 1, stimmt fast immer das Kennwort nicht |
| N1, N3, Gruppe | beantwortete Nachrichten dieser Verbindung. „Gruppe“ zählt die Schlüsselwechsel des Routers |
| verworfen, Grund | abgelehnte Nachrichten und der letzte Grund: 1 Form, 2 kein Zufall, 3 Prüfsumme, 4 Wiederholung, 5 passt nicht zum Stand, 6 Schlüsseldaten, 7 falsche Verschlüsselung |
| Kennwort | 1 = der Schlüssel aus Netzname und Kennwort wird noch gerechnet, 2 = fertig |
| Schritte | Rechenschritte dafür, je 8 Runden, insgesamt 1 024 |

## Empfang (ab 0.5.3)

```
Empfang: gemeldet 512 Fehler 0 Folge 498 Fehler 0 ohne Meldung 3420 Fehler 1 Inhalt Fehler 0 gefunden 0 verworfen 1 offen 0 Status 64 Rest 0
```

| Angabe | Bedeutung |
|---|---|
| gemeldet, Fehler | Rahmenköpfe gelesen, weil der Chip etwas gemeldet hatte, und davon gescheitert |
| Folge, Fehler | gleich nach einem Rahmen auf einen weiteren nachgesehen |
| ohne Meldung, Fehler | auf Verdacht nachgesehen: beim Start und Join laufend, danach einmal je Sekunde und nach jedem Aufräumen |
| Inhalt Fehler | Rahmenkopf gelesen, Inhalt gescheitert |
| gefunden | Rahmen, die ohne Meldung bereitlagen. Steigt der Wert im Betrieb, meldet der Chip nicht zuverlässig |
| verworfen, offen | Der Chip hat den abgebrochenen Rahmen verworfen, bzw. nach 20 ms noch nicht |
| Status | letzter Interruptstatus vor dem Fehler: 64 = Rahmen gemeldet, 128 = Nachricht |
| Rest | Restlänge laut Chip direkt nach dem Abbruch, 65535 = nicht lesbar |

Zusätzlich in anderen Zeilen: `Statusbyte` (Zeile `Bus:`) ist der Interruptstatus, einzeln und ohne Datenphase gelesen. Ist er lesbar, obwohl das normale Lesen scheitert, liegt die Störung auf dem Datenweg und nicht im Inneren des Chips. 256 = nicht lesbar. Bei Datenfehlern enthält `Code` ab Bit 16 die Datenleitungen, die auf 0 lagen (65 536 = DAT0, 131 072 = DAT1, 262 144 = DAT2, 524 288 = DAT3). Code 8 allein heißt: Frist abgelaufen, alle Leitungen in Ruhe.

## Ende eines Schreibvorgangs (ab 0.7.2)

```
SDIO-Schreiben: belegt 0 max us 3 gescheitert 0 belegt vor Befehl 0 vor dem Fehler r0/0
```

Nach dem letzten Byte wartet das Board auf die Quittung des Chips und darauf, dass er die Datenleitung DAT0 freigibt, höchstens 50 ms.

| Angabe | Bedeutung |
|---|---|
| belegt | so oft war der Chip nach dem Schreiben mindestens 10 µs belegt |
| max us | längste Zeit bis zur Freigabe |
| gescheitert | Block abgelehnt (Code 2) oder nicht freigegeben (Code ab 67 108 864) |
| belegt vor Befehl | so oft lag DAT0 schon vor einem Datenbefehl auf 0 |
| vor dem Fehler | letzte gelungene Übertragung vor dem ersten Fehler: `r` lesen oder `w` schreiben mit Funktion, dann Länge |

## Versorgung und Speicher des Chips (ab 0.7.1)

```
Versorgung mV: zuletzt 3291 Mittel 3299 tiefster 3244 bei s 2 Einbrueche 0
Chipspeicher: Stand 0 Zeiger 0 Merker 0 Zeile 0 Absturz Art 0 Stelle 0 von 0 Stapel 0 Zeichen 0 Schritt 0
```

| Angabe | Bedeutung |
|---|---|
| zuletzt | tiefster Wert der letzten ein bis zwei Sekunden |
| Mittel | Mittel der Tiefstwerte je Sekunde |
| tiefster, bei s | Tiefststand seit dem Start und wann er auftrat |
| Einbrueche | so oft fiel die Versorgung unter die Schwelle des Prozessors (nominell 2,9 V) |

**Ein gemessener Einbruch belegt etwas, ein fehlender schließt nichts aus:** Gemessen wird die Versorgung des Prozessors rund alle 12 µs. Kürzere Einbrüche und Einbrüche nur an den Anschlüssen des WLAN-Chips bleiben unsichtbar.

Fällt der laufende Chip aus, setzt der Treiber dessen SDIO-Seite zurück, hält den Prozessor des Chips an, liest dessen Speicher und schaltet ihn erst dann aus. Das dauert höchstens 300 ms. Der Umweg ist nötig, weil der Speicher das Ausschalten nicht übersteht `[BEWIESEN]`. Führt der Ausfall zur WLAN-Sperre, schaltet der Treiber sofort aus und liest nichts.

| Angabe | Bedeutung |
|---|---|
| Stand | 0 noch kein Ausfall, 1 Speicher lesbar, aber kein Datenblock der Chipfirmware, 2 gelesen, 3 Speicher nicht lesbar, 4 Chip auch nach dem Zurücksetzen nicht erreichbar |
| Merker | Bits der Chipfirmware: 512 = Annahme im Programm verletzt, 1 024 = Absturz |
| Zeile | Programmzeile der verletzten Annahme |
| Absturz Art, Stelle, von, Stapel | Art der Ausnahme, Programmzähler, Rücksprungadresse und Stapelzeiger des Chips |
| Zeichen | Länge des ausgelesenen Protokolls (höchstens 1 024) |
| Schritt | bei Stand 3 und 4: Lese- oder Startschritt, an dem es scheiterte |

Direkt nach dem Ausfall folgen auf der Konsole die verletzte Annahme (`Chip!`) und das Protokoll (`Chip>`). `status` zeigt beides nicht. **Das Protokoll kann den Namen des WLANs enthalten**, vor dem Weitergeben prüfen.

## Erholung des Busses (ab 0.5.2)

Scheitert das Lesen eines Statusregisters, sendet der Treiber einen Abbruchbefehl an den Chip, lässt den Bus mindestens 2 ms ruhen und liest noch einmal. Nach zwei erfolglosen Wiederholungen startet er den Chip neu wie bisher. In der Ruhezeit warten auch Senderahmen. Datenrahmen und Schreibzugriffe werden nicht wiederholt. Brauchen acht Abfragen in Folge eine Wiederholung und scheitert auch die nächste, startet der Chip ebenfalls neu.

| Angabe | Bedeutung |
|---|---|
| erholt | Lesen gelang mit der ersten Wiederholung. Kein Neustart, zählt nicht zur WLAN-Sperre |
| beim zweiten Mal | erst die zweite Wiederholung half. Vor ihr setzt der Treiber zusätzlich das Adressfenster neu |
| nicht erholt | keine Wiederholung half, Neustart des Chips |
| Abbruch gescheitert | so oft hat der Chip den Abbruchbefehl nicht bestätigt |
| Register | 1 Interruptstatus, 2 Nachricht der Chip-Firmware |
| bereit | Bereitschaft der Funktionen nach dem ersten Abbruch. 6 = normal, 0 = der Chip hat sich selbst zurückgesetzt, 256 = nicht lesbar |
| Takt | Taktregister danach. 128 und mehr = schneller Takt läuft, 256 = nicht lesbar |
| Nachrichten, letzte | Nachrichten der Chip-Firmware an den Treiber und Inhalt der letzten. Beim Start kamen am Board zwei |
| Abbrueche, Ergebnis | Abbruchbefehle an Funktion 1 und Ergebnis des letzten: 0 angenommen, sonst Code wie oben |
| SDIO-Folge | die letzten sechs Busfehler, ältester zuerst: Millisekunden seit dem Start, `r` lesen oder `w` schreiben mit Funktion, dann Adresse, Länge und Code |

| Bild | Deutung |
|---|---|
| erholt steigt, keine Ausfälle | kurzer Aussetzer der Übertragung, die Maßnahme wirkt |
| Ergebnis 0, trotzdem nicht erholt | Chip nimmt Befehle an, liefert aber keine Registerdaten |
| Ergebnis 4 | Chip oder Befehlsleitung reagiert nicht, starker Hinweis auf einen Hänger, kein Beweis |
| Ergebnis 1 | eher Signal- oder Taktproblem |
| Ergebnis ab 16 777 216 | Chip lebt, lehnt den Befehl aber ab |
