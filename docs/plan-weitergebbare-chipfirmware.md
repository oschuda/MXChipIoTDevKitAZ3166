# Plan: Chip-Firmware aus linux-firmware mit eigener WPA2-Anmeldung

Stand 2026-12-30. Status: **Entwurf mit eingearbeiteter Gegenprüfung (Abschnitt 8), noch nicht freigegeben.** Grundlage ist Firmware 0.7.2. Marken wie im übrigen Projekt: `[BEWIESEN]`, `[PLAUSIBEL]`, `[UNBEKANNT]`.

## 1. Ziel

Das AZ3166-Projekt soll sich an andere weitergeben lassen, ohne dass eine Datei mit ungeklärter Lizenz beiliegt.

| Baustein | heute | Ziel |
|---|---|---|
| Treiber auf dem STM32 | eigener Code, MIT | unverändert |
| Firmware im WLAN-Chip | `43362A2`, 5.90.230.38, Lizenz ungeklärt | `cyfmac43362-sdio.bin`, 5.90.254, Weitergabe erlaubt |
| WPA2-Anmeldung | im Chip | **eigener Code auf dem STM32** |
| Kalibrierdaten (NVRAM) | Herstellerdatei, Lizenz widersprüchlich | **offen, siehe Abschnitt 3** |

**Nicht Teil des Plans:** WPA3, geschützte Verwaltungsrahmen (PMF), TKIP, eigene Chip-Firmware, Funkzulassung.

**Lohnt sich das?** Für den privaten Betrieb mit HomeSphere nicht: Dort reicht 0.7.2, sobald der 8-Stunden-Lauf bestanden ist. Der Umbau lohnt sich nur, wenn das Projekt für das AZ3166 an andere weitergegeben wird. Für ein verkauftes Gerät ist ein vorzertifiziertes Funkmodul (z. B. ESP32) der bessere Weg, siehe Abschnitt 6.

## 2. Was gesichert ist

| Aussage | Marke | Beleg |
|---|---|---|
| Die Datei gehört zum offiziellen Paket linux-firmware: 202 623 Byte, SHA-256 `24e9c2eb18628f855e8d9453cdef2cf66ba06ee0dcfa9c664adce144e7ca2c5f` | `[BEWIESEN]` | geladen und geprüft 2026-12-30 |
| `LICENCE.cypress` erlaubt Vervielfältigung und Verteilung in Binärform, „solely for use in connection with Cypress integrated circuit products“. Ändern und Zurückentwickeln sind verboten | `[BEWIESEN]` (Text) | `WHENCE` und Lizenztext |
| Ihre Kennung lautet `43362a2-roml/sdio-g-cdc-11n-p2p-pno-nosupwpa`: gleicher Chip, gleicher Protokollstil (CDC), **ohne WPA2-Anmeldung** | `[BEWIESEN]` (Kennung) | Versionstext in der Datei |
| Sie passt in den vorhandenen Flash-Bereich (Sektoren 6 und 7) und in das RAM des Chips | `[BEWIESEN]` (Rechnung) | 202 623 < 213 732 Byte |
| Linux betreibt den Chip so: Anmeldung auf dem Host, Schlüssel per `wsec_key` an den Chip | `[BEWIESEN]` (Quelltext) | `brcmfmac`, v6.6, ISC-Lizenz, nur gelesen |
| Der Kryptoteil braucht rund 1,8 KB Programm und 0,5 KB RAM (`-Os`) | `[BEWIESEN]` für einen Versuch | Cortex-M4-Übersetzung; PBKDF2 und Key Unwrap rechnen je ein bekanntes Prüfbeispiel richtig |
| Frei bis zur Grenze von 131 072 Byte: 8 528 Byte | `[BEWIESEN]` | 0.7.2 hat 122 544 Byte |
| Reserve: Nur lwIP mit `-Os` statt `-O3` übersetzt (23 Dateien) spart im fertigen Abbild 14 680 Byte | `[BEWIESEN]` (Größe), Verhalten am Board ungeprüft | Probe-Build 2026-12-30: 122 480 → 107 800 Byte |
| Bereits im Abbild: SHA-256 und Hardware-Zufall. Nicht vorhanden: SHA-1, HMAC, AES | `[BEWIESEN]` | Symboltabelle von 0.7.2 |
| Für den BCM43362 führt linux-firmware keine eigene Datei mit Regulierungsdaten (CLM) | `[BEWIESEN]` | `WHENCE` |
| Die Sende- und Kanaltabellen stecken daher in der Chip-Firmware und können von 5.90.230.38 abweichen | `[PLAUSIBEL]` | Folgerung, Prüfung in Stufe 5 |
| Eine Sicherung des heutigen Chip-Bereichs liegt vor. Firmware und Kalibrierdaten darin haben die erwarteten Prüfsummen | `[BEWIESEN]` | geprüft 2026-12-30, 262 144 Byte auf dem CM4 |
| Die Datei läuft auf dem EMW3166 des AZ3166 | `[UNBEKANNT]` | erst am Board prüfbar |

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
- 8 KB reichen voraussichtlich, aber mit wenig Luft. Deshalb entscheidet ein festes Tor (Stufe 3) und nicht die Schätzung.
- Der STM32F412RG hat 1 MB Flash. Die nächste harte Grenze ist der Chip-Bereich ab `0x08040000` (262 144 Byte). Sektor 5 ließe sich freigeben, das wäre aber eine eigene Entscheidung.
- Einen Bootloader oder Wiederherstellungsbereich gibt es nicht. Wiederhergestellt wird über ST-LINK, dafür muss kein Platz frei bleiben.

