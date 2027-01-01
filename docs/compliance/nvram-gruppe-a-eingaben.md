# NVRAM Variante B: Eingabeblatt für Gruppe A (zum Ausfüllen)

> **Zurückgestellt (Vermerk 2027-01-01).** Gehört zu [NVRAM Variante B](nvram-variante-b.md), die derzeit nicht gebraucht wird. Die Firmware liest die Kalibrierdaten aus dem Werksbestand des eigenen Boards.

**Stand:** 2026-12-17, Basis `57ba942` · Bezug: `docs/compliance/nvram-variante-b.md`, `docs/compliance/nvram-b.params`, ADR-08 E4.

## Stand der Gruppe-A-Punkte (Fortschreibung 2026-12-17, zweite Entscheidungsrunde)

| Schlüssel | Stand | Wert |
|---|---|---|
| `macaddr` | **entschieden** (Projektinhaber, Policy B, Abschnitt 2.2), **fest im NVRAM-Blob vorgesehen** | `02:ED:00:00:00:01` |
| `ccode` | **entschieden** (Projektinhaber), Hinweis zur Schreibweise in 2.1 | `de` |
| `aa2g` | **offen**: Die bisherigen Fotos reichen für eine sichere Aussage zur Bestückung nicht aus (Angabe des Projektinhabers); Nahaufnahme und Abgleich mit Schaltplan oder Bestückungsdoku stehen aus (Abschnitt 1.1) | – |
| `xtalfreq` | **offen**, solange kein belegter Hardware- oder Dokumentationsnachweis vorliegt (Abschnitt 1.2) | – |
| übrige Schlüssel (alle Gruppen) | **offen**, kein Raten, kein Schätzen | – |
| Quellenfreigabe | **bestätigt** für die lesenden Referenzquellen (Abschnitt 3); `wifi-host-driver` und Hersteller-NVRAM-Dateien bleiben ausgeschlossen | – |
| Anfrage an MXCHIP oder Infineon | **wird nicht gestellt** (Entscheidung Projektinhaber 2026-12-17) | – |

**In `nvram-b.params` stehen jetzt genau zwei Werte** (`macaddr`, `ccode`). Alle **Meta-Angaben** (`quelle_art`, `quelle`, `begruendung`, `hf_geprueft`) und alle übrigen 25 Schlüssel bleiben OFFEN. `python3 tools/nvram_b.py check docs/compliance/nvram-b.params` meldet **69 offene Punkte** (vorher 71), Exit 1: Es gibt weiterhin **keinen verwendbaren eigenen NVRAM**.

**Zweck:** Strukturierte Eingaben des Projektinhabers für die Gruppe-A-Punkte, sobald Board und Unterlagen vorliegen. Aus den ausgefüllten Feldern trage ich die Werte und Meta-Angaben in `nvram-b.params` ein. Bis dahin steht dort alles auf OFFEN.

**Regeln (unverändert):**
- Kein Wert aus den Herstellerdateien (`board/AZ3166`, `board/MK3166`, WICED) wird übernommen oder aus ihnen „bestätigt“. Kein geschätzter Wert.
- Jeder Block braucht `quelle_art` (`board-doku`, `messung`, `spezifikation`), `quelle`, `begruendung` und `hf_geprueft` (`ja JJJJ-MM-TT Name`, von Ihnen gesetzt).
- Nach dem Eintragen: `python3 tools/nvram_b.py check docs/compliance/nvram-b.params`. Gruppe A allein macht den NVRAM **nicht** verwendbar (Gruppen B und C bleiben offen).

## 1. Sichtprüfung und Hardware-Unterlagen

### 1.1 Antennenbestückung (Block `antenne`, Schlüssel `aa2g`)

**Was das Datenblatt sagt (`EMW3166-DS0047EN`, Abschnitt 4.1, `BEWIESEN`):** Das Modul hat **einen** Antennenweg. Standard ist die Leiterplattenantenne (EMW3166-P). Durch Umlöten eines 0-Ω-Widerstands (0402) wird auf eine U.F.L-Buchse (EMW3166-E) oder das Antennenpad (Pin 41) umgeschaltet. MXCHIP übernimmt dafür laut Datenblatt keine Verantwortung.

