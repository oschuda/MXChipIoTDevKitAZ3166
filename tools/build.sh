#!/usr/bin/env bash
# Build-Skript für die HomeSphere.EdgeNode-Firmware (STM32F412RG, MXChip AZ3166).
#
# Ablauf:
#   1. Freien RAM und Speicherplatz prüfen (Schwellen unten), bei Unterschreitung Abbruch.
#   2. CMake konfigurieren mit der Toolchain-Datei cmake/arm-none-eabi.cmake.
#   3. Build mit fester Parallelität -j2 (Schutz der laufenden Python-Anwendungen).
#   4. Speicherbelegung ausgeben (arm-none-eabi-size) und die .map-Datei sichern.
#
# Aufruf:  tools/build.sh [release|debug|iwdg-test]
#   iwdg-test: wie release, mit Watchdog und Fütterungsstopp nach 5 s (nur für den IWDG-Test).
#
# Hinweis: Dieses Skript verändert keine Systemdateien und installiert nichts.

set -euo pipefail

BUILD_TYPE="${1:-release}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FW_DIR="${ROOT}/firmware"
BUILD_DIR="${ROOT}/build/${BUILD_TYPE}"
TOOLCHAIN_FILE="${ROOT}/cmake/arm-none-eabi.cmake"

# Schwellen (Richtwerte, siehe docs/speicherbudget.md)
MIN_AVAIL_RAM_KB=$((300 * 1024))        # 300 MB verfügbarer RAM
MIN_FREE_DISK_KB=$((1536 * 1024))       # 1,5 GB freier Speicher auf /
JOBS=2                                  # Parallelität fest auf -j2

fail() { echo "FEHLER: $*" >&2; exit 1; }

# 1. Ressourcenprüfung
avail_ram_kb=$(awk '/^MemAvailable:/ {print $2}' /proc/meminfo)
[ -n "${avail_ram_kb}" ] || fail "MemAvailable nicht lesbar"
if [ "${avail_ram_kb}" -lt "${MIN_AVAIL_RAM_KB}" ]; then
    fail "Zu wenig verfügbarer RAM: ${avail_ram_kb} kB (Minimum ${MIN_AVAIL_RAM_KB} kB). Bestehende Anwendungen nicht gefährden."
fi

free_disk_kb=$(df -Pk / | awk 'NR==2 {print $4}')
if [ "${free_disk_kb}" -lt "${MIN_FREE_DISK_KB}" ]; then
    fail "Zu wenig freier Speicher auf /: ${free_disk_kb} kB (Minimum ${MIN_FREE_DISK_KB} kB)."
fi
echo "Ressourcen ok: RAM verfügbar ${avail_ram_kb} kB, frei auf / ${free_disk_kb} kB"

# 2. Vorbedingungen
command -v arm-none-eabi-gcc >/dev/null || fail "arm-none-eabi-gcc fehlt (Toolchain noch nicht installiert)"
command -v cmake >/dev/null || fail "cmake fehlt"
command -v ninja >/dev/null || fail "ninja fehlt"
[ -f "${FW_DIR}/CMakeLists.txt" ] || fail "${FW_DIR}/CMakeLists.txt fehlt (Firmware-Grundgerüst ist Phase 1, AP 2)"
case "${BUILD_TYPE}" in
    release|debug|iwdg-test) ;;
    *) fail "Unbekannter Build-Typ '${BUILD_TYPE}' (erlaubt: release, debug, iwdg-test)" ;;
esac

# 3. Konfigurieren und bauen
CMAKE_BUILD_TYPE=Release
[ "${BUILD_TYPE}" = "debug" ] && CMAKE_BUILD_TYPE=Debug
# Watchdog-Optionen immer explizit setzen, damit kein alter Cache-Wert wirkt
IWDG_ENABLE=OFF
IWDG_HANG_MS=0
if [ "${BUILD_TYPE}" = "iwdg-test" ]; then
    IWDG_ENABLE=ON
    IWDG_HANG_MS=5000
fi

cmake -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="${TOOLCHAIN_FILE}" \
    -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE}" \
    -DEDGE_IWDG_ENABLE="${IWDG_ENABLE}" \
    -DEDGE_IWDG_TEST_HANG_MS="${IWDG_HANG_MS}" \
    -S "${FW_DIR}" -B "${BUILD_DIR}"

cmake --build "${BUILD_DIR}" -- -j"${JOBS}"

# 4. Speicherbelegung
ELF=$(find "${BUILD_DIR}" -maxdepth 1 -name '*.elf' | head -n 1)
[ -n "${ELF}" ] || fail "Keine .elf-Datei im Build-Verzeichnis gefunden"

echo
echo "=== Speicherbelegung (arm-none-eabi-size) ==="
arm-none-eabi-size -A "${ELF}"

# Auswertung gegen die Speicherkarte (Flash 1024 KB, RAM 128 KB laut Referenz-Linker, REF-012)
read -r text_b data_b bss_b _ <<<"$(arm-none-eabi-size -B "${ELF}" | awk 'NR==2 {print $1, $2, $3, $4}')"
flash_used=$((text_b + data_b))
ram_used=$((data_b + bss_b))
FLASH_TOTAL=$((1024 * 1024))
RAM_TOTAL=$((128 * 1024))
echo "Flash belegt: ${flash_used} B von ${FLASH_TOTAL} B"
echo "RAM statisch belegt (.data + .bss): ${ram_used} B von ${RAM_TOTAL} B (ohne Stack)"
if [ "${ram_used}" -gt $((RAM_TOTAL - 8192)) ]; then
    echo "WARNUNG: Statisches RAM plus 8 KB Stack-Reserve überschreitet 128 KB. Linker-ASSERT beachten."
fi

MAP=$(find "${BUILD_DIR}" -maxdepth 1 -name '*.map' | head -n 1)
if [ -n "${MAP}" ]; then
    cp "${MAP}" "${BUILD_DIR}/speicher-$(date +%Y%m%d-%H%M%S).map.txt"
    echo "Map-Datei gesichert: ${MAP}"
else
    echo "WARNUNG: Keine .map-Datei gefunden. Linker-Option -Map prüfen."
fi

echo "Build fertig: ${ELF}"
