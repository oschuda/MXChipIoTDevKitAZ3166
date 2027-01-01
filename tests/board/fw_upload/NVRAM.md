# NVRAM des BCM43362: Vergleich der beiden Fassungen

> **Historisches Dokument, Stand siehe unten (Vermerk 2027-01-01).** „Funk bleibt gesperrt“ gilt nicht mehr. Die Firmware nutzt heute die Kalibrierdaten aus dem Werksbestand des eigenen Boards ([chip-firmware-extern.md](../../../docs/compliance/chip-firmware-extern.md)). Der Text bleibt als Nachweis unverändert.

Stand: 2026-12-16. Reine Auswertung auf dem Host, ohne Board-Zugriff und ohne Funk. Hier stehen nur Schlüsselnamen, Abweichungen und Prüfsummen, **keine NVRAM-Werte**.

## Ergebnis

- **Der Widerspruch ist aufgelöst `[BEWIESEN]`:** Die beiden Dateien gehören zu verschiedener Hardware. Die Fassung in der Herstellerbibliothek ist die Datei des Evaluationsboards **BCM943362WCD4**. Die Fassung von MXCHIP ist die des Moduls **EMW3166**, das auf dem AZ3166 sitzt.
- **Entscheidung:** Für das AZ3166 gilt nur die MXCHIP-Datei (SHA-256 `e2fca9d5…`). Die Werte der Bibliothek dürfen auf diesem Board **nicht** für Funkbetrieb verwendet werden.
- **Funk bleibt gesperrt.** Im Treiber gelöst sind Ländereinstellung und Begrenzung der Sendeleistung (beide Pflicht und vor `UP`, nur auf dem Host geprüft). Offen sind noch Schwellen für die Kanalbelegung und die Lizenz, siehe unten. Jeder Funk- oder Join-Schritt braucht einen **eigenen Plan und eine neue Lizenz- und SWD-Freigabe**.

## Verglichene Dateien

| Kürzel | Datei | Inhalt |
|---|---|---|
| **M** | `MXCHIP/mico-os`, Commit `9b09de78…`, `board/AZ3166/wifi_nvram_image.h`. Bitgleich in `microsoft/devkit-sdk` | 1 066 Byte, 60 Einträge, SHA-256 `e2fca9d54900c35042010364d987991fbb37794ce68dc69348f2946f27d84fe4` |
| **B** | `eclipse-threadx/iot-devkit`, Commit `4d8a6670…`, `libwiced_sdk_bin.a` (SHA-256 `7da9d6fc…`), Objekt `wwd_resources.c.obj` | 965 Byte, 58 Einträge, SHA-256 `613f7e7658394a673de4e5fb97697d6b792c8bb4be59a504fb3199b0edd7f851` |

Zum Einordnen dienten: `board/MK3166/wifi_nvram_image.h` aus demselben Commit von `mico-os`, öffentliche Kopien des WICED-SDK, die NVRAM-Datei des Moduls AP6210 (ebenfalls BCM43362), Linux `brcmsmac`, die Schlüsselliste `nvram_map` von FreeBSD und das Datenblatt des EMW3166 (DS0047EN). Alle Dateien nur gelesen, außerhalb des Repos, danach gelöscht.

### Woher die Fassungen stammen

| Vergleich | Ergebnis |
|---|---|
| M gegen die Datei für das Modul EMW3166 (`MK3166`) | alle Einträge gleich `[BEWIESEN]`. Deren Dateikopf nennt ausdrücklich „MXCHIP EMW3166 module“ |
| B gegen `BCM943362WCD4` im WICED-SDK 6.6 | alle Einträge gleich, ohne MAC-Adresse betrachtet `[BEWIESEN]`. Der Dateikopf nennt das Modul auf dem Board BCM943362WCD4_3 |
| B gegen dieselbe Datei in älteren SDK-Ständen | gleich bis auf die zwei Schwellen für die Kanalbelegung, die dort fehlen `[BEWIESEN]` |

Einschränkung: Die SDK-Stände sind Kopien Dritter auf GitHub, nicht der Originaldownload des Herstellers. Mehrere Kopien stimmen überein.

SHA-256 der beiden wichtigsten Vergleichsdateien: `MK3166` `06dd7f8657ea7e148ed78312f1adb8d2ffc5389c1b390b80b0677ec5a526d1b1`, `BCM943362WCD4` aus SDK 6.6 `8768d33c8bdcdee089fc4baa15481f3e610c7c67028d4be2acd75ac779746299`.

## Gegenüberstellung

56 Schlüssel kommen in beiden Fassungen vor, 42 davon mit gleichem Wert. 14 weichen ab, 4 gibt es nur in M, 2 nur in B.

„Firmware kennt ihn“ heißt: Der Name steht als eigener Text in der Firmware `bdda2ad3…`. Was sie damit macht, ist nicht belegt.

