# Simulierter Chip (Stufe 2 des eigenen WLAN-Treibers)

Stand: 2026-12-16. Prüft den Treiberablauf `firmware/drivers/bcm43362/bcm_drv.c` auf dem Host: Chipstart, Firmware-Upload, Grundeinstellungen, Join, Fristen und Fehlerpfade.

Kein Board, kein SDIO, kein Funk. Einordnung des Treibers: `../port_contract/README.md`, Abschnitt 10.

## Aufbau

```
wifi_step ─► port_adapter ─► wlan_shim_t ─► bcm_drv.c ─► bcm_bus_t ─► chip_sim.c
(Automat)     (Adapter)        (Shim)        (Treiber)     (Bus)       (simulierter Chip)
```

| Datei | Zweck |
|---|---|
| `chip_sim.c/.h` | simulierter BCM43362: Register, RAM, Kernsteuerung, Rahmen, Ereignisse, Access Point. Störungen einzeln einschaltbar |
| `test_bcm_drv.c` | 32 Testgruppen (S01–S32) |
| `../nuttx_ref/build_sim.sh` | lässt den unveränderten NuttX-Treiber gegen denselben Simulator laufen |

- Der Simulator nutzt `bcm_frame.c` absichtlich nicht. Sonst könnten sich Fehler gegenseitig aufheben.
- Er zählt Regelverstöße des Treibers, zum Beispiel: RAM beschrieben, während der Prozessorkern läuft; Transfer über die Fenstergrenze; gesendet ohne Guthaben; Join ohne vollständige Vorbereitung.
- Zustand nach dem Reset, Grundtakt und einzelne Register folgen den Board-Tests `../../board/sdio_basis/README.md` und `../../board/fw_upload/SCHRITT_A.md`, der Start der Firmware `SCHRITT_C.md`, die ersten Antworten `SCHRITT_D.md`, siehe „Abgleich mit dem echten Chip“.
- Firmware und NVRAM im Test sind Zufallsbytes in der echten Größe (213 732 Byte). Zugangsdaten sind synthetisch.

## Ablauf des Treibers

1. Strom aus und an, Karte suchen, Blockgrößen, Funktion 1, Grundtakt, Chipnummer.
2. Prozessorkern anhalten, Firmware ab Adresse 0 schreiben, NVRAM ans RAM-Ende, Längenwort dahinter.
3. Kern starten, Funktion 2 abwarten, schneller Takt, Interrupts.
4. Vierzehn Anfragen mit Grundeinstellungen, danach „bereit“. Die letzten sechs in fester Reihenfolge: Land setzen, Land zurücklesen, Sendeleistung setzen, zurücklesen, Funk einschalten (`UP`), Sendeleistung noch einmal lesen.
5. Join: sieben Anfragen (WPA2-PSK, AES), dann zwei Ereignisse abwarten: Netz bestätigt und Schlüssel ausgehandelt.

**Abfragemodus (`cfg.probe`):** Statt Schritt 4 liest der Treiber nur Version, MAC-Adresse und Funkzustand, dann „bereit“. Er sendet keine Einstellung, schaltet den Funk nicht ein und lehnt jeden Join ab. Mit diesem Modus lief der Treiber im Board-Test Schritt D (`../../board/fw_upload/SCHRITT_D.md`).

**Suchmodus (`cfg.scan_only`):** Grundeinstellungen wie in Schritt 4, abonniert ist aber nur das Suchereignis (Nr. 69). Danach prüft der Treiber, dass der Funk aus ist, schaltet ihn ein, prüft Funkzustand und Sendeleistung, sucht **einmal passiv**, schaltet den Funk wieder aus und meldet „bereit“. 20 Anfragen, jeder Join wird abgelehnt, nicht mit dem Abfragemodus kombinierbar. Bei jedem Fehler geht der Chip aus. Gezählt werden nur Meldungen und stärkstes Signal je Kanal, Netznamen und Adressen übernimmt der Treiber nicht. Gedacht für den ersten Funktest (`../../board/fw_upload/SCHRITT_E.md`), am echten Chip nicht geprüft.

