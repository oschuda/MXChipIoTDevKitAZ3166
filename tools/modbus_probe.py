#!/usr/bin/env python3
"""modbus_probe.py - prueft den Modbus-TCP-Server des Boards. Nur Standardbibliothek. Registertabelle: docs/modbus.md

  modbus_probe.py <adresse> lesen                      alle Register, Coils und die Farbe
  modbus_probe.py <adresse> led gelb|rgb ein|aus       LED schalten und zuruecklesen
  modbus_probe.py <adresse> farbe 255 128 0            Farbe setzen und zuruecklesen (schaltet die LED nicht ein)
  modbus_probe.py <adresse> leistung                   Zustand der Sendeleistung (docs/sendeleistung.md)
  modbus_probe.py <adresse> leistung 17 40             Nummer 17, 10 dBm (Viertel-dBm) anfordern und bis zum Ergebnis verfolgen
  modbus_probe.py <adresse> regeln                     Ausnahmen der Pruefkette, aendert nichts am Board
  modbus_probe.py <adresse> last [--sekunden 60] [--pause 1.0] [--gegenstellen 2]
  modbus_probe.py <adresse> verbindung                 Abbruch, Schliessen, stumme und dritte Gegenstelle (etwa 25 s)

"verbindung" braucht beide Plaetze des Boards: vorher andere Gegenstellen beenden. Rueckgabe 0 = alles in Ordnung.
"""
import argparse
import socket
import struct
import sys
import threading
import time

TIMEOUT = 5.0
EVICT_S, PARTIAL_S = 10.0, 5.0
NAMES = {1: "Funktion", 2: "Adresse", 3: "Wert", 6: "beschaeftigt"}


class ModbusError(Exception):
    def __init__(self, code):
        super().__init__(f"Ausnahme {code:02d} ({NAMES.get(code, '?')})")
        self.code = code


class Client:
    def __init__(self, addr):
        self.s = socket.create_connection(addr, TIMEOUT)
        self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.tid = 0

    def exact(self, n):
        out = b""
        while len(out) < n:
            part = self.s.recv(n - len(out))
            if not part:
                raise ConnectionError("Board hat getrennt")
            out += part
        return out

    def ask(self, pdu):
        self.tid = self.tid % 0xFFFF + 1
        self.s.sendall(struct.pack(">HHHB", self.tid, 0, len(pdu) + 1, 1) + pdu)
        tid, proto, n, unit = struct.unpack(">HHHB", self.exact(7))
        if (tid, proto, unit) != (self.tid, 0, 1) or not 3 <= n <= 254:
            raise ValueError("Kopf der Antwort passt nicht zur Anfrage")
        r = self.exact(n - 1)
        if r[0] == pdu[0] | 0x80 and len(r) == 2:
            raise ModbusError(r[1])
        if r[0] != pdu[0]:
            raise ValueError("Antwort auf eine andere Funktion")
        return r[1:]

    def regs(self, at, n, fn=3):
        r = self.ask(struct.pack(">BHH", fn, at, n))
        if len(r) != 1 + 2 * n or r[0] != 2 * n:
            raise ValueError("Laenge der Antwort falsch")
        return struct.unpack(f">{n}H", r[1:])

    def coils(self):
        r = self.ask(struct.pack(">BHH", 1, 0, 2))
        if len(r) != 2 or r[0] != 1 or r[1] > 3:
            raise ValueError("Antwort auf Coils falsch")
        return r[1] & 1, r[1] >> 1

    def coil(self, at, on):
        q = struct.pack(">HH", at, 0xFF00 if on else 0)
        if self.ask(b"\x05" + q) != q:
            raise ValueError("Schreiben nicht bestaetigt")

    def color(self, rgb):
        if self.ask(struct.pack(">BHHB3H", 16, 100, 3, 6, *rgb)) != struct.pack(">HH", 100, 3):
            raise ValueError("Schreiben nicht bestaetigt")

    def close(self):
        self.s.close()

    def reset(self):
        self.s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii" if sys.platform != "win32" else "hh", 1, 0))
        self.s.close()


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def s32(hi, lo):
    v = hi << 16 | lo
    return v - (1 << 32) if v & 0x80000000 else v