| Gruppe | Schlüssel | Abweichung | Bedeutung | Firmware kennt ihn |
|---|---|---|---|---|
| **Boardtyp** | `boardtype`, `boardrev` | verschieden | Kennung des Boards. B nennt das Evaluationsboard | nur als Teil eines Textes |
| **Antennen** | `aa2g` | M: eine Antenne. B: zwei | Bitmaske der vorhandenen Antennen (FreeBSD `nvram_map`) | ja |
| **Antennenschalter** | `swctrlmap_2g` | M: für beide Antennen dieselbe Schaltstellung. B: abwechselnd zwei Stellungen, mit zusätzlichen Steuerleitungen | Steuerleitungen für Senden und Empfangen | ja |
| **Höchstleistung** | `maxp2ga0` | B 0,5 dB niedriger | Ausgangswert für alle Datenraten | ja |
| **Abstand je Rate** | `ofdm2gpo`, `mcs2gpo0`, `mcs2gpo1` | B zieht weniger ab, sendet bei 802.11g und n also stärker | Absenkung gegenüber der Höchstleistung in 0,5-dB-Schritten | ja |
| **Kalibrierkurve** | `pa0b0`, `pa0b1`, `pa0b2` | alle drei verschieden | Umrechnung vom Messwert des Leistungssensors in dBm | ja |
| **Rauschmessung** | `noise_cal_po_2g`, `noise_cal_po_2g.fab.3` | verschieden | Korrektur beim Empfang `[PLAUSIBEL]` | ja |
| | `noise_cal_dbg.fab.3`, `noise_cal_high_gain.fab.3`, `noise_cal_nf_substract_val.fab.3` | nur in M | wie oben | ja |
| **Frequenzerzeugung** | `logen_mode` | nur in M | `[UNBEKANNT]` | ja |
| **Kanalbelegung** | `edonthd`, `edoffthd` | nur in B | Schwellen, ab denen der Kanal als belegt oder frei gilt `[PLAUSIBEL]` | ja |
| **Adresse** | `macaddr` | verschieden, beides Platzhalter | siehe unten | nur als Teil eines Textes |

**In beiden gleich**, unter anderem: `ccode` (kein Land eingetragen), `ag0` (Antennengewinn), `boardflags`, `cckPwrOffset`, `cckPwrIdxCorr`, `xtalfreq`, `sromrev`, Temperatur- und Tastgradwerte.

## Sendeleistung

Die Sollwerte lassen sich aus Höchstleistung und Abstand je Rate berechnen (Formel wie in Linux `brcmsmac`). Vergleich mit dem Datenblatt des Moduls, Seite 1:

| Standard | Datenblatt EMW3166 | Sollwert M | Sollwert B gegenüber M |
|---|---|---|---|
| 802.11b | 16,5 dBm | 1 dB darüber | 0,5 dB niedriger |
| 802.11g | 14,5 dBm | **genau gleich** | 0,5 dB höher |
| 802.11n | 13,5 dBm | **genau gleich** | **2 dB höher**, bei der höchsten Rate 0,5 dB |

- Die Rechnung ist `[BEWIESEN]`. Dass die Firmware genauso rechnet, ist `[PLAUSIBEL]`: Die Formel stammt aus dem Treiber eines verwandten Chips.
- Die im Datenblatt gemessenen Werte liegen bei g und n rund 1 dB unter den Angaben auf Seite 1.

**Die Kalibrierkurve wiegt schwerer als der Sollwert.** Regelt der Chip mit der falschen Kurve, stimmt die abgestrahlte Leistung nicht mehr mit dem Sollwert überein. Setzt man die Kurve von M als richtig für dieses Modul voraus, ergibt die Formel aus `brcmsmac` `[PLAUSIBEL]`:

| Mit den Werten von B auf dem EMW3166 | Abweichung vom Sollwert |
|---|---|
| 802.11b | rund 1,7 dB **mehr** als eingestellt |
| 802.11g | rund 1 dB weniger |
| 802.11n | nahezu gleich |

Bei 802.11b käme man mit dem eingetragenen Antennengewinn rechnerisch leicht **über 20 dBm** Strahlungsleistung, die Grenze für 2,4 GHz in der EU (Beschluss (EU) 2019/1345, Zeile 57c). Mit M bleibt der Sollwert darunter. Beides ist gerechnet, nicht gemessen.

## Antennenpfad

- **Datenblatt `[BEWIESEN]`:** Das EMW3166 führt zur Antenne **einen** Weg. Ein Widerstand legt fest, ob er zur Leiterplattenantenne (Standard), zur Buchse oder zum Anschlusspin geht. Eine Umschaltung im Betrieb ist nicht beschrieben.
- **M passt dazu:** eine Antenne, eine Schaltstellung. Die Datei des AP6210, ebenfalls mit einer Antenne, hat dieselbe Schaltertabelle `[BEWIESEN]`.
- **B passt nicht:** zwei Antennen mit Umschaltung. Auf dem EMW3166 gäbe es die zweite nicht. Mögliche Folgen sind schlechter Empfang oder Senden in einen nicht angeschlossenen Weg `[PLAUSIBEL]`.
- `[UNBEKANNT]`: Wie die Steuerleitungen im Modul verdrahtet sind und welche Antennenvariante auf diesem Board bestückt ist. Letzteres zeigt eine Sichtprüfung.

## MAC-Adresse

