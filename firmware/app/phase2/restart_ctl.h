/*
 * restart_ctl.h - Neustart auf Anforderung (Konsole, MQTT, Modbus): Annahme und Startgrund, C99, ohne Hardware.
 *
 * Regeln (docs/modbus.md, docs/mqtt-homeassistant.md):
 *   - Aus der Ferne nur mit eingeschaltetem Schalter (CFG_OPT_RESTART) und fruehestens RS_LOCK_S nach dem Start.
 *   - Modbus: Zufallscode lesen und zurueckschreiben. Er gilt je Startvorgang und fuer alle Gegenstellen gleich. Ein
 *     Fehlversuch erneuert ihn nicht, sonst koennte eine Gegenstelle die andere aussperren. Der Code ist kein Kennwort:
 *     Er verhindert nur, dass ein verirrter oder wiederholter Schreibbefehl neu startet.
 *   - Die erste gueltige Anforderung gewinnt und verbraucht den Code. Abgelehnte werden gezaehlt.
 */
#ifndef RESTART_CTL_H
#define RESTART_CTL_H

#include <stdint.h>

#define RS_LOCK_S 60u                         /* so lange nach dem Start wird aus der Ferne nichts angenommen */
#define RS_POWER_MS 10000u                    /* so lange nach dem Einschalten gilt ein Reset ueber die Leitung noch als Einschalten */
#define RS_MARK   0x52535400u                 /* Kennung im Backup-Register, unterstes Byte: restart_src_t */

typedef enum { RS_NONE = 0, RS_CONSOLE, RS_MQTT, RS_MODBUS, RS_POWER } restart_src_t;       /* RS_POWER nur als Kennung */
typedef enum { RS_OK = 0, RS_BAD, RS_LOCKED } restart_rc_t;

typedef struct {
    uint8_t  on;                              /* Schalter der Konfiguration */
    uint8_t  src;                             /* restart_src_t der angenommenen Anforderung, sonst RS_NONE */
    uint16_t code;                            /* 1 bis 65535, 0 = noch keiner */
    uint32_t rejected;
} restart_ctl_t;

uint32_t     restart_code(const restart_ctl_t *r);                                  /* fuer Register 110: 0 = kein gueltiger Code */
restart_rc_t restart_modbus(restart_ctl_t *r, uint32_t uptime_s, uint32_t code);
restart_rc_t restart_mqtt(restart_ctl_t *r, uint32_t uptime_s, const uint8_t *data, uint32_t len);     /* Inhalt genau "RESET" */
void         restart_local(restart_ctl_t *r);                                       /* Konsole: immer erlaubt */

const char  *restart_src_name(uint32_t src);
/* Startgrund als Text. flags wie RCC_CSR (Bit 25 bis 31), marker aus dem Backup-Register. Die Kennung zaehlt nur nach einem
 * reinen Software-Reset, nie nach Einschalten, Unterspannung oder Watchdog. */
const char  *restart_cause(uint32_t flags, uint32_t marker);
/* 1 = eingeschaltet. Auch, wenn der Programmieradapter kurz nach dem Einschalten noch einen Reset ausgeloest hat: Der erste
 * Anlauf hinterlaesst dafuer RS_MARK | RS_POWER und loescht das nach RS_POWER_MS. */
int          restart_power_on(uint32_t flags, uint32_t marker);

#endif
