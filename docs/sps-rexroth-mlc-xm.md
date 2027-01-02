# AZ3166-Board mit einer Bosch Rexroth SPS auslesen (MLC, XM)

Diese Anleitung zeigt, was an einer IndraMotion MLC oder IndraControl XM (Projektierung mit IndraWorks, IndraLogic 2G) zu tun ist, um die Messwerte des Boards über **Modbus TCP** zu lesen. Stand 2027-01-01, Board-Firmware 0.13.0. Die Register 0 bis 24 sind seit 0.5.0 gleich.

`<IP>` steht überall für die Adresse des Boards im WLAN.

> **Einsatzgrenze:** Die Firmware ab 0.13.0 ist für Messwerte und Anzeige freigegeben (0.14.0 als Ausnahme), nur mit IPv4 und ohne Gassensoren ([modbus.md](modbus.md)). Das Board ist nicht für Sicherheitsfunktionen, Verriegelungen oder Regelkreise geeignet: Die Verbindung läuft über WLAN und darf jederzeit ausfallen.

## 1. Rollen und Verbindungsdaten

**Die SPS ist der Modbus-Client (Master), das Board der Server (Slave).** Die SPS baut die Verbindung auf und fragt ab. Ein Server-Baustein auf der SPS ist hier falsch.

| Einstellung | Wert |
|---|---|
| Adresse | `<IP>` |
| Port | 502 (TCP) |
| Unit-ID | beliebig, z. B. 1. Das Board wertet sie nicht aus |
| Lesefunktion | 03 (Holding Registers). 04 liefert dieselben Werte |
| Bereich | **ab Register 0, Anzahl 25, in einer Abfrage** |
| Abfragetakt | 1 s. Neue Messwerte gibt es etwa alle 3 s |
| Zeitgrenze | mindestens 5 s |
| Gleichzeitige Verbindungen am Board | höchstens **2** |

## 2. Vorbereitung am Board und im Netz

1. **Modbus einschalten:** in MXFlash unter „Protokolle“, oder auf der Konsole `modbus ein` und `speichern`.
2. **Feste Adresse vergeben:** Reservierung im Router oder feste IP. Ohne sie kann sich `<IP>` ändern, und die SPS findet das Board nicht mehr.
3. **Weg zwischen SPS und WLAN prüfen:** Beide müssen im selben Netz liegen, oder ein Router muss dazwischen vermitteln. In diesem Fall braucht die SPS ein passendes Standardgateway, und eine Firewall muss TCP-Port 502 von der SPS zum Board zulassen.
4. **Zwei Plätze einplanen:** Fragt schon eine andere Anwendung über Modbus ab, bleibt für die SPS ein Platz. Ein PC-Testprogramm danach wieder schließen.

Modbus TCP hat weder Anmeldung noch Verschlüsselung. Port 502 nie ins Internet freigeben.

## 3. Projekt in IndraWorks vorbereiten

1. SPS-Projekt öffnen und in der Bibliotheksverwaltung **`RIL_ModbusTCP`** einbinden.
2. In der Bibliothek den **Client**-Baustein und den Baustein zum Lesen der Holding Registers suchen. Erwartete Namen: `IL_ModbusTCPClient` und `IL_ModbusTCPReadHoldingRegisters`.
3. Für die Kommunikation eine **eigene, niedrig priorisierte Task** anlegen, z. B. 50 bis 100 ms. Nicht in die Motion-Task legen.
4. Die Hilfe zu beiden Bausteinen öffnen (Handbuch „Basic Libraries, IndraLogic 2G“ oder Online-Hilfe) und die Anschlüsse nach dieser Tabelle belegen:

| Bedeutung | Wert |
|---|---|
| Serveradresse | `<IP>` |
| Port | 502 |
| erstes Register | 0 (siehe Abschnitt 7, falls die Bausteine ab 1 zählen) |
| Anzahl Register | 25 |
| Zielspeicher | `awReg` aus Abschnitt 5 |
| Unit-ID, falls vorhanden | 1 |

**Was davon belegt ist:**

- Rexroth beschreibt `RIL_ModbusTCP` für IndraDrive MLD ab MPx-18 als Bibliothek mit Server **und** Client, verfügbar für mehrere Steuerungen (Quelle 1).
- Die beiden Bausteinnamen sind durch die Rexroth-Community für ctrlX und dessen Bibliothek `CXA_ModbusTCP` belegt (Quellen 3 und 4). Auf MLC und XM können sie abweichen.
- Das ältere Handbuch zu IndraLogic 04VRS beschreibt nur Server-Bausteine (Quelle 2). **Ob deine Version den Client enthält, zeigt erst der Blick in die Bibliothek.** Fehlt er, weiter mit Abschnitt 8.