M und B enthalten je eine Platzhalter-Adresse. In Schritt D meldete der Chip eine andere, gültige Adresse. Ihr Herstellerteil `C8:93:46` ist derselbe wie im Platzhalter von MXCHIP. Das spricht für eine eigene, vom Modulhersteller im Chip hinterlegte Adresse `[PLAUSIBEL]`. Eine eigene Adresse muss das Projekt demnach nicht vergeben.

## Bewertung für den Funkbetrieb

| Punkt | M (MXCHIP) | B (Bibliothek) |
|---|---|---|
| Für dieses Modul gemacht | **ja** | **nein** |
| Antennenpfad | passt | passt nicht |
| Sendeleistung | passt zum Datenblatt | bei n und vermutlich auch b zu hoch |
| Land eingetragen | nein | nein |
| Schwellen für Kanalbelegung | **fehlen** | vorhanden, aber für anderes Board |
| Am Board erprobt | Start und drei Abfragen, **kein Funk** (Schritt C und D) | nie |
| **Für Funk auf dem AZ3166** | geeignet, sobald die offenen Punkte geklärt sind | **nicht verwenden** |

**Auch einzelne Werte aus B nicht nach M übernehmen.** Sendeleistung, Kurve und Abstände gehören zusammen und zur jeweiligen Hardware.

## Offene Punkte vor dem ersten Funkbetrieb

| Nr. | Punkt | Warum | Vorschlag |
|---|---|---|---|
| 1 | **Ländereinstellung** | In M steht kein Land. Ohne Angabe ist `[UNBEKANNT]`, welche Kanäle und Leistungen die Firmware zulässt. Der Treiber setzte das Land früher erst nach `UP` und nur, wenn es konfiguriert war | **Im Treiber erledigt `[BEWIESEN]`, nur auf dem Host:** Land ist Pflicht, wird vor `UP` gesetzt und zurückgelesen, sonst bleibt der Funk aus (`../../host/chip_sim/README.md`, „Ländercode“). Offen: Antwort der echten Firmware |
| 2 | **Schwellen für Kanalbelegung** | Sie fehlen in M. EN 300 328 V2.2.2 (4.3.2.6.1) verlangt, dass ein Gerät auf belegte Kanäle reagiert, **außer unter 10 dBm** Strahlungsleistung `[BEWIESEN]`. Ob die Firmware ohne die Schlüssel passende Vorgaben hat, ist `[UNBEKANNT]` | Für erste Versuche unter 10 dBm Strahlungsleistung bleiben. Der Treiber kann die Leistung dafür begrenzen (`../../host/chip_sim/README.md`, „Sendeleistung“), am echten Chip noch nicht geprüft |
| 3 | **Neuere Firmware** | M ist von 2017, die Firmware von 2020. Sie kennt alle abweichenden Funkschlüssel aus M. Dass sie sie gleich auswertet, ist nicht belegt | nur durch einen begrenzten Funkversuch oder eine Messung zu klären |
| 4 | **Antennenvariante** | Bestückung auf diesem Board nicht geprüft | Sichtprüfung. Nie ohne Antenne senden |
| 5 | **Strom** | Gate G-G ist offen, Senden braucht deutlich mehr Strom als Schritt C und D | vor längerem Sendebetrieb messen |
| 6 | **Lizenz** | siehe unten | Gate G-B |

Die CE- und FCC-Angaben im Datenblatt gelten für das Modul, wie MXCHIP es ausliefert. Ob sie eigene Firmware einschließen, ist `[UNBEKANNT]`.

## Herkunft und Lizenz

| Datei | Dateikopf | Folge |
|---|---|---|
| M, `board/AZ3166` | Apache 2.0, Copyright MXCHIP 2017. Bei Microsoft gleicher Kopf, das Repo steht unter MIT | Nutzungshinweis vorhanden |
| **gleiche Werte**, `board/MK3166` im selben Repo | **„Unpublished proprietary source code“**, Copyright MXCHIP 2016, Weitergabe nur mit Genehmigung | **`[WIDERSPRUCH]`** zum Apache-Kopf |
| B, in der Bibliothek | kein Lizenztext | wie die Firmware ungeklärt |
| Vorlage von B im WICED-SDK | Cypress, alle Rechte vorbehalten, Nutzung nur nach der Lizenzvereinbarung des SDK | keine freie Lizenz |

- 42 Einträge sind in M und B gleich. `[PLAUSIBEL]`, dass M aus einer Vorlage des Chipherstellers entstanden ist. Ob MXCHIP alles unter Apache 2.0 stellen durfte, bleibt `[UNBEKANNT]`.
- **Gate G-B gilt weiter für NVRAM und Firmware:** nicht ins Repository, nicht ausliefern, auch nicht als Testdatei oder Auszug. Beide Dateien bleiben strikt außerhalb des Repos.
- Der Apache-Kopf ist **keine** Freigabe. Zu klären ist bei MXCHIP schriftlich, unter welcher Lizenz die Werte für das EMW3166 stehen.
- Die bisherigen Freigaben (Schritt A bis D) sind verbraucht und deckten nie Funkbetrieb ab.