def show(c):
    r = c.regs(0, 32)
    if r[0] != 1:
        raise ValueError(f"Registertabelle Fassung {r[0]}, dieses Werkzeug kennt nur 1")
    if c.regs(4, 11, 4) != c.regs(4, 11, 3):
        print("Hinweis: 03 und 04 verschieden (Messung dazwischen?)")
    ok = [bool(r[1] >> i & 1) for i in range(8)]

    def line(name, valid, text):
        print(f"{name:16}{text if valid else 'ungueltig'}")

    print(f"{'Firmware':16}{r[22]}.{r[23]}.{r[24]}, Laufzeit {r[2] << 16 | r[3]} s, letzte Messung vor {r[21]} s, Gueltig-Bits 0x{r[1]:02x}")
    line("Klima", ok[0], f"{s16(r[4]) / 10:.1f} C, {r[5] / 10:.1f} %")
    line("Beschleunigung", ok[1], "{} {} {} mg".format(*map(s16, r[6:9])))
    line("Magnetfeld", ok[2], "{} {} {} mG".format(*(s32(r[i], r[i + 1]) for i in (9, 11, 13))))
    line("SGP30", ok[3], f"eCO2 {r[15]} ppm, TVOC {r[16]} ppb")
    line("Multigas", ok[4], "NO2 {} Ethanol {} VOC {} CO {} (roh)".format(*r[17:21]))
    line("Luftdruck", ok[5], f"{r[25] / 10:.1f} hPa")
    line("Drehrate", ok[6], "{:.1f} {:.1f} {:.1f} Grad/s".format(*(s16(v) / 10 for v in r[26:29])))
    line("Empfangspegel", ok[7], f"{s16(r[29])} dBm")
    print(f"{'Tasten':16}A {r[30]}, B {r[31]}")
    user, rgb = c.coils()
    print(f"{'LEDs':16}gelb {'ein' if user else 'aus'}, RGB {'ein' if rgb else 'aus'}, Farbe {','.join(map(str, c.regs(100, 3)))}")


CHECKS = [                                      # Anfrage, erwartete Ausnahme
    ("Funktion 7 unbekannt", b"\x07", 1),
    ("16 mit Anzahl 0", struct.pack(">BHHB", 16, 100, 0, 0), 3),
    ("16 ab 99 mit falscher Bytezahl", struct.pack(">BHHB2H", 16, 99, 2, 3, 1, 1), 3),
    ("16 ab 99", struct.pack(">BHHB2H", 16, 99, 2, 4, 1, 1), 2),
    ("16 ab 100 mit vier Registern", struct.pack(">BHHB4H", 16, 100, 4, 8, 1, 1, 1, 1), 2),
    ("16 ab 99 mit 256", struct.pack(">BHHB2H", 16, 99, 2, 4, 1, 256), 2),
    ("16 ab 100 mit 256", struct.pack(">BHHB3H", 16, 100, 3, 6, 1, 1, 256), 3),
    ("06 auf Messwert", struct.pack(">BHH", 6, 4, 1), 2),
    ("05 mit unzulaessigem Wert", struct.pack(">BHH", 5, 0, 1), 3),
    ("05 auf Coil 2", struct.pack(">BHH", 5, 2, 0xFF00), 2),
    ("03 ueber das Ende", struct.pack(">BHH", 3, 31, 2), 2),
    ("03 mit 126 Registern", struct.pack(">BHH", 3, 0, 126), 3),
    ("04 auf Farbe", struct.pack(">BHH", 4, 100, 3), 2),
]


def rules(c):
    before, bad = (c.coils(), c.regs(100, 3)), 0
    for name, pdu, want in CHECKS:
        try:
            c.ask(pdu)
            got = 0
        except ModbusError as e:
            got = e.code
        bad += got != want
        print(f"{'ok' if got == want else 'FEHLER':8}{name}: {got:02d}, erwartet {want:02d}")
    if (c.coils(), c.regs(100, 3)) != before:
        print("FEHLER  abgelehnte Anfragen haben die LEDs veraendert")
        bad += 1
    return bad


STATES = ("idle", "probing", "committed", "recovering")
REASONS = ("none", "invalid", "range", "busy", "id_blocked", "locked", "no_ack", "link_lost", "driver", "outage")


def power(c):
    r = c.regs(120, 10)
    if r[0] >= len(STATES) or r[1] >= len(REASONS):
        raise ValueError("unbekannter Zustand oder Grund")
    want, cap, read, lkg, top = ("-" if v == 0x8000 else f"{s16(v) / 4:.2f}" for v in (*r[2:6], r[9]))
    return r, (f"{STATES[r[0]]}, Grund {REASONS[r[1]]}, Nummer {r[6] << 16 | r[7]}, angefordert {want}, gilt {cap}, "
               f"Chip {read}, bestaetigt {lkg}, hoechstens {top} dBm, abgelehnt und zurueckgenommen {r[8]}")


