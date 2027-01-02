# Messwerte des AZ3166 in HomeSphere lesen: MQTT und Modbus TCP

Stand 2027-01-01, Firmware 0.13.0. Die Beispielprogramme sind mit 0.7.2 geprüft, Topics und Register von damals gelten unverändert weiter. Die Anleitung richtet sich an Entwickler von HomeSphere. Kenntnisse der Firmware sind nicht nötig. In spitzen Klammern stehen Platzhalter, zum Beispiel `<BROKER>`.

## 1. Welcher Weg wofür

Das Board (AZ3166, „EdgeNode“) misst etwa alle 3 s und bietet die Werte über WLAN auf zwei Wegen an. Beide können gleichzeitig laufen.

| | MQTT | Modbus TCP |
|---|---|---|
| Wer baut die Verbindung auf? | Board und HomeSphere verbinden sich beide mit einem Broker | HomeSphere verbindet sich direkt mit dem Board |
| Ablauf | Das Board sendet jede Messung von selbst | HomeSphere fragt ab |
| Temperatur, Luftfeuchte | ja | ja |
| Luftdruck, Empfangspegel (ab 0.12.0) | ja | ja |
| Beschleunigung, Magnetfeld, Drehrate | ja, im Topic `motion` (ab 0.12.0) | ja (Drehrate ab 0.12.0) |
| Tastendrücke (ab 0.12.0) | als Ereignis | als Zähler |
| Gaswerte (nur mit zusätzlichem Sensor) | ja | ja |
| Laufzeit, Firmwareversion | nein | ja |
| Ausfall erkennen | Broker meldet `offline` | Abfrage scheitert |
| Adresse des Boards | beliebig, auch wechselnd | muss fest sein |
| Anmeldung | Benutzer und Kennwort am Broker | keine |
| Verschlüsselung | keine | keine |

**Empfehlung:** MQTT für die Messwerte verwenden. Modbus dazunehmen, wenn HomeSphere Laufzeit, Firmwareversion oder Tastenzähler braucht oder kein Broker laufen soll. Denselben Messwert nicht aus beiden Wegen speichern, sonst steht er doppelt in der Datenbank.

**Grenze:** Die Firmware ab 0.13.0 ist für Messwerte und Anzeige freigegeben (0.14.0 als Ausnahme), nur mit IPv4 und ohne Gassensoren ([modbus.md](modbus.md)). In einem vollen WLAN können einzelne Messwerte einige Sekunden später kommen. Alarme und Heizungsregelung sollten sich nicht allein auf dieses Board stützen.

## 2. Board vorbereiten

Eingestellt wird mit MXFlash (Gruppe „Protokolle“) oder über die serielle Konsole. Neu flashen ist dafür nicht nötig.

| Betriebsart | Konsole | Broker |
|---|---|---|
| nur MQTT (Vorgabe) | `mqtt ein`, `modbus aus` | nötig |
| nur Modbus | `mqtt aus`, `modbus ein` | nicht nötig |
| beides | `mqtt ein`, `modbus ein` | nötig |

Danach `speichern`. Beide Protokolle setzen dabei kurz aus.

Diese Angaben braucht HomeSphere:

- **Knotenkennung** `<id>`: 1 bis 16 Zeichen aus `a-z`, `0-9`, `-`, `_`. Sie ist der Name des Boards und bei MQTT Teil jedes Topics.
- **Für MQTT:** Adresse und Port des Brokers und ein **eigenes** Konto für HomeSphere.
- **Für Modbus:** Adresse des Boards. Feste IP einstellen oder im Router reservieren. Der Port ist immer 502.

**Die Reservierung im Router hängt an der MAC-Adresse.** Wer die MAC-Adresse des Boards ändert (Konsole `mac` oder MXFlash), bekommt per DHCP eine neue IP-Adresse, und HomeSphere fragt ins Leere. Deshalb bei einem Board die MAC-Adresse beibehalten und die Adresse in HomeSphere einstellbar machen.

## 3. MQTT

### 3.1 Topics

