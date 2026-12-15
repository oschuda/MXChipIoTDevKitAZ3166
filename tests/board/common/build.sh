#!/bin/sh
# Baut ein RAM-Testprogramm. Kein Board-Zugriff.
#   sh build.sh <Quelldatei.c> <Zielordner> [Linkerskript]
set -eu
H=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
C=$1
O=$2
L=${3:-$H/ram.ld}
N=$(basename "$C" .c)
arm-none-eabi-gcc -std=gnu11 -O2 -mcpu=cortex-m4 -mthumb -mfloat-abi=soft -ffreestanding -fno-builtin \
    -fno-tree-loop-distribute-patterns -Wall -Wextra -Werror -Wno-unused-function -nostdlib -Wl,--build-id=none -T "$L" "$C" -lgcc -o "$O/$N.elf"
arm-none-eabi-objcopy -O binary "$O/$N.elf" "$O/$N.bin"
arm-none-eabi-size "$O/$N.elf"
arm-none-eabi-readelf -lS "$O/$N.elf" | grep -E "LOAD|image|bss|Entry" || true
# Flash-Register (0x40023Cxx) und Flash-Adressen (0x08xxxxxx) duerfen nicht vorkommen
if arm-none-eabi-objdump -s -j .image "$O/$N.elf" | grep -qi "003c0240"; then echo "FEHLER: Flash-Register im Abbild"; exit 1; fi
arm-none-eabi-objdump -d "$O/$N.elf" | grep -iE "0x40023c|0x0800[0-9a-f]{4}\b" && { echo "FEHLER: Flash-Adresse"; exit 1; }
echo "keine Flash-Adresse und kein Flash-Register im Abbild"
python3 - "$O/$N.bin" <<'PY'
import struct, sys
b = open(sys.argv[1], "rb").read()
w = struct.unpack("<%dI" % (len(b) // 4), b)
print("Abbildsumme 0x%08X, %d Byte, Einsprung 0x%08X" % (sum(w) & 0xFFFFFFFF, len(b), w[1] & ~1))
PY
sha256sum "$O/$N.bin"
