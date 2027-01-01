# Fremde Bibliothek: lwIP 2.2.1 (IP, TCP, DHCP, DNS, MQTT-Client)

**Stand:** 2027-01-01 · **Status:** übernommen für den Netzbetrieb (`firmware/net/`), auf dem Host geprüft und am Board im Einsatz. Nur im Abbild mit `EDGE_NET_PORT=ON`.

## Herkunft und Lizenz

| Punkt | Wert |
|---|---|
| Quelle | `https://github.com/lwip-tcpip/lwip`, Tag `STABLE-2_2_1_RELEASE` |
| Commit | `77dcd25a72509eb83f72b033d219b1d40cd8eb95` |
| Lizenz | BSD-3-Clause, Copyright (c) 2001, 2002 Swedish Institute of Computer Science. Volltext: `COPYING`. Nach ADR-08 Regel 2 zum Linken erlaubt |
| Umfang | 105 Dateien unter `src/` und `COPYING`: Kopfdateien und die Quelltexte aus `firmware/net/sources.sh`. `core/ipv6` kam am 2026-12-31 aus demselben Commit dazu |
| Prüfsummen | `SHA256SUMS`, prüfen mit `sha256sum -c SHA256SUMS` in diesem Ordner |

`.gitattributes` schaltet die Umwandlung der Zeilenenden ab. Sonst stimmen die Prüfsummen unter Windows nicht.

Weitere Urheber stehen in den Köpfen der Dateien (unter anderem Erik Andersson für den MQTT-Client, Leon Woestenberg und Simon Goldschmidt). Es gilt überall derselbe Lizenztext, mit einer Ausnahme: `src/include/netif/ppp/ppp_impl.h` hat einen eigenen freizügigen Text ohne Copyleft (Marc Boucher, Global Election Systems). lwIP bindet die Datei nur ein, PPP ist abgeschaltet und erzeugt keinen Code.

Bei einer Auslieferung muss der Text aus `COPYING` in der Dokumentation oder den Begleitunterlagen stehen.

## Eigene Änderungen

Vier Fehlerkorrekturen, jeweils mit Kommentar `EdgeNode`: drei in `src/apps/mqtt/mqtt.c`, Funktion `mqtt_parse_incoming()`, eine in `src/core/ipv6/icmp6.c` und `ip6.c`. Alles andere ist unverändert.

**1. Speicher überschreiben**

- **Problem:** Der feste Kopf einer MQTT-Nachricht hat höchstens vier Längenbytes (MQTT 3.1.1, 2.2.3). Das Original prüft das nicht. Ein fehlerhafter oder feindlicher Broker kann mit beliebig vielen Längenbytes über das Ende von `rx_buffer` hinausschreiben.
- **Änderung:** Beim fünften Längenbyte wird die Verbindung getrennt.
- **Nachweis:** `tests/host/test_edge_net.c`, Fall `n09_hostile`. Ohne die Änderung brechen die Sanitizer dort ab (Gegenprobe).

**2. Endlosschleife**

- **Problem:** Bei Nachrichten über 128 Byte, die in mehreren Empfangspuffern liegen, rechnet das Original mit der Länge des **ersten** Puffers. Ist der verbraucht, ergibt sich 0, und der Client bleibt in der Schleife. Bei einem negativen Ergebnis entsteht eine falsche, sehr große Länge. Auf dem Gerät stünde damit die ganze Hauptschleife, bis der Watchdog auslöst. Dafür genügt eine einzige lange Nachricht.
- **Änderung:** Es gilt der Puffer, in dem die aktuelle Stelle liegt.
- **Nachweis:** derselbe Testfall. Ohne die Änderung endet er nicht.

**3. Nachrichten in mehreren TCP-Segmenten** (2026-12-29)

- **Problem:** Das Original wertet jedes Stück einer Nachricht für sich aus. Kommt eine Verbindungsantwort oder ein kurzer Befehl geteilt an, hält es das erste Stück für fehlerhaft und trennt.
- **Änderung:** Eine Nachricht, die in `rx_buffer` passt, wird dort erst vollständig gesammelt und dann ausgewertet.
- **Nachweis:** `tests/host/test_edge_net.c`, Fall `n17_split` (Broker sendet byteweise).

**4. Umwandlung vor der Null-Prüfung** (2026-12-31)

- **Problem:** Findet `ip6_select_source_address()` keine eigene Adresse, wandelt das Original den Nullzeiger erst mit `ip_2_ip6()` um und prüft danach. Das ist undefiniertes Verhalten, ein Compiler darf die Prüfung streichen. Auslösen lässt es sich mit einem Paket, das eine Fehlermeldung verlangt, solange das Board keine gültige IPv6-Adresse hat.
- **Änderung:** erst prüfen, dann umwandeln, in `icmp6_send_response()` und `ip6_output_if()`.
- **Nachweis:** `tests/host/test_edge_net.c`, Fall `n23_ipv6` (verstümmelte Rahmen). Ohne die Änderung bricht UBSan dort ab.

SHA-256 dieser Dateien hier: `icmp6.c` `83599219033d431a161affa173e2ef0ee92d1e3669d60934549160e10b332a80`, `ip6.c` `5fe5e9de533498ffac1d4747b544defee805e4c991e09a369b93f5adb2b5dc47`.

SHA-256 von `mqtt.c`: Original `f0049a7c8736fe51eb02667efe065599df8647b6aef8132a89e9abcad41f038a`, hier `edee7974fc3689fb315e3e496f9dab4fc8a28e7a04033e8178b175a4d1fe0a97`.

Beim Wechsel auf eine neuere Fassung prüfen, ob die Korrekturen dort enthalten sind. Die Fehler sind von hier aus **nicht** an das lwIP-Projekt gemeldet.

## Bekannte Einschränkungen

- Kein TLS (ADR-03). `apps/altcp_tls` ist nicht übernommen.
- Einstellungen und Puffergrößen: `firmware/net/lwipopts.h`.
