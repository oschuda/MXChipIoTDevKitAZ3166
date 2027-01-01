/*
 * edge_version.h - Versionsnummer der Firmware (Semantic Versioning: MAJOR.MINOR.PATCH).
 *
 * Die Nummer steht nur hier. Sie wird bewusst von Hand erhoeht (siehe docs/versionierung.md und CHANGELOG.md),
 * nie aus Datum oder Commit gebildet. So bleibt ein Abbild bei gleichem Quelltext bytegleich.
 *
 *   MAJOR  Aenderung, die alte Konfigurationssaetze oder Bedienung unbrauchbar macht
 *   MINOR  neue Funktion, alte Saetze und Bedienung bleiben gueltig
 *   PATCH  Fehlerkorrektur ohne neue Funktion
 *
 * EDGE_VERSION_TAG steht als Text im Abbild (Befehl "version"). MXFlash liest ihn aus phase2.bin und vom Board.
 */
#ifndef EDGE_VERSION_H
#define EDGE_VERSION_H

#define EDGE_VERSION_MAJOR 0
#define EDGE_VERSION_MINOR 14
#define EDGE_VERSION_PATCH 0
#if EDGE_BLOB_EXT_TEST
#define EDGE_VERSION_STRING "0.14.0-exttest"  /* Pruefstand, nicht zur Weitergabe */
#else
#define EDGE_VERSION_STRING "0.14.0"
#endif
#define EDGE_VERSION_TAG "EDGENODE-FW/" EDGE_VERSION_STRING

/* Ausgabe von "version", eine Angabe je Zeile. Neue Funktionen werden hinten angefuegt. */
#define EDGE_FEATURES "gassensor multigas mac modbus led fernneustart fernleistung sensoren ipv6 statusled"

#endif