| Feld | Eintrag |
|---|---|
| Modulbezeichnung auf dem Board (Aufdruck) | |
| Antennenvariante laut Sichtprüfung | ☐ Leiterplattenantenne ☐ U.F.L-Buchse ☐ Antennenpad ☐ unklar |
| Foto der Widerstandsstellung (Dateiname, Aufnahmedatum) | |
| Foto zeigt den Widerstand in der Stellung wie im Datenblatt-Bild (rot, blau oder gelb) | ☐ rot (PCB) ☐ blau (U.F.L) ☐ gelb (Pad) |
| Außen angeschlossene Antenne? (Typ, Gewinn laut Hersteller, Datenblatt) | |
| Board wurde seit Lieferung verändert? | ☐ nein ☐ ja: |
| Bestückungsplan oder Schaltplanblatt als Beleg (Blatt, Datum) | |

**Stand `aa2g`: offen.** Die vorhandenen Fotos erlauben keine sichere Aussage zur Bestückung (Angabe des Projektinhabers). Noch auszuführen:
1. **Scharfe Makroaufnahme** des Bereichs **oben links zwischen Funkmodul und Antennenpfad** (Stelle der 0-Ω-Widerstände), gut ausgeleuchtet, senkrecht von oben, mit Maßstab oder Beschriftung der Position.
2. **Abgleich mit Schaltplan oder Bestückungsdokumentation** (Schaltplan EVK3166MS, Bestückungsplan des Boards): Position und Bezeichnung des Antennenwiderstands, Stellung laut Plan.
3. Gegenprüfung der Stellung mit der Bildvorlage im Datenblatt (Abschnitt 4.1).
Bis dahin bleibt `aa2g` OFFEN; die Zahl der Antennenwege (einer) allein ist nicht der Wert des Schlüssels.

**Hinweis zur Kodierung:** Das Datenblatt nennt nur die Zahl der Antennenwege. Wie `aa2g` kodiert wird (laut FreeBSD `nvram_map` eine Bitmaske der vorhandenen Antennen, `PLAUSIBEL`), muss eine freigegebene Quelle aus Abschnitt 3 belegen. **Antennengewinn (`ag0`) gehört nicht in Gruppe A** (Messung oder Antennendatenblatt, Gruppe B).

→ Übertrag in `nvram-b.params`: `[block antenne]`: `quelle_art`, `quelle`, `begruendung`, `aa2g`.

### 1.2 Quarztakt (Block `takt`, Schlüssel `xtalfreq`)

**Was die Unterlagen sagen:** Das Blockdiagramm des Datenblatts nennt einen „26 MHz OSC“ am WLAN-Teil (`PLAUSIBEL`, ob das der Takt des WLAN-Chips ist; der Mikrocontroller nutzt laut Referenz ebenfalls 26 MHz, REF-002). Das Modul ist im Schaltplan des Boards eine geschlossene Einheit, der Quarz ist dort nicht abgebildet `UNBEKANNT`.

| Feld | Eintrag |
|---|---|
| Beleg für 26 MHz am WLAN-Chip | ☐ Datenblatt (Seite/Abschnitt: ) ☐ Schaltplanblatt (Blatt: ) ☐ Auskunft MXCHIP (Datum, Text) ☐ Messung am Quarz (Gerät, Wert) |
| Fundstelle genau (Dokument, Seite, Abbildung/Tabelle) | |
| Bestätigung, dass der Wert für den **WLAN-Chip** und nicht nur für den Mikrocontroller gilt | ☐ ja, weil: ☐ unklar |
| Einheit und Schreibweise des Schlüssels `xtalfreq` (kHz?) | aus freigegebener Quelle (Abschnitt 3) zu belegen: |

**Stand `xtalfreq`: offen.** Es liegt kein belegter Nachweis vor, dass der WLAN-Chip mit 26 MHz arbeitet und wie der Schlüssel kodiert wird. Kein Raten, kein Schätzen. Die Übrigen Gruppe-A-Parameter (soweit weitere hinzukommen) bleiben ebenfalls offen, bis ein Beleg vorliegt.

