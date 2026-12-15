#!/bin/sh
# Post-Link-Pruefung fuer phase2.elf (Aufruf aus CMake, POST_BUILD).
# Bricht den Build ab, wenn Ein-/Ausgabe- oder Heap-Symbole der Libc im Abbild stehen.
#
# Aufruf: check_phase2_symbols.sh <nm-Werkzeug> <elf>
# Ohne Argument 1 wird "nm" verwendet.
set -eu

NM="${1:-nm}"
ELF="${2:?Aufruf: check_phase2_symbols.sh <nm> <elf>}"

FORBID='^(printf|_printf_r|_vfprintf_r|vprintf|malloc|_malloc_r|free|_free_r|_write|_write_r|_read|_close|_fstat|_isatty|_lseek|_sbrk|_sbrk_r)$'

TMP="$(mktemp)"
trap 'rm -f "$TMP"' EXIT

if ! "$NM" "$ELF" > "$TMP"; then
    echo "check_phase2_symbols: nm fehlgeschlagen fuer $ELF" >&2
    exit 1
fi

HITS="$(awk '{print $NF}' "$TMP" | grep -E "$FORBID" || true)"
if [ -n "$HITS" ]; then
    echo "check_phase2_symbols: VERBOTENE SYMBOLE in $ELF:" >&2
    echo "$HITS" >&2
    exit 1
fi

echo "check_phase2_symbols: keine verbotenen Libc-Symbole in $ELF"