Nach einem Fehler zeigen `fail_step`, `ans_step`, `ans_status` und `ans_value`, bei welcher Anfrage der Treiber aufgab und was die Firmware zuletzt antwortete. Das gilt in allen Betriebsarten.

### Ländercode

`cfg.country` ist im normalen Betrieb **Pflicht**. Es gibt keine Vorgabe im Code.

| Fall | Verhalten |
|---|---|
| zwei Großbuchstaben, zum Beispiel `DE` oder `SI` | geht unverändert an den Chip, bei jedem Chipstart neu |
| leer, ein Buchstabe, Kleinbuchstaben, Ziffern, ohne Endezeichen, `XX` (weltweit) | `bcm_drv_init()` gibt `BCM_INIT_COUNTRY` zurück. Der Chip wird nicht eingeschaltet, jeder Join wird abgelehnt. Ein späterer Aufruf mit gültigem Code gelingt |
| Chip lehnt das Land ab oder antwortet nicht | Start scheitert, Chip aus, `UP` wird nicht gesendet |
| Chip meldet ein anderes Land zurück | ebenso, Fehler `BCM_ERR_COUNTRY` |
| Abfragemodus | kein Land nötig, es wird keines gesendet |

- Geprüft wird nur die Form. Ob es das Land gibt und ob es zum Standort passt, entscheidet, wer es einstellt.
- Das Rücklesen darf zweimal mit Fehlerstatus scheitern (höchstens drei Versuche). Der Infineon-Treiber `wifi-host-driver` (Apache 2.0, Commit `bd99da7b`, nur gelesen) weist darauf hin, dass die Firmware nach dem Setzen kurz beschäftigt sein kann. Er setzt das Land ebenfalls vor `UP`.
- `[UNBEKANNT]` am echten Chip: ob die Firmware 5.90.230.38 das Land vor `UP` in dieser Form annimmt und zurückliefert. Befehl und 4-Byte-Form stammen aus NuttX, das sie erst nach `UP` nutzt. Lehnt der Chip ab, bleibt der Funk aus.

### Sendeleistung

`cfg.tx_dbm` ist im normalen Betrieb ebenfalls **Pflicht**: die gewünschte Obergrenze in ganzen dBm, ab 1. Der Treiber kürzt den Wert auf die kleinste der folgenden Grenzen. Den geltenden Wert zeigt `tx_qdbm` (Viertel-dBm).

| Grenze | Wert am Antennenanschluss | Herkunft |
|---|---|---|
| Modul EMW3166 | **13,5 dBm** | kleinste Angabe auf Seite 1 des Datenblatts (802.11n). Gilt für alle Standards, auch wenn 802.11b dort mehr erlaubt |
| EU-Länder (27 Codes) | 14 dBm | 20 dBm (100 mW) Strahlungsleistung nach Beschluss (EU) 2019/1345, Zeile 57c, und EN 300 328 V2.2.2, 4.3.2.2.3, abzüglich 6 dB für die Antenne. Der Abzug ist eigene Wahl |
| alle anderen Länder | 10 dBm | eigene, vorsichtige Wahl. Das ist **kein** Grenzwert des jeweiligen Landes |

In der EU gelten damit höchstens 13,5 dBm, sonst höchstens 10 dBm.

| Fall | Verhalten |
|---|---|
| Wert innerhalb der Grenze | geht unverändert an den Chip |
| Wert zu hoch, bis 127 | wird gekürzt, kein Fehler |
| 0 (nicht eingestellt) oder negativ | `bcm_drv_init()` gibt `BCM_INIT_TXPOWER` zurück, Chip bleibt aus, jeder Join wird abgelehnt |
| Chip lehnt ab, antwortet nicht oder meldet 0, mehr als verlangt oder Bit 31 | Start scheitert, Chip aus, `UP` wird nicht gesendet |
| Chip meldet weniger als verlangt | erlaubt |
| Grenze gilt nach `UP` nicht mehr | Start scheitert, Chip aus, kein Join. Der Funk war dann kurz eingeschaltet |
| Abfragemodus | kein Wert nötig, es wird keiner gesendet |