def set_power(addr, c, number, qdbm, limit=400.0):
    """Fordert an und fragt weiter ab, denn die Antworten sind die Quittungen. True = bestaetigt"""
    q = struct.pack(">HH", 130, 3)
    if c.ask(b"\x10" + q + struct.pack(">BIh", 6, number, qdbm)) != q:
        raise ValueError("Schreiben nicht bestaetigt")
    start, before = time.monotonic(), None
    while time.monotonic() - start < limit:
        try:
            c = c or Client(addr)
            r, text = power(c)
        except OSError as e:                    # ein Rueckfall kostet die Verbindung
            if c:
                c.close()
            c, r, text = None, None, f"keine Verbindung: {e or type(e).__name__}"
        if text != before:
            print(f"{time.monotonic() - start:6.1f} s  {text}", flush=True)
            before = text
        if r and r[0] in (0, 2) and (r[2] == r[4] or r[1]):
            c.close()
            return r[1] == 0 and r[2] == qdbm and r[6] << 16 | r[7] == number
        time.sleep(1.0)
    return False


def load(addr, seconds, pause, clients):
    lock = threading.Lock()
    ms, errors, restarts = [], [], []
    end = time.monotonic() + seconds

    def run(k):
        c, last = None, -1
        while time.monotonic() < end:
            t = time.monotonic()
            try:
                c = c or Client(addr)
                r = c.regs(0, 32)
                up = r[2] << 16 | r[3]
                with lock:
                    ms.append((time.monotonic() - t) * 1000)
                    if up < last:
                        restarts.append(f"Laufzeit {last} -> {up} s")
                last = up
            except (OSError, ValueError, ModbusError) as e:
                with lock:
                    errors.append(f"{time.strftime('%H:%M:%S')} Gegenstelle {k + 1}: {e or type(e).__name__}")
                if c:
                    c.close()
                c = None
                time.sleep(0.5)
            time.sleep(max(0.0, t + pause - time.monotonic()))
        if c:
            c.close()

    threads = [threading.Thread(target=run, args=(k,)) for k in range(clients)]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    ms.sort()
    if ms:
        print(f"{len(ms)} Anfragen in {seconds:.0f} s, Antwort im Mittel {sum(ms) / len(ms):.1f} ms, 99 % unter {ms[int(len(ms) * 0.99)]:.1f} ms, hoechstens {ms[-1]:.1f} ms")
    print(f"{len(errors)} Fehler, {len(restarts)} Neustarts")
    for e in (errors + restarts)[:20]:
        print("  " + e)
    return len(errors) + len(restarts) + (not ms)


def ended(s, limit):
    """Sekunden, bis die Gegenseite trennt, sonst None"""
    t = time.monotonic()
    s.settimeout(limit)
    try:
        while s.recv(256):
            pass
    except socket.timeout:
        return None
    except OSError:
        pass
    return time.monotonic() - t


def refused(addr):
    """True, wenn das Board eine neue Verbindung abweist"""
    try:
        c = Client(addr)
    except OSError:
        return True
    try:
        c.regs(0, 1)
        return False
    except OSError:
        return True
    finally:
        c.close()


