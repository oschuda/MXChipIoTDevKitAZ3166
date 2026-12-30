#!/usr/bin/env python3
"""Flash- und RAM-Aufteilung von phase2.elf aus den Quellen pruefen. Kein Board.

    python3 test_layout.py <Repo> [phase2.bin ...]

Sektoren des STM32F412RG (1 MiB, RM0402): 0-3 zu 16 KiB, 4 zu 64 KiB, 5-11 zu 128 KiB.
"""
import pathlib
import re
import sys

KIB = 1024
SECTORS = []
_a = 0x08000000
for _n in [16] * 4 + [64] + [128] * 7:
    SECTORS.append((_a, _a + _n * KIB))
    _a += _n * KIB
# LSI-Grenzen laut Datenblatt STM32F412 [PLAUSIBEL]: hoechstens 47 kHz. Dann laeuft der Watchdog am schnellsten ab.
LSI_MAX_HZ = 47000

fails = 0


def check(ok, text):
    global fails
    if not ok:
        fails += 1
        print("FAIL", text)


def num(pattern, text):
    m = re.search(pattern, text)
    if not m:
        sys.exit("ABBRUCH: nicht gefunden: " + pattern)
    return int(m.group(1), 0)


def sectors_of(start, end):
    return [i for i, (a, b) in enumerate(SECTORS) if start < b and end > a]


def main():
    root = pathlib.Path(sys.argv[1])
    rd = lambda p: (root / p).read_text(encoding="utf-8")
    ld = rd("firmware/platform/stm32f412rg/linker/STM32F412RGHx_FLASH.ld")
    blob = rd("firmware/sys/sys_blob.h")
    flh = rd("firmware/sys/sys_flash.h")
    drv = rd("firmware/platform/stm32f412rg/sys_flash_stm32.c")
    wdg = rd("firmware/platform/stm32f412rg/reset_watchdog.cpp")
    main_c = rd("firmware/app/phase2/phase2_main.cpp")

    check(SECTORS[-1][1] == 0x08100000, "Sektortabelle ergibt 1 MiB")
    flash_len = num(r"FLASH \(rx\)\s*:\s*ORIGIN = 0x08000000, LENGTH = (\d+)K", ld) * KIB
    check(flash_len == 1024 * KIB, "Linker: 1 MiB Flash")
    limit = num(r"ASSERT\(LOADADDR\(\.data\) \+ SIZEOF\(\.data\) <= (0x[0-9A-Fa-f]+)", ld)
    base = num(r"#define SYS_BLOB_BASE\s+(0x[0-9A-Fa-f]+)u", blob)
    size = num(r"#define SYS_BLOB_SIZE\s+(0x[0-9A-Fa-f]+)u", blob)
    fw = num(r"#define SYS_BLOB_FW_LEN\s+(\d+)u", blob)
    nv = num(r"#define SYS_BLOB_NV_LEN\s+(\d+)u", blob)
    fw2 = num(r"#define SYS_BLOB_FW2_LEN\s+(\d+)u", blob)
    fbase = num(r"#define SYS_BLOB_FACT_BASE\s+(0x[0-9A-Fa-f]+)u", blob)
    fsize = num(r"#define SYS_BLOB_FACT_SIZE\s+(0x[0-9A-Fa-f]+)u", blob)
    first = num(r"#define SYS_FLASH_SECTOR0\s+(\d+)u", flh)
    copy = num(r"#define SYS_FLASH_COPY_SIZE\s+(0x[0-9A-Fa-f]+)u", flh)
    bases = [int(x, 16) for x in re.search(r"k_base\[2\] = \{ (0x\w+)u, (0x\w+)u \}", drv).groups()]

    check(limit == base, "Linkergrenze gleich Beginn des Bereichs fuer die Chipfirmware")
    check(any(a == base for a, _ in SECTORS), "Chipfirmware beginnt an einer Sektorgrenze")
    check(any(b == base + size for _, b in SECTORS), "Bereich endet an einer Sektorgrenze")
    check(sectors_of(base, base + size) == [6, 7], "Bereich sind genau die Sektoren 6 und 7")
    used = 16 + (fw + 3) // 4 * 4 + (nv + 3) // 4 * 4
    check(16 + (fw2 + 3) // 4 * 4 + (nv + 3) // 4 * 4 <= size, "zweite Firmware passt samt NVRAM in den Bereich")
    check(sectors_of(fbase, fbase + fsize) == [5, 6, 7, 8, 9], "Suche nach Kalibrierdaten laesst Abbild und Konfiguration aus")
    check(used <= size, "Kopf, Firmware und NVRAM passen in den Bereich")
    check(used > 128 * KIB, "Firmware braucht beide Sektoren")
    for i, a in enumerate(bases):
        check(SECTORS[first + i] == (a, a + copy), "Kopie %d ist genau Sektor %d" % (i, first + i))
    cfg = sectors_of(bases[0], bases[1] + copy)
    check(cfg == [10, 11], "Konfiguration sind genau die Sektoren 10 und 11")
    check(not set(cfg) & set(sectors_of(base, base + size)), "Konfiguration und Chipfirmware getrennt")
    check(not set(cfg) & set(sectors_of(0x08000000, limit)), "Konfiguration und Abbild getrennt")
    check(not set(sectors_of(base, base + size)) & set(sectors_of(0x08000000, limit)), "Abbild und Chipfirmware getrennt")

    timeout = num(r"#define SYS_WDG_TIMEOUT_MS\s+(\d+)u", flh)
    gap = num(r"#define SYS_FLASH_GAP_MS\s+(\d+)u", flh)
    check(num(r"watchdog_start\((\d+)u\)", main_c) == timeout, "Watchdog-Frist wie in phase2_main.cpp")
    div = {3: 32}[num(r"kIwdgPrescalerReg = (\d+)u", wdg)]
    shortest_ms = timeout * div * 1000 / LSI_MAX_HZ
    check(gap < shortest_ms, "erlaubte Luecke %d ms unter der kuerzesten Frist %.0f ms" % (gap, shortest_ms))

    for p in sys.argv[2:]:
        n = pathlib.Path(p).stat().st_size
        end = 0x08000000 + n
        check(end <= limit, "%s passt unter die Grenze" % p)
        print("Abbild %d Byte: Ende 0x%08X, Sektoren %s, frei bis 0x%08X: %d Byte"
              % (n, end, sectors_of(0x08000000, end), limit, limit - end))

    free = [i for i in range(12) if i not in set(sectors_of(0x08000000, limit)) | {6, 7, 10, 11}]
    print("Chipfirmware 0x%08X bis 0x%08X (%d von %d Byte), Konfiguration 0x%08X und 0x%08X, ungenutzte Sektoren %s"
          % (base, base + used, used, size, bases[0], bases[1], free))
    print("test_layout: %d Fehler" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