## 4. Register

| Register | Inhalt | Typ | Umrechnung |
|---|---|---|---|
| 0 | Fassung der Tabelle | UINT | muss **1** sein |
| 1 | Gültig-Bits: 0 Klima, 1 Beschleunigung, 2 Magnetfeld, 3 SGP30, 4 Multigas, ab 0.12.0: 5 Luftdruck, 6 Drehrate, 7 Empfangspegel | WORD | Bit = 1: Wert gültig |
| 2–3 | Laufzeit | UDINT | Sekunden |
| 4 | Temperatur | INT | ÷ 10 = °C |
| 5 | relative Feuchte | UINT | ÷ 10 = % |
| 6, 7, 8 | Beschleunigung X, Y, Z | INT | mg |
| 9–10, 11–12, 13–14 | Magnetfeld X, Y, Z | DINT | mG |
| 15, 16 | eCO2 / TVOC (SGP30, nur falls angeschlossen) | UINT | ppm / ppb |
| 17–20 | NO2, Ethanol, VOC, CO (Multigas, nur falls angeschlossen) | UINT | Rohwerte, keine ppm |
| 21 | Alter der letzten Messung | UINT | Sekunden, 65535 = noch keine |
| 22, 23, 24 | Firmware Major, Minor, Patch | UINT | |
| 25 | Luftdruck (ab 0.12.0) | UINT | ÷ 10 = hPa |
| 26, 27, 28 | Drehrate X, Y, Z (ab 0.12.0) | INT | ÷ 10 = °/s |
| 29 | Empfangspegel (ab 0.12.0) | INT | dBm |
| 30, 31 | Tastendrücke A und B (ab 0.12.0) | UINT | Zähler seit dem Start |

**Für die Register 25 bis 31** die Anzahl von 25 auf 32 erhöhen und `awReg` in Abschnitt 5 entsprechend vergrößern.

- **32-Bit-Werte:** Das höherwertige Wort steht im ersten Register.
- **Ohne gesetztes Gültig-Bit den Wert nicht verwenden.** Er enthält dann einen Ersatzwert, z. B. −3276,8 °C oder 6553,5 %.

## 5. Auswertung in ST

Dieser Teil hängt nicht von der Bibliothek ab. Er erwartet die 25 Register in `awReg` und wird bei jeder **erfolgreich** beendeten Abfrage einmal mit `bNeu = TRUE` aufgerufen.

```iecst
TYPE ST_AZ3166 :
STRUCT
    bOnline      : BOOL;    (* Verbindung und Messung aktuell *)
    bKlimaOk     : BOOL;
    bBeschlOk    : BOOL;
    bMagnetOk    : BOOL;
    rTemperatur  : REAL;    (* Grad C *)
    rFeuchte     : REAL;    (* % *)
    aiBeschl     : ARRAY[0..2] OF INT;    (* mg *)
    adiMagnet    : ARRAY[0..2] OF DINT;   (* mG *)
    udiLaufzeit  : UDINT;   (* s *)
    uiAlter      : UINT;    (* s *)
    uiNeustarts  : UINT;    (* seit Start der SPS erkannt *)
END_STRUCT
END_TYPE
```

```iecst
FUNCTION FC_Wort2Dint : DINT
VAR_INPUT
    wHigh : WORD;    (* erstes Register *)
    wLow  : WORD;    (* zweites Register *)
END_VAR

FC_Wort2Dint := DWORD_TO_DINT(SHL(WORD_TO_DWORD(wHigh), 16) OR WORD_TO_DWORD(wLow));
```

