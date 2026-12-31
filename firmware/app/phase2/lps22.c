/* lps22.c - siehe lps22.h */
#include <string.h>
#include "lps22.h"

#define WHO_AM_I  0x0Fu
#define CTRL_REG1 0x10u
#define STATUS    0x27u                 /* danach PRESS_OUT_XL, L, H */
#define P_DA      0x01u

void lps22_init(lps22_t *s, const lps22_io_t *io)
{
    memset(s, 0, sizeof *s);
    s->io = *io;
}

static int setup(lps22_t *s)
{
    uint8_t id = 0u;

    if (s->io.read(s->io.ctx, WHO_AM_I, &id, 1u) != 0 || id != 0xB1u) {
        return -1;
    }
    /* 10 Messungen je Sekunde, Tiefpass, Werte erst nach dem Lesen aller drei Byte erneuern. Weiterzaehlen der Adresse ist ab Werk an. */
    return s->io.write(s->io.ctx, CTRL_REG1, 0x2Au);
}

void lps22_step(lps22_t *s)
{
    uint8_t  b[4] = { 0u, 0u, 0u, 0u };
    uint32_t raw;

    s->ok = 0u;
    if (!s->ready) {
        if (setup(s) != 0) {
            s->errors++;
            return;
        }
        s->ready = 1u;                  /* der erste Wert liegt im naechsten Rahmen vor */
        return;
    }
    if (s->io.read(s->io.ctx, STATUS, b, 4u) != 0) {
        s->errors++;
        s->ready = 0u;
        return;
    }
    raw = (uint32_t)b[1] | (uint32_t)b[2] << 8 | (uint32_t)b[3] << 16;
    /* Messbereich 260 bis 1260 hPa bei 4096 je hPa. Kein neuer Wert nach 3 s: Der Sensor hat sich zurueckgesetzt */
    if ((b[0] & P_DA) == 0u || raw < 260u * 4096u || raw > 1260u * 4096u) {
        s->errors++;
        s->ready = 0u;
        return;
    }
    s->tenth_hpa = (uint16_t)((raw * 10u + 2048u) / 4096u);
    s->ok = 1u;
}
