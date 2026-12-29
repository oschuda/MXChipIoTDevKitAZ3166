/* Ersatz fuer third_party/ssd1306/ssd1306.h in den Host-Tests von phase2_main.cpp und phase2_slots.c (das Original braucht newlib). */
#ifndef SSD1306_STUB_H
#define SSD1306_STUB_H
#include <stdint.h>
typedef enum { Black = 0, White = 1 } SSD1306_COLOR;
typedef struct { uint8_t width, height; } SSD1306_Font_t;
void ssd1306_Init(void);
void ssd1306_Fill(SSD1306_COLOR color);
void ssd1306_SetCursor(uint8_t x, uint8_t y);
char ssd1306_WriteString(char *str, SSD1306_Font_t font, SSD1306_COLOR color);
void ssd1306_UpdateScreen(void);
#endif