| Topic | Inhalt | QoS | retained |
|---|---|---|---|
| `homesphere/edge/<id>/telemetry` | Messwerte als JSON, etwa alle 3 s | 0 | nein |
| `homesphere/edge/<id>/availability` | `online` oder `offline` | 1 | ja |
| `homesphere/edge/<id>/motion` | Beschleunigung, Drehrate, Magnetfeld als JSON, etwa alle 3 s (ab 0.12.0) | 0 | nein |
| `homesphere/edge/<id>/button/a`, `…/button/b` | `press` bei jedem Tastendruck (ab 0.12.0) | 0 | nein |

Mit `homesphere/edge/+/telemetry` und `homesphere/edge/+/availability` empfängt HomeSphere alle Boards. Die Knotenkennung ist der dritte Teil des Topics.

### 3.2 Messwerte

Nachricht eines Boards ohne Gassensor (ab 0.12.0, davor ohne `p` und `rssi`):

```json
{"v":1,"t":24.3,"h":53.8,"p":1013.2,"rssi":-52}
```

| Feld | Bedeutung | Einheit | vorhanden |
|---|---|---|---|
| `v` | Fassung des Formats, zurzeit 1 | | immer |
| `t` | Temperatur | °C, eine Nachkommastelle | immer |
| `h` | relative Luftfeuchte | %, eine Nachkommastelle | immer |
| `p` | Luftdruck am Ort des Boards, nicht auf Meereshöhe umgerechnet | hPa, eine Nachkommastelle | ab 0.12.0, solange der Sensor antwortet |
| `rssi` | Empfangspegel des Routers am Board | dBm, ganze Zahl, negativ | ab 0.12.0, sobald bekannt |
| `c` | eCO2 | ppm | nur mit Gassensor SGP30 |
| `o` | TVOC | ppb | nur mit Gassensor SGP30 |
| `no2`, `eth`, `voc`, `co` | Rohwerte des Multichannel-Gassensors | **keine ppm**, nur zum Vergleich mit sich selbst | nur mit diesem Sensor |

Regeln für den Empfang:

- Unbekannte Felder ignorieren. Bei `v` ungleich 1 die Nachricht verwerfen und das protokollieren.
- **Die Nachricht enthält keine Uhrzeit.** Das Board kennt keine. HomeSphere speichert den Zeitpunkt des Empfangs.
- Zahlen haben einen Punkt als Dezimaltrenner, unabhängig von der Spracheinstellung.
- Nach dem Verbinden gibt es keinen gespeicherten letzten Messwert. Der erste kommt nach etwa 3 s.
- Fällt der Klimasensor aus, kommt keine `telemetry`, auch nicht mit Luftdruck und Pegel. `motion` kommt weiter. Ein Ersatzwert wird nie gesendet.

**Bewegung (ab 0.12.0):** `{"v":1,"acc":[12,-7,1003],"gyr":[-0.3,1.2,0.0],"mag":[-212,431,-88]}`, jeweils X, Y, Z in mg, °/s und mG. Fällt ein Sensor aus, fehlt sein Feld. Die Werte sind Momentaufnahmen, siehe [sensoren-tasten.md](sensoren-tasten.md).

**Tasten (ab 0.12.0):** Ein Druck ist ein Ereignis, kein Zustand. Ohne Verbindung geht er verloren. Wer keinen verpassen darf, vergleicht die Zähler in den Modbus-Registern 30 und 31.

### 3.3 Ist der Wert noch aktuell?

| Lage | Anzeige in HomeSphere |
|---|---|
| `online`, letzte Messung höchstens 15 s alt | aktuell |
| `online`, letzte Messung älter als 15 s | veraltet: Funkstörung oder Sensorfehler |
| `offline` | nicht erreichbar |
| Verbindung zum Broker fehlt | unbekannt, denn HomeSphere hört gerade nichts |

- 15 s sind ein Vorschlag (fünf ausgelassene Messungen).
- Verliert das Board Strom oder WLAN, meldet der Broker `offline` erst nach etwa 45 s. Deshalb zusätzlich das Alter der letzten Messung prüfen.
- Das Board speichert nichts. Was während einer Unterbrechung gemessen wird, fehlt für immer. Solche Lücken nicht mit dem letzten Wert auffüllen.