**Nicht Gruppe A:** `logen_mode` (Bedeutung `UNBEKANNT`, Gruppe C) und die Prüfung des Frequenzfehlers (Messung, Gruppe B).

→ Übertrag: `[block takt]`: `quelle_art`, `quelle`, `begruendung`, `xtalfreq` (`logen_mode` bleibt OFFEN).

## 2. Entscheidungen des Projektinhabers

### 2.1 Ländercode (Block `land`, Schlüssel `ccode`): entschieden

Hintergrund (`BEWIESEN`): Die Hersteller-Vorlagen tragen **kein Land**. Der Treiber verlangt ein Land im normalen Betrieb, setzt es vor dem Einschalten des Funks und liest es zurück (nur auf dem Host geprüft). Ohne Land ist unbekannt, welche Kanäle und Leistungen die Firmware zulässt (`NVRAM.md`). In der EU sind die Kanäle 1 bis 13 nutzbar; EN 300 328 und Beschluss (EU) 2019/1345 begrenzen die Leistung im 2,4-GHz-Band (EIRP 20 dBm).

| Feld | Entscheidung |
|---|---|
| **`ccode`** | **`de`** (Entscheidung des Projektinhabers 2026-12-17, für den lokalen Test in Deutschland) |
| Quelle für `quelle_art` | `spezifikation` (Regulierung für Deutschland und die EU); Fundstelle (Norm, Abschnitt) von Ihnen einzutragen, **noch nicht eingetragen** |
| Zulassung des Moduls | CE0700, FCC ID P53-EMW3166 laut Datenblatt gelten für das Modul **wie von MXCHIP geliefert**; ob eigene Firmware und eigener NVRAM sie einschließen, ist `UNBEKANNT`. Da keine Anfrage gestellt wird, bleibt das offen |

**Auffälligkeit (bitte beachten):** Die **Kleinschreibung** `de` weicht von der Schreibweise im Treiber ab. `cfg.country` des Treibers und der Konfigurationscode verlangen **zwei Großbuchstaben** (`bcm_country_valid`, `edge_config.c`: `'A'` bis `'Z'`, also `DE`). Ob der Chip den NVRAM-Schlüssel `ccode` auch in Kleinschreibung annimmt und ob er Groß- und Kleinschreibung gleich behandelt, ist **`UNBEKANNT`** und nur mit laufender Firmware prüfbar. Im Betrieb bleibt der Wert im NVRAM ohnehin ein **Standard**: Der Treiber setzt das Land vor dem Einschalten des Funks selbst (`DE`) und liest es zurück. Ich habe `de` wie entschieden eingetragen und nichts verändert; die Gegenprüfung bleibt auf dem Prüfplan.

→ Übertrag erfolgt: `ccode = de` steht in `nvram-b.params` (Block `land`), Meta-Angaben OFFEN.

### 2.2 MAC-Adresse (Block `adresse`, Schlüssel `macaddr`): entschieden

Hintergrund (`NVRAM.md`): In beiden Hersteller-Vorlagen steht eine **Platzhalter**-Adresse. In Schritt D meldete der Chip eine **andere, gültige** Adresse mit dem Herstelleranteil des Modulherstellers; das spricht für eine im Chip oder Modul hinterlegte eigene Adresse (`PLAUSIBEL`). Ob der Schlüssel für den Betrieb nötig ist, ist `UNBEKANNT` und erst mit laufender Firmware prüfbar (braucht geklärte Lizenz und eigene Freigabe).

**Entscheidung des Projektinhabers:** Policy B, fester lokal verwalteter Wert.