```iecst
FUNCTION_BLOCK FB_AZ3166_Auswerten
VAR_INPUT
    bNeu  : BOOL;                      (* TRUE fuer einen Zyklus: Abfrage erfolgreich beendet *)
    awReg : ARRAY[0..24] OF WORD;      (* Register 0 bis 24 *)
END_VAR
VAR_OUTPUT
    stWerte : ST_AZ3166;
    bFalscheTabelle : BOOL;            (* Register 0 ist nicht 1 *)
END_VAR
VAR
    tonStille   : TON;
    udiLaufzeit : UDINT;
    bErste      : BOOL := TRUE;
    i           : INT;
END_VAR

IF bNeu THEN
    bFalscheTabelle := WORD_TO_UINT(awReg[0]) <> 1;
    IF NOT bFalscheTabelle THEN
        stWerte.bKlimaOk  := awReg[1].0;
        stWerte.bBeschlOk := awReg[1].1;
        stWerte.bMagnetOk := awReg[1].2;

        udiLaufzeit := DWORD_TO_UDINT(SHL(WORD_TO_DWORD(awReg[2]), 16) OR WORD_TO_DWORD(awReg[3]));
        IF NOT bErste AND udiLaufzeit < stWerte.udiLaufzeit THEN
            stWerte.uiNeustarts := stWerte.uiNeustarts + 1;
        END_IF
        stWerte.udiLaufzeit := udiLaufzeit;
        bErste := FALSE;

        IF stWerte.bKlimaOk THEN
            stWerte.rTemperatur := INT_TO_REAL(WORD_TO_INT(awReg[4])) / 10.0;
            stWerte.rFeuchte    := UINT_TO_REAL(WORD_TO_UINT(awReg[5])) / 10.0;
        END_IF
        FOR i := 0 TO 2 DO
            IF stWerte.bBeschlOk THEN
                stWerte.aiBeschl[i] := WORD_TO_INT(awReg[6 + i]);
            END_IF
            IF stWerte.bMagnetOk THEN
                stWerte.adiMagnet[i] := FC_Wort2Dint(awReg[9 + 2 * i], awReg[10 + 2 * i]);
            END_IF
        END_FOR
        stWerte.uiAlter := WORD_TO_UINT(awReg[21]);
    END_IF
END_IF

(* offline, wenn 15 s keine Antwort kam oder die Messung aelter als 10 s ist *)
tonStille(IN := NOT bNeu, PT := T#15S);
stWerte.bOnline := NOT bErste AND NOT tonStille.Q AND NOT bFalscheTabelle AND stWerte.uiAlter <= 10;
```

Bei `bOnline = FALSE` oder fehlendem Gültig-Bit bleibt der letzte Wert stehen. Das Anwenderprogramm muss deshalb **immer beide Merker mit abfragen**.

Der Code ist nach IEC 61131-3 geschrieben, wurde aber **noch nicht in IndraWorks übersetzt oder auf einer Steuerung getestet**.

## 6. Ablauf der Abfrage

1. Client-Baustein freigeben und in **jedem** Zyklus aufrufen. Er baut die Verbindung auf und hält sie.
2. Erst wenn der Client „verbunden“ meldet, alle 1 s den Lesebaustein starten. **Die Verbindung offen lassen**, nicht für jede Abfrage neu aufbauen.
3. Fertig ohne Fehler: `bNeu` für genau einen Zyklus auf TRUE setzen.
4. Fehler: Baustein zurücksetzen und beim nächsten Takt neu versuchen. Nach drei Fehlern in Folge den Client abschalten, 5 s warten, wieder freigeben.
5. **Nie mehrere Leseaufträge gleichzeitig starten.** Für ctrlX ist gemeldet, dass bei mehreren Aufträgen in einem Zyklus nur der erste fertig wird (Quelle 4). Mit den 25 Registern in einer Abfrage ist das auch nicht nötig.

Das Board trennt nach 120 s ohne Anfrage. Wer seltener als alle 10 s abfragt, kann seinen Platz an eine andere Gegenstelle verlieren. Nach einem WLAN-Ausfall muss die SPS selbst neu verbinden.

## 7. Inbetriebnahme prüfen

| Schritt | Erwartung | Sonst |
|---|---|---|
| 1. Vom PC im Netz der SPS: `python tools/modbus_probe.py <IP> lesen` | Messwerte erscheinen | Board, WLAN, Firewall oder Adresse prüfen, noch nicht die SPS |
| 2. SPS verbinden | Client meldet „verbunden“ | falsche Adresse, kein Weg ins WLAN oder beide Plätze belegt |
| 3. `awReg[0]` | **1** | **256:** Bytes sind vertauscht, je Wort tauschen (`ROL(wort, 8)`). **7 oder ein anderer kleiner Wert:** Der Baustein zählt vermutlich ab 1, erstes Register um eins verstellen. **0:** noch keine Antwort |
| 4. `awReg[22]`, `[23]`, `[24]` | Firmware, z. B. 0, 7, 2 | Anzahl der Register prüfen |
| 5. Laufzeit | zählt im Sekundentakt | beide Wörter vertauscht, wenn sie um 65 536 springt |
| 6. Temperatur | wie auf dem Display | bei Werten über 3 000 fehlt die Wandlung in INT |
| 7. WLAN am Board kurz trennen | `bOnline` fällt nach spätestens 15 s ab und kommt von selbst wieder | Wiederanlauf aus Abschnitt 6 prüfen |