### 3.4 Broker

- MQTT 3.1.1 über einfaches TCP. TLS kann das Board nicht. Nur im eigenen Netz verwenden.
- **Die Client-ID von HomeSphere muss sich von jeder Knotenkennung unterscheiden.** Bei gleicher Client-ID wirft der Broker das Board hinaus.
- HomeSphere braucht nur Leserechte. Beispiel für die `acl_file` von Mosquitto:

```
user <HOMESPHERE-KONTO>
topic read homesphere/edge/+/telemetry
topic read homesphere/edge/+/availability
topic read homesphere/edge/+/motion
topic read homesphere/edge/+/button/+
```

Die Rechte des Board-Kontos stehen in [mqtt-anbindung.md](mqtt-anbindung.md), Abschnitt 2.

### 3.5 Test ohne HomeSphere

```
mosquitto_sub -h <BROKER> -p <PORT> -u <KONTO> -P <KENNWORT> -t 'homesphere/edge/<id>/#' -v
```

Sofort erscheint `availability online`, spätestens nach einigen Sekunden die erste `telemetry`.

Kommt hier etwas an und in HomeSphere nichts, liegt der Fehler in HomeSphere. Kommt auch hier nichts an, der Reihe nach prüfen:

1. **Richtiger Broker und Port?** Auf einem Rechner können mehrere Broker laufen, zum Beispiel auf 1883 und auf einem Testport. HomeSphere muss denselben verwenden, der im Board eingestellt ist (Konsole: `zeigen`).
2. **Richtige Kennung?** Nach einer Änderung der Knotenkennung heißen alle Topics anders. Mit `-t 'homesphere/edge/+/availability'` erscheinen alle Boards, die der Broker kennt.
3. **Steht dort `offline`?** Dann war das Board früher an diesem Broker und ist es nicht mehr. Die Meldung ist gespeichert und bleibt nach einem Wechsel von Broker oder Kennung stehen.
4. **Kommt gar nichts?** Dann fehlt meist das Leserecht (3.4).

### 3.6 Beispiel in C#

Für .NET 10 mit dem Paket **MQTTnet 4.3.7.1207**, das HomeSphere bereits verwendet. In MQTTnet 5 heißen einige Klassen anders. Geprüft unter .NET 10 mit einem Board mit Firmware 0.7.2.

```csharp
using System.Text;
using System.Text.Json;
using MQTTnet;
using MQTTnet.Client;
using MQTTnet.Protocol;

public sealed record EdgeClimate(string NodeId, double TemperatureC, double HumidityPercent, DateTimeOffset ReceivedUtc);

public sealed class EdgeNodeMqttReader(string host, int port, string user, string password)
{
    public event Action<EdgeClimate>? Measured;
    public event Action<string, bool>? AvailabilityChanged;      // Knotenkennung, online

    /// <summary>Läuft bis zum Abbruch und verbindet nach jeder Unterbrechung neu.</summary>
    public async Task RunAsync(CancellationToken ct)
    {
        using IMqttClient client = new MqttFactory().CreateMqttClient();
        client.ApplicationMessageReceivedAsync += e =>
        {
            Handle(e.ApplicationMessage.Topic, e.ApplicationMessage.PayloadSegment);
            return Task.CompletedTask;
        };
        MqttClientOptions options = new MqttClientOptionsBuilder()
            .WithTcpServer(host, port)
            .WithCredentials(user, password)
            .WithClientId("homesphere-" + Guid.NewGuid().ToString("N")[..8])   // nie eine Knotenkennung
            .WithKeepAlivePeriod(TimeSpan.FromSeconds(30))
            .Build();

        while (!ct.IsCancellationRequested)
        {
            try
            {
                if (!client.IsConnected)
                {
                    await client.ConnectAsync(options, ct);
                    // Nach jedem Verbinden neu abonnieren.
                    await client.SubscribeAsync("homesphere/edge/+/availability", MqttQualityOfServiceLevel.AtLeastOnce, ct);
                    await client.SubscribeAsync("homesphere/edge/+/telemetry", MqttQualityOfServiceLevel.AtMostOnce, ct);
                }
            }
            catch (Exception ex) when (!ct.IsCancellationRequested)
            {
                Console.Error.WriteLine($"MQTT: {ex.GetType().Name}");
            }

            try { await Task.Delay(TimeSpan.FromSeconds(5), ct); }
            catch (OperationCanceledException) { break; }
        }
    }

    private void Handle(string topic, ReadOnlyMemory<byte> payload)
    {
        string[] part = topic.Split('/');                        // homesphere/edge/<id>/telemetry
        if (part.Length != 4) return;
        if (part[3] == "availability")
        {
            AvailabilityChanged?.Invoke(part[2], Encoding.UTF8.GetString(payload.Span) == "online");
            return;
        }
        if (part[3] != "telemetry") return;
        try
        {
            using JsonDocument json = JsonDocument.Parse(payload);
            JsonElement root = json.RootElement;
            if (root.GetProperty("v").GetInt32() != 1) return;    // unbekannte Fassung
            Measured?.Invoke(new EdgeClimate(part[2], root.GetProperty("t").GetDouble(),
                root.GetProperty("h").GetDouble(), DateTimeOffset.UtcNow));
        }
        catch (Exception ex) when (ex is JsonException or KeyNotFoundException or InvalidOperationException or FormatException)
        {
            Console.Error.WriteLine($"Unlesbare Nachricht von {part[2]}");
        }
    }
}
```

