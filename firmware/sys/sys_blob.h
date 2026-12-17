/*
 * sys_blob.h - Firmware und NVRAM des WLAN-Chips aus einem Flashbereich AUSSERHALB des Abbilds (Gate G-B, ADR-08 Regel 5).
 *
 * Die Dateien gehoeren nicht ins Repository und nicht ins Abbild. Sie liegen in einem eigenen Bereich (Sektoren 6 und 7,
 * 0x08040000, 256 KB), den ein spaeterer, freigegebener Schritt beschreibt. Aufbau: 16 Byte Kopf, dann Firmware, dann NVRAM
 * (je auf 4 Byte aufgefuellt):
 *   "WBLB" | fw_len (LE32) | nvram_len (LE32) | 0
 * Verwendet wird der Bereich nur, wenn Laengen UND SHA-256 mit den bekannten Dateien uebereinstimmen. Sonst bleibt das Netz aus.
 * Ob der Bereich auf dem Board gefuellt ist, ist ungemessen [UNBEKANNT].
 */
#ifndef SYS_BLOB_H
#define SYS_BLOB_H

#include <stdint.h>

#define SYS_BLOB_BASE   0x08040000u
#define SYS_BLOB_SIZE   0x40000u

/*
 * Soll-Werte der beiden Dateien. Standard: die bekannten Herstellerdateien (nur Laengen und Pruefsummen, nicht die Dateien).
 * Ein lokaler Build kann sie ersetzen, ohne eine Quelldatei zu aendern: -DSYS_BLOB_REF_HEADER="pfad/zur/datei.h" (CMake:
 * -DEDGE_BLOB_REF_HEADER=...). Die Datei definiert SYS_BLOB_REF_FW_LEN, SYS_BLOB_REF_NV_LEN, SYS_BLOB_REF_FW_HASH und
 * SYS_BLOB_REF_NV_HASH (je 32 Bytes als Liste von Konstanten). Sie entsteht mit tools/nvram_b.py (eigener NVRAM, Variante B)
 * und liegt ausserhalb des getrackten Baums oder wird bewusst eingecheckt. Siehe docs/compliance/wlan-entkopplung.md.
 */
#ifdef SYS_BLOB_REF_HEADER
#include SYS_BLOB_REF_HEADER
#define SYS_BLOB_FW_LEN SYS_BLOB_REF_FW_LEN
#define SYS_BLOB_NV_LEN SYS_BLOB_REF_NV_LEN
#else
#define SYS_BLOB_FW_LEN 213732u
#define SYS_BLOB_NV_LEN 1066u
#endif

typedef enum { SYS_BLOB_OK = 0, SYS_BLOB_EMPTY, SYS_BLOB_HEADER, SYS_BLOB_LENGTH, SYS_BLOB_HASH_FW, SYS_BLOB_HASH_NVRAM } sys_blob_err_t;

/* area zeigt auf den Bereich (memory-mapped), size auf seine Groesse. Bei OK zeigen fw und nvram in den Bereich. */
sys_blob_err_t sys_blob_check(const uint8_t *area, uint32_t size, const uint8_t **fw, uint32_t *fw_len,
                              const uint8_t **nvram, uint32_t *nvram_len);

/* Die Pruefsumme ueber 213 KB kann laenger dauern als die Watchdog-Frist (Dauer ungemessen): kick wird je 4 KB gerufen. */
void sys_blob_set_kick(void (*kick)(void));

/* Wie sys_blob_check, aber mit frei waehlbaren Soll-Werten (fuer Host-Tests mit erfundenen Daten) */
typedef struct { uint32_t fw_len, nv_len; const uint8_t *h_fw, *h_nv; } sys_blob_ref_t;
sys_blob_err_t sys_blob_check_ref(const uint8_t *area, uint32_t size, const sys_blob_ref_t *ref, const uint8_t **fw,
                                  uint32_t *fw_len, const uint8_t **nvram, uint32_t *nvram_len);

#endif
