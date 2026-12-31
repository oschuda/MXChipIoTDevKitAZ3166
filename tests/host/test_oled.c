/*
 * test_oled.c - Displaytreiber (drivers/oled) gegen ein Modell des SSD1306. Kein Board.
 * Das Modell kennt die Befehle aus dem Datenblatt (Rev 1.1, Tabelle 9-1) und lehnt alles andere ab.
 */
#include <stdio.h>
#include <string.h>

#include "oled.h"
#include "oled_port.h"

static int g_pass, g_fail;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("FAIL Zeile %d: %s\n", __LINE__, #c); } } while (0)

static uint8_t  m_ram[8][128], m_cmd, m_page, m_col, m_reg[256];
static uint32_t m_want, m_bad, m_started, m_waited, m_on, m_sent;
static uint8_t  m_dirty_on;                     /* eingeschaltet, ohne dass der Speicher geleert war */

void oled_port_start(void) { m_started++; CHECK(m_sent == 0u); }
void oled_port_delay_ms(uint32_t ms) { m_waited += ms; CHECK(m_started == 1u); }
void oled_port_command(uint8_t b)
{
    uint32_t i;

    m_sent++;
    if (m_want != 0u) { m_reg[m_cmd] = b; m_want--; return; }
    m_cmd = b;
    if (b <= 0x0Fu) m_col = (uint8_t)((m_col & 0x70u) | b);
    else if (b <= 0x17u) m_col = (uint8_t)((m_col & 0x0Fu) | (b & 7u) << 4);
    else if (b >= 0xB0u && b <= 0xB7u) m_page = b & 7u;
    else if (b == 0x20u || b == 0x81u || b == 0x8Du || b == 0xA8u || b == 0xD3u || b == 0xD5u || b == 0xD9u || b == 0xDAu || b == 0xDBu) m_want = 1u;
    else if (b == 0xAEu) m_on = 0u;
    else if (b == 0xAFu) {
        m_on = 1u;
        for (i = 0u; i < sizeof m_ram; i++) if (((uint8_t *)m_ram)[i] != 0u) m_dirty_on = 1u;
    } else if (b == 0x40u || b == 0xA0u || b == 0xA1u || b == 0xA4u || b == 0xA6u || b == 0xC0u || b == 0xC8u) m_reg[b] = 1u;
    else m_bad++;
}
void oled_port_data(const uint8_t *d, size_t n)
{
    CHECK(m_want == 0u && m_reg[0x20] == 2u);
    while (n-- != 0u) { m_ram[m_page][m_col] = *d++; m_col = (m_col + 1u) & 127u; }     /* zeilenweise: Umbruch in derselben Zeile */
}

static int row_is(uint32_t row, uint32_t from, uint32_t to, uint8_t v)
{
    for (; from < to; from++) if (m_ram[row][from] != v) return 0;
    return 1;
}

int main(void)
{
    char     s[64], one[2] = { 0, 0 };
    uint8_t  seen[128][6], keep[128];
    uint32_t i, k;

    memset(m_ram, 0xA5, sizeof m_ram);          /* nach dem Einschalten steht dort Zufall */
    m_col = 77u;
    oled_init();
    CHECK(m_on == 1u && m_dirty_on == 0u && m_bad == 0u && m_want == 0u && m_waited >= 100u);
    CHECK(m_reg[0x20] == 0x02u && m_reg[0xA8] == 0x3Fu && m_reg[0xDA] == 0x12u && m_reg[0xD3] == 0u && m_reg[0x8D] == 0x14u && m_reg[0x81] == 0xFFu);
    CHECK(m_reg[0xD5] == 0xF0u && m_reg[0xD9] == 0x22u && m_reg[0xDB] == 0x20u);
    CHECK(m_reg[0xA1] == 1u && m_reg[0xC8] == 1u && m_reg[0xA0] == 0u && m_reg[0xC0] == 0u && m_reg[0xA4] == 1u && m_reg[0xA6] == 1u && m_reg[0x40] == 1u);

    oled_text(3u, "A");
    CHECK(row_is(3u, 0u, 128u, 0u));            /* erst oled_show uebertraegt */
    oled_show();
    CHECK(!row_is(3u, 0u, 5u, 0u) && row_is(3u, 5u, 128u, 0u));
    for (i = 0u; i < 8u; i++) CHECK(i == 3u || row_is(i, 0u, 128u, 0u));

    /* 'L' von Hand: linker Strich ueber 7 Pixel, unten eine Linie. Oben ist Bit 0. */
    oled_clear(); oled_text(0u, "L"); oled_show();
    CHECK(m_ram[0][0] == 0x7Fu && row_is(0u, 1u, 5u, 0x40u) && m_ram[0][5] == 0u && row_is(3u, 0u, 128u, 0u));

    for (i = 32u; i < 127u; i++) {              /* jedes Zeichen sichtbar, eigen und an jeder Stelle gleich */
        one[0] = (char)i;
        oled_clear(); oled_text(7u, one); oled_show();
        memcpy(seen[i], m_ram[7], 6u);
        CHECK(seen[i][5] == 0u && (i == 32u) == row_is(7u, 0u, 5u, 0u));
        for (k = 32u; k < i; k++) CHECK(memcmp(seen[k], seen[i], 6u) != 0);
    }
    for (i = 0u; i < 21u; i++) s[i] = (char)('a' + i);
    strcpy(s + 21, "XYZ");
    oled_clear(); oled_text(6u, s); oled_show();
    for (i = 0u; i < 21u; i++) CHECK(memcmp(&m_ram[6][6u * i], seen['a' + i], 6u) == 0);
    CHECK(row_is(6u, 126u, 128u, 0u) && row_is(7u, 0u, 128u, 0u));      /* Zeichen 22 bis 24 fallen weg, nichts laeuft in die naechste Zeile */

    oled_clear(); oled_text(1u, "ab\xC2\xB0" "c"); oled_show();
    CHECK(memcmp(&m_ram[1][6], seen['b'], 6u) == 0 && row_is(1u, 12u, 128u, 0u));
    memcpy(keep, m_ram[1], 128u);
    oled_text(1u, ""); oled_text(8u, "zu tief"); oled_text(255u, "zu tief"); oled_show();
    CHECK(memcmp(keep, m_ram[1], 128u) == 0);
    oled_text(1u, "88"); oled_show();
    CHECK(memcmp(&m_ram[1][0], seen['8'], 6u) == 0 && memcmp(&m_ram[1][6], seen['8'], 6u) == 0);    /* ueberschreibt, mischt nicht */

    m_col = 33u; m_page = 5u;                   /* ein verlorenes Datenbyte darf das naechste Bild nicht verschieben */
    oled_show();
    CHECK(memcmp(&m_ram[1][0], seen['8'], 6u) == 0 && row_is(5u, 0u, 128u, 0u));
    CHECK(m_bad == 0u && m_want == 0u && m_started == 1u);

    k = m_sent;                                 /* aus und wieder an: Das Bild bleibt im Speicher */
    oled_power(0); CHECK(m_on == 0u && m_sent == k + 1u);
    oled_power(1); CHECK(m_on == 1u && m_sent == k + 2u && memcmp(&m_ram[1][0], seen['8'], 6u) == 0 && m_bad == 0u);

    printf("test_oled: %d ok, %d Fehler\n", g_pass, g_fail);
    return g_fail != 0;
}
