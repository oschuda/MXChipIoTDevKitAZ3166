# IPv6

**Ab Firmware 0.13.0.** Ab Werk aus. IPv4 bleibt immer an, einen reinen IPv6-Betrieb gibt es nicht.

## Einschalten

Konsole: `ipv6 ein`, dann `speichern`. Zurück mit `ipv6 aus`. `zeigen` nennt `IPv6: ein` oder `IPv6: aus`, `version` führt die Funktion als `ipv6` auf.

Einzustellen gibt es sonst nichts. Das Board bildet seine Adressen selbst:

| Adresse | Woher | Gilt |
|---|---|---|
| `fe80::…` | aus der MAC-Adresse | nur im selben Netzabschnitt, auch ohne Router |
| je Präfix des Routers eine, höchstens drei | Präfix aus der Router-Meldung, hinten die MAC-Adresse (EUI-64) | solange der Router das Präfix meldet |

Die Adressen bleiben nach einem Neustart gleich, solange sich weder Präfix noch MAC-Adresse ändern. Ein öffentliches Präfix wechselt bei vielen Anschlüssen. Für eine feste Gegenstelle eignet sich deshalb `fe80::…` oder eine Adresse aus einem eigenen ULA-Netz (`fd…`).

## Was über IPv6 geht

| Dienst | IPv6 | IPv4 |
|---|---|---|
| Ping | ja | ja |
| Modbus TCP, Port 502 | ja, nur aus der Nachbarschaft (siehe unten) | ja |
| MQTT, DNS, DHCP | nein | ja |

## Schutz des Modbus-Servers

Modbus TCP kennt keine Anmeldung. Über IPv6 kann ein Gerät im Internet erreichbar sein, wenn der Router nicht filtert. Das Board nimmt Modbus über IPv6 deshalb nur an von

- `fe80::/64` und
- dem **eigenen ULA-Netz**: Absender aus `fc00::/7`, deren erste 64 Bit mit einer eigenen, gültigen Adresse übereinstimmen.

Alles andere verwirft es still, ohne Antwort und ohne einen Verbindungsplatz zu belegen. Das gilt auch für Absender aus dem eigenen Netz mit **öffentlicher** Adresse und für andere Subnetze desselben ULA-Netzes. Für IPv4 ändert sich nichts.

Den Ping beantwortet das Board von überall. Wer das nicht will, sperrt eingehendes IPv6 im Router. Die Adressen enthalten die MAC-Adresse und machen das Board damit wiedererkennbar.

## Anzeige

**Display:** Taste A zeigt die Netzwerkseite, noch einmal A die IPv6-Seite, ein drittes Mal A wieder die Sensorwerte. Oben steht `fe80::…`, unten die ULA-Adresse oder, wenn es keine gibt, die öffentliche. Ohne IPv6 bleibt es bei einer Seite.

**Konsole:** `status` zeigt eine Zeile:

```
IPv6: ein Multicast ok Modbus gesperrt 0 Adresse FE80::FF:FE43:362A gueltig Adresse FD12:3456:7890:1:0:FF:FE43:362A gueltig
```

| Angabe | Bedeutung |
|---|---|
| `Multicast` | ob der WLAN-Chip die Gruppen für IPv6 angenommen hat: `ok`, `ABGELEHNT`, `offen` |
| `Modbus gesperrt` | verworfene Pakete an Port 502 seit dem Start des Netzes |
| `wird geprueft` | das Board fragt noch, ob jemand die Adresse schon hat |
| `DOPPELT` | ein anderes Gerät hat die Adresse; sie bleibt unbenutzt, IPv4 läuft weiter |

## Technik

- lwIP 2.2.1 mit Autokonfiguration (SLAAC), Prüfung auf doppelte Adressen und MLD. Ohne DHCPv6, ohne DNS über IPv6, ohne Zusammensetzen zerlegter Pakete. Die Einstellungen stehen in `firmware/net/lwipopts.h`.
- **MLD** gehört fest zum IPv6-Schalter. Access Points und Switches mit MLD-Snooping filtern sonst die Nachbarsuche.
- **IGMP** (das Gegenstück für IPv4) ist nicht enthalten. Das Board nutzt keine IPv4-Gruppen.
- Der WLAN-Chip lässt Multicast nur nach Anmeldung durch. Der Treiber setzt dafür nach dem Einschalten des Funks `mcast_list` mit zwei Adressen: alle Knoten und die eigene Nachbarsuche. Lehnt der Chip das ab, läuft IPv4 weiter.
- Schickt der Access Point die eigene Nachbarsuche zurück, verwirft das Board sie. Sonst hielte es seine Adresse für doppelt.
- Datensatz: Bit 7 im Optionsbyte 22. Alte Datensätze bleiben gültig und bedeuten „aus“. Firmware vor 0.13.0 lehnt einen Datensatz mit eingeschaltetem IPv6 ab.
- Bei ausgeschaltetem IPv6 sendet das Board keinen IPv6-Rahmen und beantwortet keinen.

## Prüfstand

- `[BEWIESEN]` am Host gegen den simulierten Chip und einen eigenen IPv6-Router: Adressbildung, Nachbarsuche, MLD, Ping, Modbus aus erlaubten und gesperrten Netzen (auch hinter Erweiterungsköpfen), WLAN-Abbruch, doppelte Adresse, zurückgeschicktes Multicast, abgelaufenes Präfix, Paketverlust, Ab- und Wiedereinschalten.
- `[BEWIESEN]` am Board (Kurztest, 2026-12-31, DFR0512, Chip-Firmware 5.90.230.24): Der WLAN-Chip nimmt `mcast_list` an und lässt die Nachbarsuche durch. Von einem Rechner im selben Netz über `fe80::…`: 15 von 15 Pings beantwortet (die ersten bis 1 s, danach unter 11 ms bei 1 400 Byte), 20 von 20 Modbus-Abfragen in höchstens 16 ms, Messwerte wie über IPv4. Displayseite geprüft. MQTT lief dabei weiter, keine WLAN-, SDIO- oder Speicherfehler. Nach `ipv6 aus` antwortet das Board über IPv6 nicht mehr.
- `[UNBEKANNT]` am Board: Adressen aus Präfixen des Routers, die Modbus-Sperre für fremde Netze und der Dauerbetrieb. Im Testnetz meldet kein Router ein IPv6-Präfix.