### 3.7 Discovery für Home Assistant

Das Board meldet seine Sensoren und LEDs zusätzlich nach dem Discovery-Schema von Home Assistant an (retained, QoS 1). HomeSphere braucht das nicht, kann es aber nutzen, um neue Boards samt Einheiten zu erkennen.

| Topic | Inhalt |
|---|---|
| `homeassistant/sensor/<id>/hts_temp/config`, `…/hts_hum/config` | Temperatur, Luftfeuchte |
| `homeassistant/sensor/<id>/lps_press/config`, `…/wlan_rssi/config` | Luftdruck, Empfangspegel (ab 0.12.0) |
| `homeassistant/sensor/<id>/sgp30_eco2/config`, `…/sgp30_tvoc/config` | nur mit SGP30 |
| `homeassistant/sensor/<id>/mgas_no2/config`, `…/mgas_eth/config`, `…/mgas_voc/config`, `…/mgas_co/config` | nur mit Multichannel-Gassensor |
| `homeassistant/light/<id>/led_user/config`, `…/led_rgb/config` | LEDs |
| `homeassistant/device_automation/<id>/button_a/config`, `…/button_b/config` | Tasten als Auslöser (ab 0.12.0) |

```json
{"name":"Temperatur","uniq_id":"<id>_hts_temp","stat_t":"homesphere/edge/<id>/telemetry","val_tpl":"{{value_json.t}}","unit_of_meas":"°C","dev_cla":"temperature","stat_cla":"measurement","avty_t":"homesphere/edge/<id>/availability","dev":{"ids":"<id>","name":"EdgeNode <id>"}}
```

- Die Schlüssel sind die Kurzformen von Home Assistant, zum Beispiel `stat_t` für `state_topic`.
- Nach einer Änderung der Knotenkennung bleiben die Anmeldungen der alten Kennung im Broker stehen, bis jemand sie löscht.
- Zum Mitlesen braucht das Konto zusätzlich `topic read homeassistant/#`.

## 4. Modbus TCP

### 4.1 Eckdaten

| | |
|---|---|
| Rolle | Board = Server (Slave), HomeSphere = Client (Master) |
| Port | 502 |
| Funktion zum Lesen | 03 oder 04, beide liefern in Register 0 bis 31 dasselbe |
| Adressen | ab **0**. Manche Programme zählen ab 1 oder schreiben 40001 für Register 0 |
| Unit-ID | beliebig, zum Beispiel 1 |
| Bytefolge | höherwertiges Byte zuerst |
| 32-Bit-Werte | höherwertiges **Wort** zuerst |