| Feld | Eintrag |
|---|---|
| **`macaddr`** | **`02:ED:00:00:00:01`** |
| Aufbau | erstes Oktett `0x02`: Bit 0 = 0 (**Unicast**), Bit 1 = 1 (**lokal verwaltet**, kein Herstelleranteil); zweites Oktett `0xED` als Kennung für Evolved Digital; Rest `00:00:00:01` als laufende Nummer, hier Gerät 01 |
| Vorgeschlagene Quelle für `quelle_art` | `spezifikation`: IEEE Std 802, Definition des U/L-Bits (Abschnitt von Ihnen bei der Übernahme zu bestätigen; ich habe die Fundstelle nicht geprüft) |
| Begründung | Keine Platzhalter aus den Herstellerdateien; kein Herstellerbereich (OUI) fremd belegt; deterministisch und nachvollziehbar |
| Schreibweise | Der Wert steht mit **Doppelpunkten**, wie in `NVRAM.md` (Notation der Hersteller-Adresse) und im Testaufbau (`macaddr=02:00:00:00:00:01` in `tests/host/test_schritt_d.c`, ein Testwert, kein Beleg für den Chip-Parser). Das Werkzeug `nvram_b.py` akzeptiert druckbares ASCII, also auch `-`. **Ob der Parser der Chip-Firmware `-` statt `:` annimmt, ist `UNBEKANNT`; verwenden Sie `:` und prüfen Sie die Schreibweise, sobald ein Test mit laufender Firmware freigegeben ist** |
| Prüfung des Parsers (`:` gegen `-`) | ☐ ausstehend, nur mit laufender Firmware möglich (Lizenz und Freigabe nötig) |
| Verwendung der Platzhalter-Adresse der Herstellerdateien | **ausgeschlossen** |

**Folgen, die Sie bei der Policy kennen sollten:**

1. **Eindeutigkeit:** `…:01` gilt für **ein** Gerät. Mehrere Geräte im selben Funknetz brauchen **je eine eigene** Adresse (`…:02`, `…:03`, …). Eine gemeinsame NVRAM-Datei für alle Geräte würde gleiche Adressen erzeugen.
2. **Prüfsumme im Gerät:** Die Firmware prüft Länge und **SHA-256** des NVRAM (`sys_blob_check`). Jede abweichende `macaddr` ergibt eine eigene NVRAM-Datei und damit **eine eigene Soll-Kopfdatei** (`nvram_b.py build … --ref-header`, Bau mit `-DEDGE_BLOB_REF_HEADER`) je Gerät. Alternativ wäre ein anderes Verfahren zu entscheiden (Adresse zur Laufzeit setzen); das ist **nicht** Teil dieser Entscheidung.
3. **Verhältnis zur Chip-Adresse:** Der Chip meldete in Schritt D eine eigene Adresse. Ob ein `macaddr`-Eintrag diese überschreibt, ist `UNBEKANNT`. Die Entscheidung gilt nur für den NVRAM-Stand; die Wirkung ist erst am laufenden Chip prüfbar.
4. **`hf_geprueft` für diesen Block:** Es gibt keinen HF-Messpunkt; `hf_geprueft = ja <Datum> <Name>` setzen Sie selbst, wenn Sie die Eintragung bestätigen. Das ist **nicht** ausgefüllt.

**Eintrag in `nvram-b.params`** (Wert übertragen am 2026-12-17, Meta-Angaben OFFEN):

```
[block adresse]
quelle_art    = spezifikation
quelle        = IEEE Std 802, U/L-Bit (Fundstelle von Ihnen zu bestaetigen); Entscheidung Projektinhaber 2026-12-17
begruendung   = lokal verwaltete Unicast-Adresse, kein Herstelleranteil, Policy B
hf_pruefpunkt = ... (unveraendert)
hf_geprueft   = OFFEN
macaddr = 02:ED:00:00:00:01
```

→ Der Wert steht in `nvram-b.params`; die Zeilen `quelle_art`, `quelle`, `begruendung` und `hf_geprueft` des Blocks sind **nicht** gesetzt. `python3 tools/nvram_b.py check docs/compliance/nvram-b.params` bleibt bei Exit 1.

## 3. Freigabe von Referenzquellen als Spezifikationshilfe

**Zweck:** Quellen, aus denen **Bedeutung, Kodierung und Einheit** eines Schlüssels abgelesen werden dürfen. **Nie** aus Quellen mit Zahlenwerten für andere Platinen übernehmen. Eine Freigabe hier ist eine **technische Arbeitsfreigabe**, keine rechtliche Bewertung. Lizenz-/Rechtsfragen bleiben in DI-02.