- **Befehl:** Variable `qtxpower`, 4 Byte, Viertel-dBm (NuttX, Linux `brcmfmac`, Infineon; nur gelesen).
- **Reihenfolge:** nach dem Land, damit ein Landwechsel den Wert nicht überschreiben kann, und vor `UP`, damit der Funk nie ohne Grenze läuft. Im Linux-Treiber `brcmsmac` eines verwandten Chips wird der Wert vor dem Einschalten gespeichert und mit den Grenzen von Platine und Land verglichen; der kleinste gilt. Dass die Firmware des BCM43362 das auch so macht, ist `[PLAUSIBEL]`.
- **Bit 31 wird nie gesetzt.** Linux `brcmfmac` setzt es (`WL_TXPWR_OVERRIDE`). Es hebt vermutlich die Grenzen der Firmware auf `[PLAUSIBEL]`. Der Simulator wertet es als Regelverstoß.
- `[UNBEKANNT]` am echten Chip: ob die Firmware 5.90.230.38 den Befehl **vor** `UP` annimmt (`brcmfmac` sendet ihn erst danach), ob sie ihn genau einhält und wie tief sie regeln kann. Lehnt sie ab, bleibt der Funk aus. Die abgestrahlte Leistung belegt nur eine Messung.
- **Unter 10 dBm Strahlungsleistung** verlangt EN 300 328 keine Reaktion auf belegte Kanäle (4.3.2.6.1). Da dieser Punkt offen ist (`../../board/fw_upload/NVRAM.md`, Punkt 2), sollte der erste Funkversuch `tx_dbm` so wählen, dass Wert plus Antennengewinn darunter bleibt, zum Beispiel 3 dBm bei bis zu 6 dB Gewinn. Der Treiber erzwingt das nicht.

`bcm_drv_step()` kehrt immer sofort zurück. Gemessen: höchstens 9 Buszugriffe je Schritt (Grenze 14), ein Firmware-Stück ist höchstens 2048 Byte groß.

### Netzbetrieb

`cfg.net` = 1 ergänzt den normalen Betrieb um das, was IP und MQTT brauchen. Ohne den Schalter bleibt der Ablauf wie zuvor. Der Übersetzungsschalter `BCM_NET=0` lässt den Code ganz weg.

| Punkt | Verhalten |
|---|---|
| MAC-Adresse | wird nach dem Einschalten gelesen und geprüft. Ohne gültige Adresse kein Betrieb (`BCM_ERR_MAC`) |
| Stille Verbindung | Nach 30 s ohne Rahmen fragt der Treiber den Funkzustand ab. Ein hängender Chip oder ein heimlich ausgeschalteter Funk fällt so nach rund 33 s auf |
| Guthaben | Ein Rahmen bleibt für Steuerbefehle frei, wie bei Linux `brcmfmac`. Wartet ein Datenrahmen 1 s, fragt der Treiber nach, weil die Antwort das Guthaben erneuert. Ob die echte Firmware das Guthaben so vergibt, ist `[UNBEKANNT]` |
| Grund eines gescheiterten Joins | `join_err`: Netz nicht gefunden, abgelehnt, Schlüssel falsch, Einstellung abgelehnt, Verbindung verloren |
| Kennwort | wird nach der Antwort des Chips auch aus dem Puffer gelöscht |

Falsche Zugangsdaten sind kein Ausfall des Chips und lösen die Sperre (`BCM_ST_LOCKED`) nicht aus.

## Tests

