/*
 * modbus_pdu.h - Modbus-Server ohne Transport: Anfrage (PDU) -> Antwort (PDU), C99, ohne lwIP und Hardware.
 * Registertabelle und Pruefkette: docs/modbus.md. Transport: firmware/net/modbus_tcp.h.
 */
#ifndef MODBUS_PDU_H
#define MODBUS_PDU_H

#include <stdint.h>
#include "led_ctl.h"
#include "restart_ctl.h"
#include "txp_ctl.h"

#define MB_TABLE      1u                      /* Fassung der Registertabelle, Register 0 */
#define MB_REGS       32u                     /* Register 0 bis 31, nur lesen (03, 04) */
#define MB_COLOR      100u                    /* Register 100 bis 102: Farbe (03, 06, 16) */
#define MB_RESTART    110u                    /* 110 Code lesen (03), 111 Code schreiben (06, liest 0). Nur mit CFG_OPT_RESTART */
#define MB_TXP        120u                    /* 120 bis 129 Sendeleistung lesen (03). Nur mit CFG_OPT_TXP_MODBUS */
#define MB_TXP_REGS   10u
#define MB_TXP_SET    130u                    /* 130, 131 Nummer der Anforderung, 132 Zielwert: nur zusammen mit 16, nicht lesbar */
#define MB_COILS      2u                      /* 0 Benutzer-LED, 1 RGB-LED (01, 05, 15) */
#define MB_PDU_MAX    253u

/* Gueltig-Bits, Register 1. Massgeblich dafuer, ob ein Messwert gilt. */
#define MB_V_CLIMATE  0x01u
#define MB_V_ACC      0x02u
#define MB_V_MAG      0x04u
#define MB_V_SGP30    0x08u
#define MB_V_MGAS     0x10u
#define MB_V_PRESS    0x20u
#define MB_V_GYRO     0x40u
#define MB_V_RSSI     0x80u

typedef struct {
    uint16_t valid;                           /* MB_V_* */
    int16_t  temp_tenth_c;
    uint16_t hum_tenth_pct;
    int16_t  acc_mg[3];
    int32_t  mag_mG[3];
    uint16_t eco2_ppm, tvoc_ppb;
    uint16_t gas[4];                          /* NO2, Ethanol, VOC, CO (Rohwerte) */
    uint16_t press_tenth_hpa;
    int16_t  gyr_tenth_dps[3];
    int16_t  rssi_dbm;                        /* Empfangspegel des Routers am Board */
    uint16_t keys[2];                         /* Tastendruecke A und B seit dem Start, laeuft ueber */
    uint32_t uptime_s;
    uint16_t age_s;                           /* seit der letzten Messung, 0xFFFF = noch keine */
} mb_values_t;

/* Beantwortet eine Anfrage (n >= 1 Byte ab dem Funktionscode). Schreibt nur in led, und nur, wenn die ganze Anfrage gilt.
 * Eine Neustart-Anforderung geht an restart, eine neue Sendeleistung an txp. NULL oder ausgeschaltet: Die Register gibt es nicht.
 * Liefert die Laenge der Antwort in out (2 bis MB_PDU_MAX). Ausnahmen haben zwei Byte und das hoechste Bit gesetzt. */
uint32_t modbus_pdu(const mb_values_t *v, led_ctl_t *led, restart_ctl_t *restart, txp_ctl_t *txp, const uint8_t *in, uint32_t n, uint8_t out[MB_PDU_MAX]);

#endif