**Freigabe bestätigt am 2026-12-17 durch den Projektinhaber:** Die folgenden Quellen dürfen **nur lesend** für **Bedeutung, Kodierung und Einheit** von Schlüsseln herangezogen werden. Zahlenwerte für andere Platinen werden nicht übernommen, nichts wird geschätzt.

| Quelle | Art | Lizenz laut Prüfung | Nutzung als Spezifikationshilfe | Freigabe |
|---|---|---|---|---|
| Datenblatt EMW3166 `DS0047EN` und Schaltplan EVK3166MS | Herstellerdokument | Rechte beim Hersteller; **Fakten** nutzbar, nicht kopieren | Antennenweg, Takt, Leistungsangaben als Vergleich | ☒ ja |
| Linux-Treiber `brcmsmac` (Schlüssel- und Formelbeschreibung) | Quelltext, nur lesen | ISC `PLAUSIBEL`, am Quelltext **noch nicht gelesen** | Bedeutung und Einheit von Schlüsseln, Formel der Sendeleistung | ☒ ja (nur lesend) |
| FreeBSD-Liste `nvram_map` | Quelltext, nur lesen | **nicht geprüft** `UNBEKANNT` | Schlüsselbeschreibung (z. B. Bitmaske von `aa2g`) | ☒ ja (nur lesend); Lizenz bleibt zu prüfen, bevor etwas daraus zitiert wird |
| Linux `brcmfmac` `v6.6` | Quelltext, nur lesen | ISC (SPDX im Kopf) `BEWIESEN` | Bedeutung von Befehlsnamen und Einstellungen; **nicht** für Zahlenwerte einer Platine | ☒ ja |
| Apache NuttX (`bcm43xxx`) | Quelltext, nur lesen | Apache-2.0 (SPDX im Kopf) `BEWIESEN` | Ablauf und Kodierung auf Protokollebene | ☒ ja |
| Chip-Dokumentation des BCM43362 (NVRAM- oder SROM-Beschreibung) | Herstellerdokument | **nicht vorhanden** | Bedeutung, Einheit, Wertebereich | ☐ **wird nicht angefragt** (Entscheidung 2026-12-17); Gruppe C bleibt offen, solange keine andere belegte Quelle vorliegt |

Die Freigabe ist eine **technische Arbeitsfreigabe**, keine rechtliche Bewertung. Zitieren oder Übernehmen von Text oder Tabellen aus diesen Quellen ist **nicht** freigegeben.

**Ausdrücklich ausgeschlossen (kein Kreuz möglich):**

| Quelle | Grund |
|---|---|
| **Infineon `wifi-host-driver`** | Lizenzlage im selben Archiv widersprüchlich: Apache-2.0-Köpfe, Infineon-EULA mit Vertraulichkeits- und Beschränkungsklauseln, Permissive Binary License für Ressourcen (`docs/compliance/bcm43362-clean-room.md`, Abschnitt 7). Nur gelesen, nichts übernommen; **auch nicht als Spezifikationshilfe für den NVRAM** |
| NVRAM-Dateien der Hersteller (`board/AZ3166`, `board/MK3166`, WICED-Fassung `BCM943362WCD4`) | Widersprüchlich lizenziert; Werte stammen teils von anderen Platinen. **Kein Wert und keine Schreibweise** wird übernommen oder „bestätigt“ |
| Alle Schätzungen, Mittelwerte, „übliche“ Werte | nicht belegbar |

## 4. Rückgabe und Weiterverarbeitung

| Schritt | Wer |
|---|---|
| Blatt ausfüllen (Abschnitte 1 bis 3), Fotos und Belege ablegen (Dateien **nicht** ins Repository, solange sie Dritten gehören oder personenbezogene Daten enthalten) | Projektinhaber |
| Werte und Meta-Angaben in `nvram-b.params` eintragen (nur belegte Felder; `hf_geprueft` setzt der Projektinhaber selbst) | Assistent nach Ihren Angaben |
| `nvram_b.py check`: Erwartung nach Gruppe A **weiterhin offen** (Gruppen B und C) | Assistent |
| Gruppe B (HF-Messung) und C (Herstellerdokumentation; **keine Anfrage**, D12) | getrennte Pläne, siehe `nvram-variante-b.md` |