| Test | Prüft |
|---|---|
| S01, S02 | Start ohne Störung; mit Rücklesen, Ländercode, eigener Interruptleitung |
| S03 | acht Startfehler, je mit eigenem Fehlercode, Strom aus, Neustart beim nächsten Join |
| S04 | fehlende oder zu große Firmware, gekipptes Bit im Upload |
| S05 | Busfehler an jeder Stelle des Starts: 1140 mit Kernen im Reset, 1148 mit laufenden Kernen |
| S06, S07 | Join in beiden Ereignisreihenfolgen; falsches Kennwort, kein Netz, ungültige Eingaben |
| S08, S09 | Access Point schweigt; Trennen und neuer Join an 320 Zeitpunkten eines laufenden Joins |
| S10, S11 | verlorene, verspätete und doppelte Antworten; Fehlerstatus je Anfrage |
| S12 | Verbindungsverlust durch fünf Ereignisarten; Chip hängt |
| S13–S15 | kein Interrupt; unlesbare Rahmen; Sendeguthaben, 600 Datenrahmen als Echo |
| S16 | Busfehler an jeder Stelle des Joins: 49 bei sofortiger, 59 bei späterer Antwort |
| S17 | Überlauf der Millisekundenzeit an 400 Stellen von Start und Join, Ausschalten, NULL |
| S18 | ganze Kette ab `wifi_step`: verbinden, Abmeldung, 15-s-Frist, toter Chip |
| S19 | 300 Zufallsfolgen von Störungen; danach muss die Kette von selbst wieder verbinden |
| S20 | Verhalten des Simulators gegen die Messwerte vom Board; Takt und RAM-Zugriff 1 bis 500 ms nach Rücknahme der Anforderung; Gegenfall, in dem der Takt endet |
| S21 | Sperre nach drei gescheiterten Starts in Folge; hält gegen Join, Ausschalten und zweites `init()`; Aufheben |
| S22 | Sperre bei instabilem Chip: Ausfall nach 0 s bis knapp 10 min, gemischte Fehler, hängender Chip, Rücksetzen nach stabilem Betrieb, ganze Kette über zwei Stunden |
| S23 | Start der Firmware nach den Messwerten aus Schritt C: bereit nach 240 ms, erster Rahmen auf Kanal 1 mit Guthaben bis 6. Der Treiber sendet erst danach. Reiner Kopf auf Kanal 1 im Betrieb ändert nur das Guthaben. Startzeiten von 1 bis 2 900 ms, Fehler nach Ablauf der Frist von 3 s |
| S24 | Abfragemodus: genau drei Lesebefehle, Funk bleibt aus, Join abgelehnt. Funk schon an, verlorene Antwort, Fehlerstatus, zu kurze Antwort |
| S25 | Abfragen nach den Messwerten aus Schritt D: ohne Interrupt in höchstens 6 ms beantwortet, Interrupt-Status dabei `0x000200C0`, Startmeldung danach genau einmal quittiert. Spätere Antworten bis 99 ms, mit und ohne Interrupt |
| S26 | Ländercode: acht gültige und 16 ungültige Angaben, Reihenfolge vor `UP`, erneutes Setzen nach jedem Start, Chip lehnt ab, meldet ein anderes Land, antwortet nicht oder zu kurz, ist kurz beschäftigt; Abfragemodus ohne Land |
| S27 | Sendeleistung: alle Ländercodes mit allen 256 Werten gegen die Obergrenze, Werte innerhalb und über der Grenze, vier ungültige, Reihenfolge Land, Leistung, `UP`, erneutes Setzen nach jedem Start, Chip lehnt ab, meldet mehr, 0, Bit 31 oder zu wenig Byte, antwortet nicht, verliert die Grenze beim Einschalten; Abfragemodus ohne Wert |
| S28 | Suchmodus: Reihenfolge der 20 Anfragen, passiv, nur Ereignis 69, kein, fünf und 40 Netze, Ergebnisse vor der Antwort, danach Ruhe. Fehlerstatus und fehlende Antwort bei jeder Anfrage, Funk schon an, `UP` oder `DOWN` wirkungslos, Leistung nach `UP` verloren, Suche mit Fehler oder ohne Ende, Suchende zur falschen Zeit. Immer Chip aus, nie ein Join |
| S29 | Netzbetrieb: MAC-Adresse, Nachfrage bei Stille, hängender Chip, Funk heimlich aus, vier Fälle ohne brauchbare MAC-Adresse, fünf Gründe für gescheiterte Joins, Abmeldung durch den Access Point mit vier Ereignisarten, auch unter Last |
| S30 | Sperre im Netzbetrieb, mit `wifi_step` davor: gescheiterte Starts, wiederholt hängender Chip, Aufheben; eine stille, aber gesunde Verbindung gilt als stabil |
| S31 | Netz, das nie antwortet: 100 s Senden ohne Verlust der Steuerbefehle und ohne Neustart |
| S32 | Kennwort mit 63 Zeichen: Auch sein Ende bleibt nicht im Puffer |

