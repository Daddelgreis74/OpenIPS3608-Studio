#ifndef LCD_ST7789_H
#define LCD_ST7789_H

#include <stdint.h>

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8U) << 8) | (((g) & 0xFCU) << 3) | (((b) & 0xF8U) >> 3)))

/* Neutral obsidian / graphite bench-instrument palette */
#define COLOR_BG          RGB565(0, 0, 0)
#define COLOR_PANEL       RGB565(16, 18, 22)
#define COLOR_PANEL_ALT   RGB565(26, 30, 36)
#define COLOR_HEADER      RGB565(20, 24, 30)
#define COLOR_BORDER      RGB565(50, 58, 70)
#define COLOR_GRID        RGB565(30, 35, 42)
#define COLOR_SEL_BG      RGB565(18, 44, 62)
#define COLOR_SEL_GREEN   RGB565(16, 46, 30)
#define COLOR_OFF_BG      RGB565(34, 38, 46)
#define COLOR_RED         RGB565(215, 36, 48)
#define COLOR_SAFE_BG     RGB565(180, 16, 16)
#define COLOR_SAFE_OK     RGB565(22, 148, 78)
#define COLOR_CYAN        RGB565(0, 224, 255)
#define COLOR_CYAN_DIM    RGB565(14, 62, 78)
#define COLOR_AMBER       RGB565(255, 192, 48)
#define COLOR_AMBER_DIM   RGB565(74, 54, 14)
#define COLOR_GREEN       RGB565(56, 236, 132)
#define COLOR_GREEN_DIM   RGB565(14, 64, 38)
#define COLOR_WHITE       RGB565(245, 248, 255)
#define COLOR_MUTED       RGB565(142, 154, 170)

void lcd_init(void);
void lcd_set_backlight(uint8_t on);
void lcd_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void lcd_draw_hline(uint16_t x, uint16_t y, uint16_t w, uint16_t color);
void lcd_draw_vline(uint16_t x, uint16_t y, uint16_t h, uint16_t color);
void lcd_draw_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void lcd_fill_round_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t r, uint16_t color);
void lcd_draw_round_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t r, uint16_t color);

/* Native 2-bit anti-aliased fonts */
void lcd_draw_big_char(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg);
void lcd_draw_big_str(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg);
void lcd_draw_med_char(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg);
void lcd_draw_med_str(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg);
void lcd_draw_ui_char(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg);
void lcd_draw_ui_str(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg);

/* Compact 5x7 font (diagnostics footer) */
void lcd_draw_char(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg, uint8_t scale);
void lcd_draw_string(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale);

#endif /* LCD_ST7789_H */