## 5. Zuordnung zu den 71 offenen Punkten

| Block | Offene Punkte | Durch Gruppe A abdeckbar |
|---|---|---|
| `antenne` | 6 (4 Meta, `aa2g`, `ag0`) | 5 (4 Meta und `aa2g`); `ag0` bleibt Gruppe B |
| `takt` | 6 (4 Meta, `xtalfreq`, `logen_mode`) | 5 (4 Meta und `xtalfreq`); `logen_mode` bleibt Gruppe C. Frequenzgenauigkeit (Messung) bleibt Gruppe B |
| `land` | 5 | Wert **entschieden** (`de`); die 4 Meta-Angaben bleiben offen |
| `adresse` | 5 | Wert **entschieden** (`02:ED:00:00:00:01`); die 4 Meta-Angaben bleiben offen, bis die Eintragung bestätigt ist |
| **Summe Gruppe A** | | **bis zu 20 von 71**. Entschieden und eingetragen: 2 Werte (`macaddr`, `ccode`), damit 69 Punkte offen. Offen: `aa2g`, `xtalfreq` und alle Meta-Angaben. `hf_geprueft` je Block bleibt Ihre Prüfung |

Die übrigen Punkte stehen in `nvram-variante-b.md` (Gruppen B und C).

**Vermerk 2026-12-23:** Gruppe B (HF-Messung, Messmittel, Labor) ist für den privaten Einsatz **nicht verfügbar und zurückgestellt**, ebenso Punkt 3 (Lizenz, Rechtekette, CE/FCC). Die Gruppe-B-Punkte (u. a. `ag0`, Frequenzgenauigkeit, Sendeleistung, Kalibrierkurve, Kanalbelegung) bleiben OFFEN, ohne erfundene Werte. `nvram_b.py check` bleibt damit bei Exit-Code 1; das blockiert nur ein NVRAM-Abbild, nicht den Firmware-Bau.

## 6. Länge, SHA-256 und Soll-Kopfdatei für den Blob (Vermerk, noch nicht berechenbar)

`macaddr` und `ccode` sind Teil des NVRAM-Textabbilds (`Schlüssel=Wert`, je mit Nullbyte, am Ende ein weiteres Nullbyte; `tools/nvram_b.py`). Länge und SHA-256 des **vollständigen** NVRAM entstehen erst, wenn alle Blöcke belegt sind.

| Punkt | Stand |
|---|---|
| Zeilen dieser beiden Schlüssel | `macaddr=02:ED:00:00:00:01` (25 Zeichen + Nullbyte = 26 Byte), `ccode=de` (8 Zeichen + Nullbyte = 9 Byte) |
| Fragment aus **nur** diesen beiden Schlüsseln mit Abschluss-Nullbyte (Reihenfolge wie in der Vorlage: `macaddr`, dann `ccode`) | 36 Byte, SHA-256 `d3cdd1c9a7f03ad4101460309d99b6edaa62b0492987752733cece5337e97721`. **Kein Sollwert**, nur ein Fingerabdruck dieses Fragments zur Nachprüfung der Schreibweise |
| Endgültige Länge und SHA-256 | **noch nicht berechenbar**: 25 Schlüssel sind offen. Sie entstehen mit `python3 tools/nvram_b.py build docs/compliance/nvram-b.params --out nvram.bin --ref-header ref.h [--fw-file fw.bin]` |
| Soll-Kopfdatei | `ref.h` mit `SYS_BLOB_REF_NV_LEN` und `SYS_BLOB_REF_NV_HASH` (und `…_FW_…`), eingebunden über `-DEDGE_BLOB_REF_HEADER=…` (`firmware/sys/sys_blob.h`, `docs/compliance/wlan-entkopplung.md`) |
| **Je Gerät eine eigene Datei** | Die Firmware prüft die SHA-256 des NVRAM. Jede andere `macaddr` (`…:02`, `…:03`) ergibt ein anderes Abbild und damit eine eigene Soll-Kopfdatei. Für Gerät 01 gilt `…:01` |
| Reihenfolge der Schlüssel | folgt der Reihenfolge der Blöcke in `nvram-b.params`; eine Umordnung ändert die SHA-256 |

