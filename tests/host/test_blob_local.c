/*
 * test_blob_local.c - Chip-Firmware und NVRAM aus einer LOKALEN Datei, ohne Herstellerdatei (ADR-08 E3, E4).
 *
 * Aufruf: test_blob_local <bereich.bin> override|default
 * Die Datei entsteht in tests/host/test_blob_local.sh aus ERFUNDENEN Daten (kein Herstellerinhalt) mit
 * tools/blob_area.py. "override": sys_blob.c wurde mit SYS_BLOB_REF_HEADER gebaut, die Pruefung muss bestehen.
 * "default": eingebaute Herstellerwerte, die erfundenen Daten muessen abgelehnt werden (Laenge).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sys_blob.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

int main(int argc, char **argv)
{
    static uint8_t area[SYS_BLOB_SIZE];
    const uint8_t *fw = 0, *nv = 0;
    uint32_t fl = 0, nl = 0;
    FILE *f;
    size_t n;

    if (argc != 3) { printf("Aufruf: %s bereich.bin override|default\n", argv[0]); return 2; }
    f = fopen(argv[1], "rb");
    if (!f) { printf("Datei fehlt\n"); return 2; }
    n = fread(area, 1, sizeof area, f);
    fclose(f);
    CHECK(n == SYS_BLOB_SIZE);

    if (strcmp(argv[2], "override") == 0) {
        CHECK(sys_blob_check(area, SYS_BLOB_SIZE, &fw, &fl, &nv, &nl) == SYS_BLOB_OK);
        CHECK(fl == SYS_BLOB_FW_LEN && nl == SYS_BLOB_NV_LEN);
        CHECK(fw == area + 16);
        /* ein Bit in der Firmware: Pruefsumme muss abweisen */
        area[16 + 100] ^= 1u;
        CHECK(sys_blob_check(area, SYS_BLOB_SIZE, &fw, &fl, &nv, &nl) == SYS_BLOB_HASH_FW);
        area[16 + 100] ^= 1u;
        /* ein Bit im NVRAM */
        area[16 + ((fl + 3u) & ~3u) + 3] ^= 1u;
        CHECK(sys_blob_check(area, SYS_BLOB_SIZE, &fw, &fl, &nv, &nl) == SYS_BLOB_HASH_NVRAM);
        area[16 + ((fl + 3u) & ~3u) + 3] ^= 1u;
        CHECK(sys_blob_check(area, SYS_BLOB_SIZE, &fw, &fl, &nv, &nl) == SYS_BLOB_OK);
        /* leerer Bereich (alles 0xFF) */
        memset(area, 0xFF, 16);
        CHECK(sys_blob_check(area, SYS_BLOB_SIZE, &fw, &fl, &nv, &nl) == SYS_BLOB_EMPTY);
    } else {
        CHECK(SYS_BLOB_FW_LEN == 213732u && SYS_BLOB_NV_LEN == 1066u);
        CHECK(sys_blob_check(area, SYS_BLOB_SIZE, &fw, &fl, &nv, &nl) == SYS_BLOB_LENGTH);
    }
    printf("%s: %d Fehler\n", argv[2], g_fail);
    return g_fail ? 1 : 0;
}
