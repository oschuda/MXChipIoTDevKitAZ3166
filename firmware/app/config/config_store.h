/*
 * config_store.h - Datensatz dauerhaft ablegen: zwei Kopien (ADR-07, Sektoren 10 und 11), C99.
 *
 * Der Flashzugriff kommt ueber cfg_flash_t herein. Einen Zugriff fuer das Board gibt es noch nicht: Loeschen eines
 * 128-KB-Sektors dauert laenger als die Watchdog-Frist erlaubt sein koennte (docs/phase2-vorbereitung.md, 2.62, G-F).
 * Faellt beim Speichern der Strom aus, gilt danach der alte oder der neue Stand, nie ein halber.
 */
#ifndef CONFIG_STORE_H
#define CONFIG_STORE_H

#include "edge_config.h"

/* 0 = ok. copy ist 0 oder 1. write bekommt off und len in ganzen Worten zu 4 Byte, nur auf geloeschtem Platz. */
typedef struct {
    void *ctx;
    int (*read)(void *ctx, uint32_t copy, uint32_t off, uint8_t *buf, uint32_t len);
    int (*erase)(void *ctx, uint32_t copy);
    int (*write)(void *ctx, uint32_t copy, uint32_t off, const uint8_t *buf, uint32_t len);
} cfg_flash_t;

/* Neueste gueltige Kopie. CFG_OK, oder CFG_E_RECORD: keine gueltige da, c ist genullt. */
cfg_err_t cfg_load(const cfg_flash_t *f, edge_config_t *c);

/* Schreibt in die andere Kopie, liest zurueck und loescht erst dann die alte, damit keine alten Kennwoerter bleiben.
 * CFG_OK, der Mangel aus cfg_check(), oder CFG_E_RECORD bei einem Flashfehler. */
cfg_err_t cfg_save(const cfg_flash_t *f, const edge_config_t *c);

/* Loescht beide Kopien. 0 = beide sicher leer. */
int cfg_erase(const cfg_flash_t *f);

#endif