Neun Gruppen laufen zusätzlich im Netzbetrieb. S01, S02 und S05 laufen zweimal: mit Kernen im Reset (wie am echten Chip) und mit laufenden Kernen (`cores_running`). So bleibt auch der Weg „laufenden Kern anhalten“ geprüft.

Die meisten Gruppen mit laufender Firmware laufen ein zweites Mal mit 3 ms Antwortzeit (`answer_ms`). So bleibt auch der Weg geprüft, auf dem der Treiber auf jede Antwort warten muss.

## Abgleich mit dem echten Chip

| Punkt | Simulator | Beleg |
|---|---|---|
| Kerne nach dem Reset | ARM und RAM-Kern im Reset, IOCTL 0 | gemessen |
| Grundtakt (ALP) nach Rücknahme der Anforderung | bleibt gemeldet (`0x40`), RAM und Kennung bleiben erreichbar | gemessen nach 1, 2, 10, 50, 100 und 500 ms. Ein Ende wurde nicht gefunden |
| Chip-RAM | 245 760 Byte ab Adresse 0 durchgehend beschreibbar | gemessen mit 5 Mustern |
| Kennung `0x18000000` | `0x1591A962`, auch byteweise und ohne 32-Bit-Kennzeichen | gemessen |
| `0x18000508` | Lesen scheitert, der nächste Zugriff geht wieder | gemessen |
| Interrupt-Status `0x18002020` | Startwert `0x00020000`, durch Schreiben löschbar | Startwert gemessen, Löschen angenommen |
| CCCR nach dem Reset | Werte vom Chip, Blockgrößen rücklesbar | gemessen |
| Funktion 0, Adresse `0x1FFFF` | liefert 0 ohne Fehler, zählt aber als Verstoß des Treibers | gemessen |
| Funktion 7 | Fehler | gemessen |
| Andere Register ohne 32-Bit-Kennzeichen | Verstoß | nicht gemessen |
| Funktion 1 und Grundtakt bereit | nach 2 und 3 ms | am Chip nach höchstens 0,3 ms, hier absichtlich länger |
| Firmware bereit (Funktion 2) | 240 ms nach dem Start des ARM-Kerns | gemessen in Schritt C |
| Schneller Takt | 4 ms nach der Anforderung | am Chip beim ersten Nachsehen (17 µs), hier absichtlich länger |
| Meldung der Firmware | Postfach `0x00040008`, Interrupt-Status `0x008200C0` | gemessen in Schritt C. Bedeutung von `0x00800000` und `0x00020000` nicht bekannt |
| Erster Rahmen | 12 Byte, nur Kopf, Nummer 0, Kanal 1, Guthaben bis 6 | gemessen in Schritt C. Die übrigen Kopffelder sind Annahme |
| Guthaben danach | immer 6 voraus | angenommen |
| Antworten auf Version und Funkzustand | Text der echten Firmware (5.90.230.38), Funk 0 bis `UP` | gemessen in Schritt D. Das Zeichen hinter dem Text ist angenommen |
| MAC-Adresse | erfundene lokale Adresse, anders als im NVRAM des Tests | am Chip gültig, Herstellerteil `C8:93:46`, anders als im NVRAM. Die echte Adresse steht absichtlich nicht im Repo |
| Antwortzeit | sofort (`answer_ms` = 0) | am Chip lag jede der drei Antworten beim ersten Nachsehen bereit (Schritt D). Für andere Befehle angenommen |
| Suche, `DOWN`, Suchereignis | Aufbau nach NuttX, Ergebnisse gleichmäßig auf Kanal 1 bis 13 verteilt | nicht gemessen |
| Interrupt-Status nach den Abfragen | `0x000200C0`, `0x00800000` verschwindet mit der ersten Anfrage | Endwert gemessen in Schritt D, der Zeitpunkt ist angenommen |
| Statusadresse am RAM-Ende | nur mit dem Schalter `shared` | am Chip `0x000214EC`, Statuswort 1 |