### 4.2 Register

| Adresse | Inhalt | Typ | Umrechnung | Ersatzwert, wenn ungültig |
|---|---|---|---|---|
| 0 | Fassung der Tabelle, zurzeit 1 | uint16 | | |
| 1 | Gültig-Bits, siehe 4.3 | Bits | | |
| 2–3 | Laufzeit seit dem Start | uint32 | s | |
| 4 | Temperatur | int16 | ÷ 10 = °C | `0x8000` |
| 5 | relative Luftfeuchte | uint16 | ÷ 10 = % | `0xFFFF` |
| 6, 7, 8 | Beschleunigung X, Y, Z | int16 | mg (1000 = Erdbeschleunigung) | `0x8000` |
| 9–10, 11–12, 13–14 | Magnetfeld X, Y, Z | int32 | mG (10 mG = 1 µT) | `0x80000000` |
| 15 | eCO2 (SGP30) | uint16 | ppm | `0xFFFF` |
| 16 | TVOC (SGP30) | uint16 | ppb | `0xFFFF` |
| 17–20 | NO2, Ethanol, VOC, CO (Multichannel) | uint16 | Rohwerte, keine ppm | `0xFFFF` |
| 21 | Alter der letzten Messung | uint16 | s | `0xFFFF` = noch keine Messung |
| 22, 23, 24 | Firmware: Major, Minor, Patch | uint16 | | |
| 25 | Luftdruck (ab 0.12.0) | uint16 | ÷ 10 = hPa | `0xFFFF` |
| 26, 27, 28 | Drehrate X, Y, Z (ab 0.12.0) | int16 | ÷ 10 = °/s | `0x8000` |
| 29 | Empfangspegel des Routers am Board (ab 0.12.0) | int16 | dBm | `0x8000` |
| 30, 31 | Tastendrücke A und B seit dem Start (ab 0.12.0) | uint16 | | |

### 4.3 Was ist gültig?

Register 1 sagt, welche Werte gelten:

| Bit | Maske | gilt für |
|---|---|---|
| 0 | `0x0001` | Temperatur und Luftfeuchte |
| 1 | `0x0002` | Beschleunigung |
| 2 | `0x0004` | Magnetfeld |
| 3 | `0x0008` | eCO2, TVOC |
| 4 | `0x0010` | Multichannel-Rohwerte |
| 5 | `0x0020` | Luftdruck |
| 6 | `0x0040` | Drehrate |
| 7 | `0x0080` | Empfangspegel |

- **Maßgeblich ist das Bit, nicht der Ersatzwert.** Ein Gas-Rohwert darf echt `0xFFFF` sein.
- Zusätzlich Register 21 prüfen. Über 15 s gelten die Werte als veraltet.
- Register 21 beginnt neu, sobald **einer** der drei Bordsensoren (Klima, Beschleunigung, Magnetfeld) gemessen hat. Ob ein bestimmter Sensor dabei war, zeigt nur sein Bit.
- Ohne Gassensor sind die Bits 3 und 4 dauerhaft 0. Das ist kein Fehler.

### 4.4 Abfragen

Ein einziger Befehl genügt: **Funktion 03, Start 0, Anzahl 25**, für die neuen Werte ab 0.12.0 Anzahl 32. Ältere Firmware liefert dort Nullen und nicht gesetzte Gültig-Bits. So stammen alle Werte aus derselben Antwort.

```
Anfrage:  00 01  00 00  00 06  01  03  00 00  00 19
          Nummer Protok. Länge Unit Fkt Start  Anzahl 25
Antwort:  00 01  00 00  00 35  01  03  32  <50 Byte Registerinhalt>
```