**Fehlercodes vom Board:**

| Code | Bedeutung | Abhilfe |
|---|---|---|
| 01 | Funktion unbekannt | nur 03 oder 04 zum Lesen verwenden |
| 02 | Register gibt es nicht | Bereich 0 bis 31 einhalten |
| 03 | Aufbau oder Anzahl falsch | Anzahl zwischen 1 und 32 |

## 8. Wenn der Client-Baustein fehlt

Dann lässt sich die Abfrage mit einem TCP-Client der Steuerung selbst senden, z. B. mit `RIL_SocketComm` (Bibliothek für TCP und UDP). Es sind immer dieselben 12 Byte.

**Anfrage** (Register 0 bis 24):

```
00 01  00 00  00 06  01  03  00 00  00 19
```

| Byte | Bedeutung |
|---|---|
| 0–1 | Auftragsnummer, frei wählbar, kommt in der Antwort zurück |
| 2–3 | immer 0 |
| 4–5 | Länge des Rests: 6 |
| 6 | Unit-ID |
| 7 | Funktion 03 |
| 8–9 | erstes Register: 0 |
| 10–11 | Anzahl: 25 (`0x19`) |

**Antwort:** 59 Byte. Byte 0 bis 6 wie oben mit Länge 53 (`0x35`), Byte 7 = 03, Byte 8 = 50 (`0x32`), ab Byte 9 die Register, je zwei Byte, höherwertiges zuerst:

```iecst
FOR i := 0 TO 24 DO
    awReg[i] := SHL(BYTE_TO_WORD(abRx[9 + 2 * i]), 8) OR BYTE_TO_WORD(abRx[10 + 2 * i]);
END_FOR
```

- Vor dem Auswerten prüfen: 59 Byte vollständig empfangen, Auftragsnummer gleich, Byte 7 = 03, Byte 8 = 50. TCP darf eine Antwort in mehreren Stücken liefern, also bis 59 Byte sammeln.
- Ist Byte 7 = `0x83`, meldet das Board einen Fehler. Der Code steht in Byte 8, die Antwort hat dann nur 9 Byte.
- Erst nach vollständiger Antwort die nächste Anfrage senden. Bei Zeitüberschreitung die Verbindung schließen und neu aufbauen.

## 9. LEDs schalten (freiwillig)

| Ziel | Funktion | Adresse | Wert |
|---|---|---|---|
| gelbe LED (ab 0.14.0 Modbus-Anzeige bis zum ersten Schreiben) | 05 (einzelner Coil) | Coil 0 | ein / aus |
| RGB-LED | 05 | Coil 1 | ein / aus |
| Farbe Rot, Grün, Blau | 16 (mehrere Register) | 100 bis 102 | je 0 bis 255 |

Nur bei Änderung schreiben, nicht zyklisch. Register 111 nicht beschreiben, darüber läuft der Fernneustart. Einzelheiten stehen in [modbus.md](modbus.md).

## 10. Noch zu klären

- Steuerung und Version (z. B. MLC 14VRS, XM22) und ob dort `RIL_ModbusTCP` einen Client enthält.
- Genaue Namen und Anschlüsse der Bausteine. Mit einem Bildschirmfoto aus der Bibliotheksverwaltung lässt sich der fehlende Aufrufteil ergänzen.

## Quellen

1. Rexroth IndraDrive MPx-18 Version Notes, R911338658, Abschnitte 4.3.2 und 5.2.12: `https://www.cmafh.com/WebsiteCatalog/Data%20Sheets/BRC%20FIRMWARE%20INDRADRIVE/MPx-18%20Version%20Notes%20R911338658_03.pdf`
2. Rexroth IndraLogic 04VRS Modbus TCP, R911326406: `https://www.hidrosistemas.ind.br/wp-content/uploads/2017/12/r911326406_02_TCP.pdf`
3. Rexroth-Community, Client-Bausteine: `https://community.boschrexroth.com/ctrlx-plc-ctxo5cm7/post/modbus-tcp-function-code-2-not-working-in-client-function-block-QG8Sz9KrRUz8wSf`
4. Rexroth-Community, `IL_ModbusTCPReadHoldingRegisters`: `https://community.boschrexroth.com/ctrlx-plc-ctxo5cm7/post/il-modbustcpreadholdingregisters-RIQvAGPl85stR0p`
5. Registertabelle und Verhalten des Boards: [modbus.md](modbus.md) und `firmware/app/phase2/modbus_pdu.c`