**Upload ohne Taktanforderung `[BEWIESEN]` für RAM-Zugriffe:** Der Treiber nimmt die Anforderung vor dem Upload zurück, NuttX ebenso. Auf dem Board liefen Schreiben und Lesen des ganzen Chip-RAM so ohne Fehler (Schritt A), ebenso der Upload der Chip-Firmware mit zweimaligem Zurücklesen (Schritt B, `../../board/fw_upload/SCHRITT_B.md`). Frühere Fassungen des Simulators ließen den Takt nach 1 ms enden; das war eine Annahme und ist widerlegt.

- `[UNBEKANNT]` Ob der Takt ohne Anforderung durchläuft oder der Chip ihn bei jedem Zugriff selbst einschaltet.
- Der Schalter `bus_needs_alp` behält den Gegenfall: Der Takt endet nach 1 ms, der innere Bus antwortet dann nicht. Der Start endet dabei sauber mit einem Busfehler (S20).

## Ergebnis

- `bcm_drv: 107 277 bestanden, 0 fehlgeschlagen` (davon 100 000 einzelne Sendeversuche in S31), mit ASan/UBSan (`-O1`) und mit `-O2`.
- NuttX am selben Simulator: startet und verbindet mit **0 Regelverstößen** (`sim_nuttx: 72 bestanden, 0 fehlgeschlagen`). Gleich bei beiden Treibern: alle 16 Anfragen von NuttX (der eigene Treiber sendet zusätzlich zwei für das Land und drei für die Sendeleistung), das gesamte Chip-RAM nach dem Upload und die verglichenen Register.
- Gegenprobe mit 25 absichtlich eingebauten Fehlern in Kopien von `bcm_drv.c`: Im ersten Durchgang blieben zwei unentdeckt (verbunden ohne Netz-Bestätigung, Zeitüberlauf in einer Wartezeit). Dafür sind Tests ergänzt (S06, S17), seitdem werden alle 25 erkannt. Nach dem Abgleich mit dem echten Chip kamen zehn weitere dazu (sieben im Simulator, drei im Treiber), alle erkannt, dann 15 für die Sperre, ebenfalls alle erkannt. Nach Schritt C kamen sieben dazu (drei im Treiber, vier im Simulator), alle von mindestens einem Test erkannt. Für den Abfragemodus kamen sechs im Treiber dazu, alle durch S24 erkannt, nach Schritt D sieben weitere (vier in Simulator und Host-Anbindung, drei im Treiber): alle von mindestens einem Test erkannt. Für den Ländercode kamen 14 im Treiber dazu. Einer blieb zunächst unentdeckt (Fehlerstatus beim Setzen ignoriert), S26 ist dafür ergänzt. Für die Sendeleistung kamen 15 dazu. Auch hier blieb einer zunächst unentdeckt (zu kurze Antwort gilt als bestätigt), S27 ist dafür ergänzt. Seitdem werden alle erkannt. Für den Suchmodus kamen 23 dazu. Zwei blieben zunächst unentdeckt, dafür sind Simulator und S28 ergänzt. Einer ist wirkungslos, weil eine zweite Prüfung denselben Fall abfängt. Für den Netzbetrieb kamen 12 dazu. Einer blieb zunächst unentdeckt (Kennwort im Puffer), dafür ist S32 ergänzt. Jetzt werden alle erkannt. Die Gegenprobe liegt nicht als Skript im Repo.
- Größe (Cortex-M4, `-Os`): `bcm_drv.c` 5 728 Byte, `bcm_frame.c` 952 Byte, RAM 1 984 Byte je Treiberinstanz. Firmware des Chips nicht mitgezählt.