def links(addr):
    bad = 0

    def report(name, good, note=""):
        nonlocal bad
        bad += not good
        print(f"{'ok' if good else 'FEHLER':8}{name}{': ' + note if note else ''}", flush=True)

    def one(name):
        try:
            c = Client(addr)
            c.regs(0, 32)
            c.close()
            report(name, True)
        except (OSError, ValueError) as e:
            report(name, False, str(e))
        time.sleep(0.3)

    one("Grundzustand")
    for _ in range(5):
        c = Client(addr)
        c.s.sendall(b"\0\1\0")                  # halbe Anfrage, dann RST
        time.sleep(0.1)
        c.reset()
        time.sleep(0.2)
    one("nach fuenf Abbruechen mit RST")

    for _ in range(5):
        c = Client(addr)
        c.regs(0, 32)
        c.s.shutdown(socket.SHUT_WR)
        t = ended(c.s, 3.0)
        c.close()
        if t is None:
            break
    report("fuenfmal sauber geschlossen (FIN)", t is not None)
    one("danach")

    c = Client(addr)
    c.s.sendall(bytes((0, 1, 0, 9, 0, 6, 1, 3, 0, 0, 0, 1)))
    t = ended(c.s, 3.0)
    c.close()
    report("ungueltiger Kopf trennt", t is not None)

    a = Client(addr)
    a.regs(0, 1)
    time.sleep(0.5)
    b = Client(addr)
    b.regs(0, 1)
    quiet = time.monotonic()
    report("dritte Gegenstelle bei zwei aktiven abgewiesen", refused(addr))
    try:
        b.regs(0, 1)
        report("die beiden anderen bleiben", a.regs(0, 1) == (1,))
    except (OSError, ValueError) as e:
        report("die beiden anderen bleiben", False, str(e))
    quiet = time.monotonic()
    while time.monotonic() < quiet + EVICT_S + 1.0:                   # a schweigt, b fragt weiter
        b.regs(0, 1)
        time.sleep(1.0)
    d = None
    try:
        d = Client(addr)
        d.regs(0, 1)
        report("dritte Gegenstelle nach 10 s Stille angenommen", True)
    except OSError as e:
        report("dritte Gegenstelle nach 10 s Stille angenommen", False, str(e))
    report("verdraengt wurde die stille", ended(a.s, 2.0) is not None)
    try:
        report("die fragende bleibt", b.regs(0, 1) == (1,))
    except (OSError, ValueError) as e:
        report("die fragende bleibt", False, str(e))
    for x in (a, d):
        if x:
            x.close()

    b.s.sendall(b"\0\1\0\0\0")
    t = ended(b.s, PARTIAL_S + 4.0)
    report("halbe Anfrage trennt nach etwa 5 s", t is not None and PARTIAL_S - 1.0 < t < PARTIAL_S + 2.0, "nie" if t is None else f"{t:.1f} s")
    b.close()
    one("am Ende")
    return bad


def main():
    p = argparse.ArgumentParser(description="Prueft den Modbus-TCP-Server des Boards", epilog="Einzelheiten stehen am Anfang der Datei.")
    p.add_argument("adresse")
    p.add_argument("--port", type=int, default=502)
    sub = p.add_subparsers(dest="was", required=True)
    for name in ("lesen", "regeln", "verbindung"):
        sub.add_parser(name)
    q = sub.add_parser("led")
    q.add_argument("welche", choices=("gelb", "rgb"))
    q.add_argument("zustand", choices=("ein", "aus"))
    q = sub.add_parser("farbe")
    q.add_argument("rgb", type=int, nargs=3, metavar="0-255")
    q = sub.add_parser("leistung")
    q.add_argument("anforderung", type=int, nargs="*", metavar="Nummer Viertel-dBm")
    q = sub.add_parser("last")
    q.add_argument("--sekunden", type=float, default=60)
    q.add_argument("--pause", type=float, default=1.0)
    q.add_argument("--gegenstellen", type=int, default=2)
    a = p.parse_args()
    addr = (a.adresse, a.port)
    try:
        if a.was == "last":
            return 1 if load(addr, a.sekunden, a.pause, a.gegenstellen) else 0
        if a.was == "verbindung":
            return 1 if links(addr) else 0
        c = Client(addr)
        try:
            if a.was == "regeln":
                return 1 if rules(c) else 0
            if a.was == "leistung":
                if not a.anforderung:
                    print(power(c)[1])
                    return 0
                if len(a.anforderung) != 2 or not 0 <= a.anforderung[0] < 1 << 32 or not -0x8000 <= a.anforderung[1] < 0x8000:
                    p.error("Nummer und Viertel-dBm angeben, zum Beispiel: leistung 17 40")
                return 0 if set_power(addr, c, *a.anforderung) else 1
            if a.was == "led":
                k, on = int(a.welche == "rgb"), a.zustand == "ein"
                c.coil(k, on)
                if c.coils()[k] != on:
                    raise ValueError("zurueckgelesener Zustand weicht ab")
            elif a.was == "farbe":
                if not all(0 <= v <= 0xFFFF for v in a.rgb):
                    p.error("Werte 0 bis 255")
                c.color(a.rgb)
                if list(c.regs(100, 3)) != a.rgb:
                    raise ValueError("zurueckgelesene Farbe weicht ab")
            show(c)
        finally:
            c.close()
    except (OSError, ValueError, ModbusError) as e:
        print(f"FEHLER  {e or type(e).__name__}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