## 3. Vorab zu klären: Das Ziel hängt auch an den Kalibrierdaten

**Die neue Chip-Firmware allein macht das Projekt noch nicht weitergebbar.** Der Chip braucht zusätzlich 1 066 Byte Kalibrierdaten (NVRAM). Für die vorhandene Datei gibt es zwei widersprüchliche Lizenzangaben (ADR-08, E4). Die NVRAM-Dateien in linux-firmware gehören zu anderen Platinen und passen nicht: Falsche Werte können Sendeleistung und Frequenz verfälschen.

| Weg | Bewertung |
|---|---|
| **A: Nicht mitliefern.** Der Empfänger lädt die Datei selbst aus dem öffentlichen Quellpaket des Herstellers. Ein Werkzeug prüft die Prüfsumme und baut den Flash-Bereich auf seinem Rechner | **Empfohlen.** Technisch klein, kein Funkrisiko, denn es sind dieselben Werte wie heute. Ein Einrichtungsschritt bleibt beim Empfänger. Ob er die Datei nutzen darf, bleibt rechtlich offen |
| B: Beim Hersteller (MXCHIP, Infineon) schriftlich anfragen | Einzige Lösung, mit der sich alles beilegen lässt. Hebt die Entscheidung D12 auf |
| C: Eigene Werte messen (Variante B) | Braucht ein HF-Labor, heute nicht verfügbar |

Weg A und B schließen sich nicht aus. Die technischen Schritte unten sind für beide gleich.

**Stand je Bestandteil:**

| Bestandteil | Weitergabe kostenlos | Verkauf |
|---|---|---|
| Eigener Code samt WPA2-Anmeldung (MIT) | frei | frei |
| `cyfmac43362-sdio.bin` mit Lizenztext | nach Lizenztext erlaubt, Zuordnung zum Chip offen | **blockiert** bis zur rechtlichen Prüfung |
| Kalibrierdaten (NVRAM) | **blockiert**, nur Weg A oder B | **blockiert** bis zur Antwort des Herstellers |
| Heutige Chip-Firmware `43362A2` | **blockiert** | **blockiert** |
| Regulierungsdaten (CLM) | keine eigene Datei | keine eigene Datei |

**Weitere Rechtsfrage:** Der BCM43362 stammt von Broadcom, das Geschäft ging 2016 an Cypress und später an Infineon. Ob jeder verbaute Chip als „Cypress integrated circuit product“ zählt, muss vor einem **Verkauf** fachkundig geprüft werden. Dieser Plan ist keine Rechtsberatung.

## 4. Lösung im Überblick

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
| `sys_blob.c/.h` | Zwei erlaubte Fassungen der Chip-Firmware, jede mit Länge und SHA-256. Alles andere bleibt gesperrt |
| `sys_netapp.c`, `phase2_main.cpp` | Zufallsgenerator an `wpa2` anbinden, Statuszeile `WPA2:` |
| `tools/blob_area.py` | neue Fassung als bekannte Datei |
| `tests/host/chip_sim`, `build.sh`, `gegenprobe_sys.py` | Simulierter Router mit echter WPA2-Aushandlung, neue Tests |

### Festlegungen