- Alle 3 s abfragen. Öfter gibt es keine neuen Werte.
- Die Verbindung offen halten und wiederverwenden. Bei Abständen über 10 s ist es besser, je Abfrage neu zu verbinden und danach zu trennen.
- Zeitgrenze für die Antwort: mindestens 5 s. Bei schwachem Funk dauert es manchmal länger als üblich.
- Nach Zeitüberschreitung oder Abbruch die Verbindung schließen, 5 s warten und neu aufbauen.
- Höchstens **zwei** Gegenstellen gleichzeitig. Eine dritte kommt erst zum Zug, wenn eine der beiden 10 s lang nichts gesendet hat, und verdrängt sie dann. Mit einer Abfrage alle 3 s behält HomeSphere seinen Platz.
- Nach 120 s ohne Anfrage trennt das Board.

### 4.5 Umrechnen

| Register | Rohwert | Rechnung | Ergebnis |
|---|---|---|---|
| 4 | `0x00F3` | 243 ÷ 10 | 24,3 °C |
| 4 | `0xFFC8` | als int16: −56 ÷ 10 | −5,6 °C |
| 5 | `0x021A` | 538 ÷ 10 | 53,8 % |
| 9–10 | `0xFFFF 0xFF2C` | als int32 | −212 mG |
| 11–12 | `0x0001 0x1170` | 1 × 65536 + 4464 | 70000 mG |

Zwei typische Fehler:

- **6548,0 °C statt −5,6 °C:** Das Register wurde ohne Vorzeichen gelesen.
- **292552705 statt 70000:** Die beiden Wörter sind vertauscht.

### 4.6 Fehlerantworten

Das Board antwortet mit Funktion + `0x80` und einem Code:

| Code | Bedeutung | Abhilfe |
|---|---|---|
| 01 | Funktion unbekannt | 03 oder 04 verwenden |
| 02 | Adresse nicht vorhanden | Bereich 0 bis 31 einhalten |
| 03 | Anfrage falsch aufgebaut | Anzahl prüfen |

### 4.7 Beispiel in C#

Kommt ohne zusätzliches Paket aus. Geprüft unter .NET 10 gegen ein Testprogramm mit dem Protokollkern der Firmware, noch nicht gegen ein Board. Dieselbe Anfrage (Start 0, Anzahl 25) beantwortet ein Board mit 0.7.2 wie beschrieben.