Befund für die Anbindung: `wifi_step` ruft `init()` nach **jeder** Wartezeit auf. Nur der erste Aufruf von `bcm_drv_init()` startet den Chip, weitere ändern nichts. Sonst würde jeder Verbindungsabbruch einen neuen Firmware-Upload kosten. Die Shim-Funktion muss deshalb auch die Rückgabe 1 als Erfolg werten. Den Neustart nach einem Ausfall macht der Treiber selbst, bis die Sperre greift (`../../board/fw_upload/PLAN.md`, Abschnitt 7).

## Gewollte Unterschiede zu NuttX

| Punkt | NuttX | Eigener Treiber |
|---|---|---|
| Frist je Anfrage | 10 s | 3 s (Wiederholung bei beiden nach 1 s) |
| Ländercode | nach `UP` und nur, falls eingestellt | Pflicht, gesetzt und zurückgelesen **vor** `UP` |
| Sendeleistung | wird nie gesetzt | Pflicht, gekürzt, vor `UP` gesetzt und vor und nach `UP` geprüft |
| Join gilt als erfolgreich | nach dem Schlüssel-Ereignis | erst mit Netz- **und** Schlüssel-Ereignis |
| Verlorene Verbindung | Ereignis „Link“ nur mit Grund | auch ohne Grund, wenn das Link-Bit fehlt |
| Busfehler im Upload | Fehler an den Kernregistern werden nicht ausgewertet | jeder Busfehler beendet den Start |
| Ende von Firmware und NVRAM | liest bis zur Blockgrenze über das Feld hinaus | füllt mit Nullen auf |

## Grenzen

- Der Simulator enthält, was aus NuttX bekannt ist, und die Messwerte oben. Start, Upload und drei Leseabfragen sind mit `bcm_drv.c` am echten Chip belegt (Schritt D). Einstellungen, Ereignisse und Join sind es nicht. Dass NuttX daran fehlerfrei läuft, zeigt Übereinstimmung mit NuttX, **nicht** mit dem echten Chip.
- `enumerate()` steht für Kartensuche, 4-Bit-Umschaltung und Takt. Der echte Ablauf (CMD5, CMD3, CMD7; NuttX wartet nach dem Umschalten 500 ms) gehört zum SDIO-Teil in Stufe 3. Die hier simulierten 330 ms bis „bereit“ enthalten weder Bus- noch Rechenzeit und sind keine Vorhersage für das Board (gemessen: 950 ms bis zur ersten Abfrage). `../test_schritt_d.c` bildet diese Zeiten nach, mit passend gewählter Rechenzeit des STM32.
- Verzögerungen und Ereigniswerte des Simulators sind gewählt, nicht gemessen. Ausnahmen stehen im Abgleich.
- Ohne Netzbetrieb: Hängt der Chip, während nichts zu senden ist, bleibt die Verbindung scheinbar stehen (S12). Im Netzbetrieb deckt das die Nachfrage ab (S29).
- Nur WPA2-PSK mit AES. Suche nur im Suchmodus, passiv und ohne Netznamen. Kein Stromsparen. TCP/IP liegt darüber, siehe `../net_sim/README.md`.