1. **Ein Anmeldeweg für beide Chip-Firmwares.** Zwei Wege würden doppelt Speicher und Tests kosten. Der alte Weg bleibt in 0.7.2 erhalten, das ist zugleich die Rückfallversion.
2. **Der PMK wird vor dem Verbinden berechnet**, denn der Router wartet nur kurz auf Nachricht 2. Der Prozessor läuft mit 16 MHz. 16 384 Rechenblöcke dauern geschätzt 1,5 bis 2,6 s `[PLAUSIBEL]`. Deshalb rechnet jeder Schritt der Hauptschleife nur wenige Runden (Ziel: unter 5 ms). Das Ergebnis bleibt bis zur nächsten Änderung der WLAN-Daten im RAM. Wiederverbinden kostet dann nichts.
3. **Nur WPA2-PSK mit AES (CCMP).** Router im Mischbetrieb mit TKIP als Gruppenschlüssel werden mit klarer Meldung abgelehnt.
4. **Texte in `status` bleiben, wie sie sind**, weil MXFlash sie auswertet. `WPA2:` kommt als neue Zeile dazu.
5. **Register, Topics und Konfigurationssatz ändern sich nicht.** HomeSphere merkt vom Umbau nichts.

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

### Stufe 0: Ausgangslage sichern

- 8-Stunden-Lauf mit 0.7.2 abschließen. **Er läuft noch nicht**, sondern startet auf dein Zeichen. Bis zum Ende bleibt das Board unverändert.
- Nachweis: Protokoll über volle 8 Stunden, getrennt nach WLAN-Ausfällen, gescheiterten Verbindungsversuchen und Modbus-Fehlern.
- MXFlash mit 0.7.2 bauen. Damit gibt es eine fertige Rückfallversion.
- Entscheidung zu den Kalibrierdaten (Abschnitt 3).
- ADR-08 um die neue Chip-Firmware ergänzen: Herkunft, Lizenz, Prüfsumme. Die Datei selbst kommt nicht ins MIT-Repository.

**Ergebnis:** bekannte, wiederherstellbare Grundlage.

### Stufe 1: Kryptobausteine (nur Host)

- SHA-1, HMAC, PBKDF2, PRF, AES und Key Unwrap schreiben, eigener Code nach den Normen.
- Prüfen gegen veröffentlichte Beispiele: FIPS 180, RFC 2202, RFC 3394, FIPS 197 und die PBKDF2-Beispiele aus IEEE 802.11.
- Zusätzlich gegen Python auf dem CM4 mit mindestens 1 000 zufälligen Eingaben.

**Weiter, wenn:** alle Beispiele stimmen und der Code unter 2,5 KB bleibt.

### Stufe 2: Aushandlung (nur Host)

- `wpa2.c` mit allen Regeln aus Abschnitt 4.
- Gegenstelle: ein im Test selbst geschriebener Router, der `wpa2.c` nicht mitbenutzt.
- **Unabhängige Gegenprüfung:** Aushandlung gegen das echte Programm `hostapd` auf dem CM4 mit einer rein virtuellen Funkkarte (`mac80211_hwsim`), ohne echten Funk. Das Kernelmodul ist auf dem CM4 vorhanden, `hostapd` fehlt. Modul laden und `hostapd` installieren braucht deine Zustimmung. Ersatz: Vergleich mit einer veröffentlichten Beispielaufzeichnung.
- Zufällig verfälschte Rahmen mit Speicherprüfung (ASan, UBSan).

**Weiter, wenn:** Anmeldung und Schlüsselwechsel fehlerfrei laufen und jede Sicherheitsregel ihre Gegenprobe erkennt.

### Stufe 3: Einbau in den Treiber (nur Host)

- Join-Folge umbauen, Simulator erweitern: Chip mit und ohne eigene Anmeldung, verlorene und doppelte Nachrichten, falsches Kennwort, Schlüsselwechsel unter Last, Ausfall mitten in der Aushandlung.
- Alle bisherigen Tests und Gegenproben, Crossbuild, Größe und RAM messen.

**Entscheidungstor vor dem ersten Flashen.** Zuerst muss alles grün sein, dann zählt die gemessene Größe:

| Frei bis 131 072 Byte | Entscheidung |
|---|---|
| mindestens 4 096 Byte | **Go**, lwIP bleibt unverändert |
| weniger, oder zu groß | lwIP auf `-Os`. Das ändert den zeitlichen Ablauf, deshalb **eigene Version** ohne WPA2-Umbau und eigene Laststunde am Board (mit Freigabe), erst danach weiter |
| auch mit `-Os` unter 4 096 Byte | **No-Go.** Kein stilles Streichen von Funktionen. Dann entscheidest du zwischen Sektor 5, weniger Umfang und Zielmodul |