```csharp
using System.Buffers.Binary;
using System.Net.Sockets;

public sealed record EdgeSnapshot(
    TimeSpan Uptime, Version Firmware, int? AgeSeconds,
    double? TemperatureC, double? HumidityPercent,
    int[]? AccelerationMg, int[]? MagneticMilligauss,
    int? Eco2Ppm, int? TvocPpb, int[]? GasRaw, DateTimeOffset ReceivedUtc);

/// <summary>Eine Verbindung zu einem Board. Nach jeder Ausnahme verwerfen und neu anlegen. Nicht gleichzeitig aus mehreren Threads nutzen.</summary>
public sealed class EdgeNodeModbusReader : IDisposable
{
    private const ushort Count = 25;
    private readonly TcpClient _tcp = new() { NoDelay = true };
    private ushort _id;

    public static async Task<EdgeNodeModbusReader> ConnectAsync(string host, int port = 502, CancellationToken ct = default)
    {
        var reader = new EdgeNodeModbusReader();
        try
        {
            using var limit = CancellationTokenSource.CreateLinkedTokenSource(ct);
            limit.CancelAfter(TimeSpan.FromSeconds(5));
            await reader._tcp.ConnectAsync(host, port, limit.Token);
            return reader;
        }
        catch
        {
            reader.Dispose();
            throw;
        }
    }

    public async Task<EdgeSnapshot> ReadAsync(CancellationToken ct = default)
    {
        using var limit = CancellationTokenSource.CreateLinkedTokenSource(ct);
        limit.CancelAfter(TimeSpan.FromSeconds(5));
        NetworkStream stream = _tcp.GetStream();

        var request = new byte[12];
        BinaryPrimitives.WriteUInt16BigEndian(request, ++_id);
        request[5] = 6;                                                       // Länge
        request[6] = 1;                                                       // Unit-ID
        request[7] = 3;                                                       // Funktion 03
        BinaryPrimitives.WriteUInt16BigEndian(request.AsSpan(10), Count);     // Start 0, Anzahl 25
        await stream.WriteAsync(request, limit.Token);

        var head = new byte[7];
        await stream.ReadExactlyAsync(head, limit.Token);
        int length = BinaryPrimitives.ReadUInt16BigEndian(head.AsSpan(4)) - 1;
        if (BinaryPrimitives.ReadUInt16BigEndian(head) != _id || head[2] != 0 || head[3] != 0 || length is < 2 or > 253)
        {
            throw new InvalidDataException("Antwort passt nicht zur Anfrage.");
        }

        var body = new byte[length];
        await stream.ReadExactlyAsync(body, limit.Token);
        if (body[0] == 0x83) throw new InvalidDataException($"Modbus-Ausnahme {body[1]:00}");
        if (body[0] != 3 || body[1] != Count * 2 || length != 2 + Count * 2)
        {
            throw new InvalidDataException("Unerwartete Antwort.");
        }

        return Decode(body.AsSpan(2));
    }

    private static EdgeSnapshot Decode(ReadOnlySpan<byte> data)
    {
        var r = new ushort[Count];
        for (int i = 0; i < Count; i++) r[i] = BinaryPrimitives.ReadUInt16BigEndian(data[(2 * i)..]);
        if (r[0] != 1) throw new InvalidDataException($"Registertabelle Fassung {r[0]} ist unbekannt.");

        bool Valid(int bit) => (r[1] >> bit & 1) != 0;
        int Int32(int at) => unchecked((int)((uint)r[at] << 16 | r[at + 1]));

        return new EdgeSnapshot(
            TimeSpan.FromSeconds((uint)Int32(2)),
            new Version(r[22], r[23], r[24]),
            r[21] == 0xFFFF ? null : r[21],
            Valid(0) ? (short)r[4] / 10.0 : null,
            Valid(0) ? r[5] / 10.0 : null,
            Valid(1) ? [(short)r[6], (short)r[7], (short)r[8]] : null,
            Valid(2) ? [Int32(9), Int32(11), Int32(13)] : null,
            Valid(3) ? r[15] : null,
            Valid(3) ? r[16] : null,
            Valid(4) ? [r[17], r[18], r[19], r[20]] : null,
            DateTimeOffset.UtcNow);
    }

    public void Dispose() => _tcp.Dispose();
}
```

Aufruf in einer Dauerschleife:

```csharp
while (!ct.IsCancellationRequested)
{
    try
    {
        using EdgeNodeModbusReader board = await EdgeNodeModbusReader.ConnectAsync(host, port, ct);
        while (true)
        {
            handle(await board.ReadAsync(ct));
            await Task.Delay(TimeSpan.FromSeconds(3), ct);
        }
    }
    catch (Exception ex) when (!ct.IsCancellationRequested)
    {
        Console.Error.WriteLine($"Modbus: {ex.GetType().Name}");              // Board als nicht erreichbar anzeigen
        await Task.Delay(TimeSpan.FromSeconds(5), ct);
    }
}
```

### 4.8 Test ohne HomeSphere

Mit Python 3 aus dem Firmware-Repo:

```
python3 tools/modbus_probe.py <ADRESSE-DES-BOARDS> lesen
```

## 5. Gemeinsame Zuordnung

Damit HomeSphere denselben Messwert unabhängig vom Weg gleich speichert:

| Größe | Einheit | MQTT | Modbus |
|---|---|---|---|
| Temperatur | °C | `t` | Register 4 ÷ 10 |
| Luftfeuchte | % | `h` | Register 5 ÷ 10 |
| eCO2 | ppm | `c` | Register 15 |
| TVOC | ppb | `o` | Register 16 |
| NO2, Ethanol, VOC, CO | Rohwert | `no2`, `eth`, `voc`, `co` | Register 17, 18, 19, 20 |
| Beschleunigung X, Y, Z | mg | – | Register 6, 7, 8 |
| Magnetfeld X, Y, Z | mG | – | Register 9–10, 11–12, 13–14 |

- **Schlüssel des Geräts** ist die Knotenkennung. Über Modbus liefert das Board sie nicht. HomeSphere muss sie dort zusammen mit der Adresse konfigurieren.
- Ungültige Werte als „kein Wert“ speichern, nicht als 0.
- Nicht jede Messung muss in die Datenbank. Ein Board liefert etwa 1200 Messungen je Stunde, also rund 29 000 am Tag. Ein Mittelwert je Minute reicht für Verläufe meist aus.

## 6. Sicherheit

- Beide Wege sind unverschlüsselt. Nur im vertrauenswürdigen Netz betreiben, am besten in einem eigenen VLAN.
- **Modbus hat keine Anmeldung.** Wer Port 502 erreicht, kann auch die LEDs schalten und bei eingeschaltetem Schalter das Board neu starten oder seine Sendeleistung senken. Wenn möglich, in der Firewall nur HomeSphere zulassen. Port 502 nie ins Internet freigeben.
- HomeSphere bekommt am Broker ein eigenes Konto nur mit Leserechten. Das Kennwort gehört in den geschützten Speicher von HomeSphere, nicht in Quelltext oder Protokolle.

## 7. Wenn nichts ankommt

Das Display des Boards zeigt rechts zwei Kürzel: in der ersten Zeile, was eingeschaltet ist, in der zweiten, was verbunden ist. `MQ` steht für MQTT, `MB` für Modbus, `BI` für beides, `--` für nichts.

| Beobachtung | Wahrscheinliche Ursache |
|---|---|
| Zweite Zeile `--`, MQTT eingeschaltet | Board erreicht WLAN oder Broker nicht, oder das Broker-Konto stimmt nicht |
| Zweite Zeile `MQ`, HomeSphere empfängt nichts | HomeSphere verwendet einen anderen Broker oder Port oder eine alte Knotenkennung (3.5). Sonst: Leserecht des HomeSphere-Kontos fehlt oder falsches Topic. Mosquitto verweigert das Lesen ohne Fehlermeldung |
| `online`, aber keine Messwerte | Schreibrecht des Board-Kontos auf `telemetry` fehlt, oder der Klimasensor ist gestört |
| Board verliert immer wieder die Verbindung zum Broker | Zweiter Client mit derselben Client-ID |
| Modbus: Verbindung abgelehnt | Modbus ist ausgeschaltet, oder zwei andere Gegenstellen sind verbunden |
| Modbus: Zeitüberschreitung, MQTT läuft weiter | **Die IP-Adresse des Boards hat sich geändert** (Abschnitt 2). Neue Adresse im Router nachsehen |
| Modbus: Zeitüberschreitung, auch MQTT `offline` | Board ohne WLAN oder ohne Strom |
| Windows-`ping` meldet „Empfangen“, aber nichts geht | „Zielhost nicht erreichbar“ zählt Windows als empfangen. Nur Zeilen mit `Zeit=` und `TTL=` sind Antworten des Boards |
| Display zeigt `ABBRUCH E…` | Dauerhafter Sensorfehler. Beide Protokolle sind aus, bis das Board neu startet |

## 8. Prüfliste für die Umsetzung

- [ ] Eigenes Konto am Broker mit Leserechten, eigene Client-ID
- [ ] Nach einer Unterbrechung wird neu verbunden und neu abonniert
- [ ] Zeitpunkt des Empfangs wird gespeichert
- [ ] Alter der Messung wird geprüft, veraltete Werte sind als solche erkennbar
- [ ] Modbus: Gültig-Bits ausgewertet, negative Temperaturen richtig gelesen
- [ ] Fehlende Gasfelder führen zu keinem Fehler
- [ ] Versuch: Board 1 Minute vom Strom trennen. HomeSphere zeigt „nicht erreichbar“ und danach wieder Werte

## Weitere Unterlagen

[mqtt-anbindung.md](mqtt-anbindung.md) (Broker, Rechte), [modbus.md](modbus.md) (alle Funktionen, Messreihen), [leds.md](leds.md) (LEDs schalten), [fernneustart.md](fernneustart.md), [sendeleistung.md](sendeleistung.md) (Sendeleistung verstellen, ab 0.11.0), [gassensor.md](gassensor.md) und [multigas.md](multigas.md) (Gaswerte).