Dazu die Rechenzeit: höchstens 5 ms je Schritt der Hauptschleife. Am Host geht das nur über die Zahl der Runden je Schritt, der echte Wert kommt in Stufe 4.

### Stufe 4: Am Board mit der heutigen Chip-Firmware · **Freigabe 1**

Hier ändert sich nur unser Code. Die eingebaute Anmeldung des Chips wird mit `sup_wpa = 0` abgeschaltet.

1. Firmware 0.8.0 aufspielen, Konfiguration bleibt erhalten.
2. Verbinden, falsches Kennwort, Router aus und ein, Rechenzeit des PMK messen.
3. Schlüsselwechsel des Routers abwarten oder auslösen.
4. Rechenzeit je Schritt (Grenze 5 ms) und Zeit von Nachricht 1 bis Nachricht 2 messen.
5. Eine Stunde Last wie bei 0.7.2.

**Weiter, wenn:** keine Ausfälle, kein Messwertverlust durch die Anmeldung und mindestens ein überstandener Schlüsselwechsel. **Rückweg:** 0.7.2 aufspielen.

**Unsicher:** Ob die heutige Chip-Firmware EAPOL-Rahmen nach dem Abschalten an den STM32 weiterreicht, ist `[UNBEKANNT]`. Tut sie das nicht, entfällt Stufe 4, und der erste Test findet in Stufe 5 statt.

### Stufe 5: Neue Chip-Firmware am Board · **Freigabe 2**

Hier ändert sich nur der Flash-Bereich in den Sektoren 6 und 7.

1. Vorher: Sicherung des heutigen Bereichs erneut gegen das Board vergleichen (nur lesend). Die Datei selbst ist geprüft.
2. Schreibweg festlegen. Vorhanden ist `tools/write-blob-area.sh` (OpenOCD). Das Board hängt zurzeit am PC und müsste dafür voraussichtlich an den CM4.
3. **Abfragemodus:** SDIO-Start, Laden und Rücklesen, Version und Adresse abfragen. Funk bleibt aus. Hier zeigt sich, ob Startfolge und Kalibrierdaten zur neuen Fassung passen.
4. **Suchmodus:** einmal passiv suchen, kein Senden.
5. Land und Sendeleistung setzen und zurücklesen, Kanalliste mit der alten Fassung vergleichen. **Bestätigt der Chip die Begrenzung nicht, bleibt der Funk aus** (vorhandene Sperre).
6. Verbinden, danach dieselben Prüfungen wie in Stufe 4.

**Abbruch, wenn:** Kalibrierdaten nicht angenommen werden, Land oder Leistung nicht bestätigt werden oder der Empfang deutlich schlechter ist als vorher. **Rückweg:** alten Bereich und 0.7.2 zurückspielen.

### Stufe 6: Dauerprüfung

- Eine Stunde Last, dann 8 Stunden unter denselben Bedingungen wie der Vergleichslauf aus Stufe 0.
- Verglichen werden Ausfälle, SDIO-Fehler, Modbus-Antwortzeiten, verlorene Messwerte und die Zahl der Schlüsselwechsel.

**Bestanden, wenn:** nicht schlechter als 0.7.2 und jeder Schlüsselwechsel ohne Verbindungsabbruch.

### Stufe 7: Weitergabe

- MXFlash bekommt „Board vollständig einrichten“: ein Abbild aus Firmware und Chip-Bereich, auf dem Rechner des Empfängers zusammengesetzt. Bei Weg A wählt oder lädt er die Kalibrierdaten selbst, MXFlash prüft die Prüfsumme.
- **Zu prüfen:** Ein zusammenhängendes Abbild überschreibt auch Sektor 5 mit alten Herstellerdaten. Vorher klären, dass dort nichts gebraucht wird. Die Einstellungen (Sektoren 10 und 11) müssen erhalten bleiben. **Freigabe 3** für den Versuch am Board.
- `LICENCE.cypress` und Herkunftsangabe liegen dem Installer bei. Die Datei bleibt unverändert und wird als Fremdbestandteil gekennzeichnet, nicht als MIT.
- `THIRD-PARTY-NOTICES`, Clean-Room-Nachweis (Vergleich mit `brcmfmac` und `hostapd`), Hilfe, README und Changelog nachziehen.

**Ergebnis:** Installer, dem keine Datei mit ungeklärter Lizenz beiliegt.

## 6. Risiken

| Risiko | Einschätzung | Gegenmaßnahme |
|---|---|---|
| Neue Chip-Firmware läuft mit unseren Kalibrierdaten nicht oder schlecht | mittel | Stufe 5 beginnt ohne Senden, Rückweg liegt bereit |
| Einzelne Befehle verhalten sich anders als bei 5.90.230.38 | mittel | jede Antwort wird schon heute geprüft, Fehler nennen den Schritt |
| Alte WLAN-Ausfälle kehren zurück, weil sich das Zeitverhalten ändert | mittel | gleiche Messung wie bei 0.7.2, Auslesen des Chip-Speichers ist eingebaut |
| Sicherheitsfehler in der eigenen Anmeldung | gering, aber folgenschwer | Regeln aus Abschnitt 4, unabhängige Gegenstelle, Gegenproben |
| Schlüsselwechsel scheitert erst nach Stunden | mittel | kurzer Wechselabstand am Testrouter, danach Dauerlauf |
| Speicher reicht nicht | mittel ohne `-Os`, gering mit | Entscheidungstor in Stufe 3, gemessene Reserve von 14 680 Byte |
| Kalibrierdaten bleiben ungeklärt | **hoch** | Weg A, bei Verkaufsabsicht Weg B |

**Grenze des Plans:** Auch danach fehlt für ein verkaufbares Gerät die Funk- und EMV-Zulassung. Das WLAN-Modul ist beim Händler Seeed als eingestellt geführt, der Chip wird für Neuentwicklungen nicht mehr empfohlen. Für ein Produkt bleibt ein zugelassenes ESP32-Modul die bessere Grundlage.

## 7. Was du entscheiden oder beitragen musst

| Wann | Was |
|---|---|
| vor Stufe 1 | Kalibrierdaten: Weg A (Empfehlung) oder Weg B |
| Stufe 0 | „Lauf starten“ für den 8-Stunden-Lauf |
| Stufe 2 | Zustimmung zu `hostapd` und der virtuellen Funkkarte auf dem CM4 |
| Stufe 3 | Entscheidung nur, falls das Tor „No-Go“ ergibt |
| Stufe 4, 5, 7 | je eine Freigabe für das Board; in Stufe 5 gegebenenfalls Umstecken an den CM4 |
| Stufe 4 bis 6 | Schlüsselwechsel am Router verkürzen, falls er das zulässt |

Reihenfolge: Alle Stufen beginnen **nach** dem 8-Stunden-Lauf. Auf dem CM4 laufen Broker und Messung, Übersetzen und Testen würden den Vergleich verfälschen.

## 8. Eingearbeitete Gegenprüfung

| Einwand | Ergebnis | Folge im Plan |
|---|---|---|
| 8 KB sind zu knapp für WPA2 | **Teilweise richtig.** Die Krypto braucht gemessen 1,8 KB, AES-CCM und TKIP entfallen auf dem STM32. Die Luft ist aber gering | Byte-Budget, Entscheidungstor |
| Einsparung bei lwIP wird zu spät eingerechnet | **Berechtigt.** Jetzt am fertigen Abbild gemessen: 14 680 Byte | fester Teil des Tors, eigene Version |
| Neue Datei ist kein einfacher Tausch | **Richtig.** Startfolge, Kalibrierdaten und Regulierungstabellen sind am Board ungeprüft | Stufe 5 in Teilschritten, Funk zuerst aus |
| Kalibrierdaten sind das eigentliche Hindernis | **Richtig** | Abschnitt 3, Tabelle je Bestandteil |
| Für den privaten Stand unnötig, für den Verkauf besser ein fertiges Funkmodul | **Richtig** | Abschnitte 1 und 6 |
| Erst den laufenden 8-Stunden-Lauf beenden | **Richtig**, der Lauf ist aber noch nicht gestartet | Stufe 0, alle Arbeiten danach |
| Handshake zuerst am Host, dann Tor vor dem Flashen | **Übernommen** | Stufen 1 bis 3 |

## 9. Quellen

- linux-firmware: `https://gitlab.com/kernel-firmware/linux-firmware` (`WHENCE`, `LICENSES/LICENCE.cypress`, `cypress/cyfmac43362-sdio.bin`)
- Linux `brcmfmac` v6.6, `cfg80211.c` und `fwil_types.h` (ISC, nur gelesen)
- IEEE 802.11 (Aushandlung und Schlüsselableitung), RFC 2202, RFC 3394, FIPS 180-4, FIPS 197
- Projektintern: [ADR-08](adr/ADR-08-lizenzpruefung.md), [NVRAM Variante B](compliance/nvram-variante-b.md), [WLAN-Diagnose](wlan-diagnose.md), [Speicherbudget](speicherbudget.md)
