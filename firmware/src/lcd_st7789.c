#include "lcd_st7789.h"
#include "ui_fonts.h"
#include "board_ips3608.h"
#include "system_at32f415.h"

/* Classic 5x7 ASCII bitmap font (0x20..0x7E), column-major, LSB = top pixel */
static const uint8_t k_font5x7[95][5] = {
  {0x00, 0x00, 0x00, 0x00, 0x00}, /* ' ' */
  {0x00, 0x00, 0x5F, 0x00, 0x00}, /* '!' */
  {0x00, 0x07, 0x00, 0x07, 0x00}, /* '"' */
  {0x14, 0x7F, 0x14, 0x7F, 0x14}, /* '#' */
  {0x24, 0x2A, 0x7F, 0x2A, 0x12}, /* '$' */
  {0x23, 0x13, 0x08, 0x64, 0x62}, /* '%' */
  {0x36, 0x49, 0x55, 0x22, 0x50}, /* '&' */
  {0x00, 0x05, 0x03, 0x00, 0x00}, /* '\'' */
  {0x00, 0x1C, 0x22, 0x41, 0x00}, /* '(' */
  {0x00, 0x41, 0x22, 0x1C, 0x00}, /* ')' */
  {0x14, 0x08, 0x3E, 0x08, 0x14}, /* '*' */
  {0x08, 0x08, 0x3E, 0x08, 0x08}, /* '+' */
  {0x00, 0x50, 0x30, 0x00, 0x00}, /* ',' */
  {0x08, 0x08, 0x08, 0x08, 0x08}, /* '-' */
  {0x00, 0x60, 0x60, 0x00, 0x00}, /* '.' */
  {0x20, 0x10, 0x08, 0x04, 0x02}, /* '/' */
  {0x3E, 0x51, 0x49, 0x45, 0x3E}, /* '0' */
  {0x00, 0x42, 0x7F, 0x40, 0x00}, /* '1' */
  {0x42, 0x61, 0x51, 0x49, 0x46}, /* '2' */
  {0x21, 0x41, 0x45, 0x4B, 0x31}, /* '3' */
  {0x18, 0x14, 0x12, 0x7F, 0x10}, /* '4' */
  {0x27, 0x45, 0x45, 0x45, 0x39}, /* '5' */
  {0x3C, 0x4A, 0x49, 0x49, 0x30}, /* '6' */
  {0x01, 0x71, 0x09, 0x05, 0x03}, /* '7' */
  {0x36, 0x49, 0x49, 0x49, 0x36}, /* '8' */
  {0x06, 0x49, 0x49, 0x29, 0x1E}, /* '9' */
  {0x00, 0x36, 0x36, 0x00, 0x00}, /* ':' */
  {0x00, 0x56, 0x36, 0x00, 0x00}, /* ';' */
  {0x08, 0x14, 0x22, 0x41, 0x00}, /* '<' */
  {0x14, 0x14, 0x14, 0x14, 0x14}, /* '=' */
  {0x00, 0x41, 0x22, 0x14, 0x08}, /* '>' */
  {0x02, 0x01, 0x51, 0x09, 0x06}, /* '?' */
  {0x32, 0x49, 0x79, 0x41, 0x3E}, /* '@' */
  {0x7E, 0x11, 0x11, 0x11, 0x7E}, /* 'A' */
  {0x7F, 0x49, 0x49, 0x49, 0x36}, /* 'B' */
  {0x3E, 0x41, 0x41, 0x41, 0x22}, /* 'C' */
  {0x7F, 0x41, 0x41, 0x22, 0x1C}, /* 'D' */
  {0x7F, 0x49, 0x49, 0x49, 0x41}, /* 'E' */
  {0x7F, 0x09, 0x09, 0x09, 0x01}, /* 'F' */
  {0x3E, 0x41, 0x49, 0x49, 0x7A}, /* 'G' */
  {0x7F, 0x08, 0x08, 0x08, 0x7F}, /* 'H' */
  {0x00, 0x41, 0x7F, 0x41, 0x00}, /* 'I' */
  {0x20, 0x40, 0x41, 0x3F, 0x01}, /* 'J' */
  {0x7F, 0x08, 0x14, 0x22, 0x41}, /* 'K' */
  {0x7F, 0x40, 0x40, 0x40, 0x40}, /* 'L' */
  {0x7F, 0x02, 0x0C, 0x02, 0x7F}, /* 'M' */
  {0x7F, 0x04, 0x08, 0x10, 0x7F}, /* 'N' */
  {0x3E, 0x41, 0x41, 0x41, 0x3E}, /* 'O' */
  {0x7F, 0x09, 0x09, 0x09, 0x06}, /* 'P' */
  {0x3E, 0x41, 0x51, 0x21, 0x5E}, /* 'Q' */
  {0x7F, 0x09, 0x19, 0x29, 0x46}, /* 'R' */
  {0x46, 0x49, 0x49, 0x49, 0x31}, /* 'S' */
  {0x01, 0x01, 0x7F, 0x01, 0x01}, /* 'T' */
  {0x3F, 0x40, 0x40, 0x40, 0x3F}, /* 'U' */
  {0x1F, 0x20, 0x40, 0x20, 0x1F}, /* 'V' */
  {0x3F, 0x40, 0x38, 0x40, 0x3F}, /* 'W' */
  {0x63, 0x14, 0x08, 0x14, 0x63}, /* 'X' */
  {0x07, 0x08, 0x70, 0x08, 0x07}, /* 'Y' */
  {0x61, 0x51, 0x49, 0x45, 0x43}, /* 'Z' */
  {0x00, 0x7F, 0x41, 0x41, 0x00}, /* '[' */
  {0x02, 0x04, 0x08, 0x10, 0x20}, /* '\\' */
  {0x00, 0x41, 0x41, 0x7F, 0x00}, /* ']' */
  {0x04, 0x02, 0x01, 0x02, 0x04}, /* '^' */
  {0x40, 0x40, 0x40, 0x40, 0x40}, /* '_' */
  {0x00, 0x01, 0x02, 0x04, 0x00}, /* '`' */
  {0x20, 0x54, 0x54, 0x54, 0x78}, /* 'a' */
  {0x7F, 0x48, 0x44, 0x44, 0x38}, /* 'b' */
  {0x38, 0x44, 0x44, 0x44, 0x20}, /* 'c' */
  {0x38, 0x44, 0x44, 0x48, 0x7F}, /* 'd' */
  {0x38, 0x54, 0x54, 0x54, 0x18}, /* 'e' */
  {0x08, 0x7E, 0x09, 0x01, 0x02}, /* 'f' */
  {0x0C, 0x52, 0x52, 0x52, 0x3E}, /* 'g' */
  {0x7F, 0x08, 0x04, 0x04, 0x78}, /* 'h' */
  {0x00, 0x44, 0x7D, 0x40, 0x00}, /* 'i' */
  {0x20, 0x40, 0x44, 0x3D, 0x00}, /* 'j' */
  {0x7F, 0x10, 0x28, 0x44, 0x00}, /* 'k' */
  {0x00, 0x41, 0x7F, 0x40, 0x00}, /* 'l' */
  {0x7C, 0x04, 0x18, 0x04, 0x78}, /* 'm' */
  {0x7C, 0x08, 0x04, 0x04, 0x78}, /* 'n' */
  {0x38, 0x44, 0x44, 0x44, 0x38}, /* 'o' */
  {0x7C, 0x14, 0x14, 0x14, 0x08}, /* 'p' */
  {0x08, 0x14, 0x14, 0x18, 0x7C}, /* 'q' */
  {0x7C, 0x08, 0x04, 0x04, 0x08}, /* 'r' */
  {0x48, 0x54, 0x54, 0x54, 0x20}, /* 's' */
  {0x04, 0x3F, 0x44, 0x40, 0x20}, /* 't' */
  {0x3C, 0x40, 0x40, 0x20, 0x7C}, /* 'u' */
  {0x1C, 0x20, 0x40, 0x20, 0x1C}, /* 'v' */
  {0x3C, 0x40, 0x30, 0x40, 0x3C}, /* 'w' */
  {0x44, 0x28, 0x10, 0x28, 0x44}, /* 'x' */
  {0x0C, 0x50, 0x50, 0x50, 0x3C}, /* 'y' */
  {0x44, 0x64, 0x54, 0x4C, 0x44}, /* 'z' */
  {0x00, 0x08, 0x36, 0x41, 0x00}, /* '{' */
  {0x00, 0x00, 0x7F, 0x00, 0x00}, /* '|' */
  {0x00, 0x41, 0x36, 0x08, 0x00}, /* '}' */
  {0x10, 0x08, 0x08, 0x10, 0x08}, /* '~' */
};

static void spi2_write_byte(uint8_t b) {
  while ((SPI2->sts & (1UL << 1)) == 0UL) { /* TDBE */
  }
  SPI2->dt = b;
}

static void spi2_wait_idle(void) {
  while ((SPI2->sts & (1UL << 7)) != 0UL) { /* BF */
  }
}

static void lcd_write_cmd(uint8_t cmd) {
  gpio_clear(LCD_CS_PORT, LCD_CS_PIN);
  gpio_clear(LCD_DC_PORT, LCD_DC_PIN);
  spi2_write_byte(cmd);
  spi2_wait_idle();
  gpio_set(LCD_CS_PORT, LCD_CS_PIN);
}

static void lcd_write_data(const uint8_t *buf, uint32_t len) {
  gpio_clear(LCD_CS_PORT, LCD_CS_PIN);
  gpio_set(LCD_DC_PORT, LCD_DC_PIN);
  for (uint32_t i = 0U; i < len; i++) {
    spi2_write_byte(buf[i]);
  }
  spi2_wait_idle();
  gpio_set(LCD_CS_PORT, LCD_CS_PIN);
}

static void lcd_write_data_byte(uint8_t v) {
  lcd_write_data(&v, 1U);
}

static void lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  uint8_t buf[4];

  lcd_write_cmd(0x2AU);
  buf[0] = (uint8_t)(x0 >> 8);
  buf[1] = (uint8_t)(x0 & 0xFFU);
  buf[2] = (uint8_t)(x1 >> 8);
  buf[3] = (uint8_t)(x1 & 0xFFU);
  lcd_write_data(buf, 4U);

  lcd_write_cmd(0x2BU);
  buf[0] = (uint8_t)(y0 >> 8);
  buf[1] = (uint8_t)(y0 & 0xFFU);
  buf[2] = (uint8_t)(y1 >> 8);
  buf[3] = (uint8_t)(y1 & 0xFFU);
  lcd_write_data(buf, 4U);

  lcd_write_cmd(0x2CU);
}

static uint16_t rgb565_blend_2bit(uint16_t bg, uint16_t fg, uint8_t alpha) {
  uint32_t br, bgc, bb, fr, fgc, fb;
  uint32_t r, g, b;
  if (alpha == 0U) {
    return bg;
  }
  if (alpha >= 3U) {
    return fg;
  }
  br  = (bg >> 11) & 0x1FUL;
  bgc = (bg >> 5)  & 0x3FUL;
  bb  = bg & 0x1FUL;
  fr  = (fg >> 11) & 0x1FUL;
  fgc = (fg >> 5)  & 0x3FUL;
  fb  = fg & 0x1FUL;

  r = (br * (3UL - alpha) + fr * alpha + 1UL) / 3UL;
  g = (bgc * (3UL - alpha) + fgc * alpha + 1UL) / 3UL;
  b = (bb * (3UL - alpha) + fb * alpha + 1UL) / 3UL;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

static void lcd_blit_2bit(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                          const uint8_t *glyph, uint16_t fg, uint16_t bg) {
  uint8_t hi[4];
  uint8_t lo[4];
  uint16_t bpr = (uint16_t)(w >> 2);

  if ((uint32_t)x + w > LCD_WIDTH || (uint32_t)y + h > LCD_HEIGHT) {
    return;
  }

  for (uint8_t a = 0U; a < 4U; a++) {
    uint16_t c = rgb565_blend_2bit(bg, fg, a);
    hi[a] = (uint8_t)(c >> 8);
    lo[a] = (uint8_t)(c & 0xFFU);
  }

  lcd_set_window(x, y, (uint16_t)(x + w - 1U), (uint16_t)(y + h - 1U));
  gpio_clear(LCD_CS_PORT, LCD_CS_PIN);
  gpio_set(LCD_DC_PORT, LCD_DC_PIN);

  for (uint16_t row = 0U; row < h; row++) {
    const uint8_t *rptr = &glyph[row * bpr];
    for (uint16_t bx = 0U; bx < bpr; bx++) {
      uint8_t packed = rptr[bx];
      uint8_t a0 = (uint8_t)((packed >> 6) & 3U);
      uint8_t a1 = (uint8_t)((packed >> 4) & 3U);
      uint8_t a2 = (uint8_t)((packed >> 2) & 3U);
      uint8_t a3 = (uint8_t)(packed & 3U);
      spi2_write_byte(hi[a0]);
      spi2_write_byte(lo[a0]);
      spi2_write_byte(hi[a1]);
      spi2_write_byte(lo[a1]);
      spi2_write_byte(hi[a2]);
      spi2_write_byte(lo[a2]);
      spi2_write_byte(hi[a3]);
      spi2_write_byte(lo[a3]);
    }
  }

  spi2_wait_idle();
  gpio_set(LCD_CS_PORT, LCD_CS_PIN);
}

void lcd_init(void) {
  static const uint8_t b2_seq[] = {0x0CU, 0x0CU, 0x00U, 0x33U, 0x33U};
  static const uint8_t d0_seq[] = {0xA4U, 0xA1U};
  static const uint8_t e0_seq[] = {
    0xD0U, 0x04U, 0x0DU, 0x11U, 0x13U, 0x2BU, 0x3FU,
    0x54U, 0x4CU, 0x18U, 0x0DU, 0x0BU, 0x1FU, 0x23U
  };
  static const uint8_t e1_seq[] = {
    0xD0U, 0x04U, 0x0CU, 0x11U, 0x13U, 0x2CU, 0x3FU,
    0x44U, 0x51U, 0x2FU, 0x1FU, 0x1FU, 0x20U, 0x23U
  };

  CRM->apb2en |= CRM_APB2_GPIOA | CRM_APB2_GPIOB | CRM_APB2_GPIOC;
  CRM->apb1en |= CRM_APB1_SPI2;

  /* Hard-reset SPI2 & TMR4 to clear any leftover USB-MSC bootloader state */
  CRM->apb1rst |= (CRM_APB1_SPI2 | CRM_APB1_TMR4);
  for (volatile uint32_t d = 0UL; d < 64UL; d++) {
    __asm__ volatile ("nop");
  }
  CRM->apb1rst &= ~(CRM_APB1_SPI2 | CRM_APB1_TMR4);

  /* Control pins */
  gpio_set(LCD_CS_PORT, LCD_CS_PIN);
  gpio_set(LCD_DC_PORT, LCD_DC_PIN);
  gpio_set(LCD_RST_PORT, LCD_RST_PIN);
  gpio_clear(LCD_BL_PORT, LCD_BL_PIN);

  gpio_config_pin(LCD_CS_PORT, LCD_CS_PIN, GPIO_CFG_OUT_PP_50);
  gpio_config_pin(LCD_DC_PORT, LCD_DC_PIN, GPIO_CFG_OUT_PP_50);
  gpio_config_pin(LCD_RST_PORT, LCD_RST_PIN, GPIO_CFG_OUT_PP_50);
  gpio_config_pin(LCD_BL_PORT, LCD_BL_PIN, GPIO_CFG_OUT_PP_50);

  /* SPI2 SCK (PB13) & MOSI (PB15) */
  gpio_config_pin(LCD_SCK_PORT, LCD_SCK_PIN, GPIO_CFG_MUX_PP_50);
  gpio_config_pin(LCD_MOSI_PORT, LCD_MOSI_PIN, GPIO_CFG_MUX_PP_50);

  /* SPI2 Master, 8-bit, SW CS, Mode 0, PCLK1/4 = 18 MHz */
  SPI2->ctrl2 = 0UL;
  SPI2->ctrl1 = (1UL << 9) | (1UL << 8) | (1UL << 6) | (1UL << 3) | (1UL << 2);

  /* Hardware Reset sequence matching V1.9 timings + ST7789V SWRESET */
  gpio_set(LCD_RST_PORT, LCD_RST_PIN);
  delay_ms(10U);
  gpio_clear(LCD_RST_PORT, LCD_RST_PIN);
  delay_ms(20U);
  gpio_set(LCD_RST_PORT, LCD_RST_PIN);
  delay_ms(120U);

  lcd_write_cmd(0x01U); /* SWRESET */
  delay_ms(120U);

  /* ST7789V init sequence extracted from V1.9 */
  lcd_write_cmd(0x11U); /* SLPOUT */
  delay_ms(120U);

  lcd_write_cmd(0x36U); /* MADCTL */
  lcd_write_data_byte(LCD_MADCTL_DEFAULT);

  lcd_write_cmd(0x3AU); /* COLMOD: 16-bit RGB565 */
  lcd_write_data_byte(0x05U);

  lcd_write_cmd(0xB2U);
  lcd_write_data(b2_seq, sizeof(b2_seq));

  lcd_write_cmd(0xB7U);
  lcd_write_data_byte(0x35U);

  lcd_write_cmd(0xBBU);
  lcd_write_data_byte(0x28U);

  lcd_write_cmd(0xC0U);
  lcd_write_data_byte(0x2CU);

  lcd_write_cmd(0xC2U);
  lcd_write_data_byte(0x01U);

  lcd_write_cmd(0xC3U);
  lcd_write_data_byte(0x0BU);

  lcd_write_cmd(0xC4U);
  lcd_write_data_byte(0x20U);

  lcd_write_cmd(0xC6U);
  lcd_write_data_byte(0x0FU);

  lcd_write_cmd(0xD0U);
  lcd_write_data(d0_seq, sizeof(d0_seq));

  lcd_write_cmd(0xE0U);
  lcd_write_data(e0_seq, sizeof(e0_seq));

  lcd_write_cmd(0xE1U);
  lcd_write_data(e1_seq, sizeof(e1_seq));

  lcd_write_cmd(0x20U); /* INVOFF (required for IPS3608 panel) */
  lcd_write_cmd(0x29U); /* DISPON */
  delay_ms(20U);

  /* Leave backlight OFF until main() draws the first complete dashboard frame */
  lcd_set_backlight(0U);
}

void lcd_set_backlight(uint8_t on) {
  if (on != 0U) {
    gpio_set(LCD_BL_PORT, LCD_BL_PIN);
  } else {
    gpio_clear(LCD_BL_PORT, LCD_BL_PIN);
  }
}

void lcd_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
  if (x >= LCD_WIDTH || y >= LCD_HEIGHT || w == 0U || h == 0U) {
    return;
  }
  if ((uint32_t)x + w > LCD_WIDTH) {
    w = (uint16_t)(LCD_WIDTH - x);
  }
  if ((uint32_t)y + h > LCD_HEIGHT) {
    h = (uint16_t)(LCD_HEIGHT - y);
  }

  lcd_set_window(x, y, (uint16_t)(x + w - 1U), (uint16_t)(y + h - 1U));

  uint8_t hi = (uint8_t)(color >> 8);
  uint8_t lo = (uint8_t)(color & 0xFFU);
  uint32_t total = (uint32_t)w * (uint32_t)h;

  gpio_clear(LCD_CS_PORT, LCD_CS_PIN);
  gpio_set(LCD_DC_PORT, LCD_DC_PIN);
  for (uint32_t i = 0U; i < total; i++) {
    spi2_write_byte(hi);
    spi2_write_byte(lo);
  }
  spi2_wait_idle();
  gpio_set(LCD_CS_PORT, LCD_CS_PIN);
}

void lcd_draw_hline(uint16_t x, uint16_t y, uint16_t w, uint16_t color) {
  lcd_fill_rect(x, y, w, 1U, color);
}

void lcd_draw_vline(uint16_t x, uint16_t y, uint16_t h, uint16_t color) {
  lcd_fill_rect(x, y, 1U, h, color);
}

void lcd_draw_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
  if (w == 0U || h == 0U) {
    return;
  }
  lcd_fill_rect(x, y, w, 1U, color);
  if (h > 1U) {
    lcd_fill_rect(x, (uint16_t)(y + h - 1U), w, 1U, color);
  }
  if (h > 2U) {
    lcd_fill_rect(x, (uint16_t)(y + 1U), 1U, (uint16_t)(h - 2U), color);
    if (w > 1U) {
      lcd_fill_rect((uint16_t)(x + w - 1U), (uint16_t)(y + 1U), 1U, (uint16_t)(h - 2U), color);
    }
  }
}

static uint8_t round_inset(uint8_t r, uint8_t row) {
  static const uint8_t k_r2[2] = {1U, 1U};
  static const uint8_t k_r3[3] = {2U, 1U, 1U};
  static const uint8_t k_r4[4] = {3U, 2U, 1U, 1U};
  if (r == 2U && row < 2U) {
    return k_r2[row];
  }
  if (r == 3U && row < 3U) {
    return k_r3[row];
  }
  if (r >= 4U && row < 4U) {
    return k_r4[row];
  }
  return 0U;
}

void lcd_fill_round_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t r, uint16_t color) {
  if (r == 0U || w < 8U || h < 8U) {
    lcd_fill_rect(x, y, w, h, color);
    return;
  }
  if (r > 4U) {
    r = 4U;
  }
  if (h > (uint16_t)(r * 2U)) {
    lcd_fill_rect(x, (uint16_t)(y + r), w, (uint16_t)(h - r * 2U), color);
  }
  for (uint8_t i = 0U; i < r; i++) {
    uint8_t ins = round_inset(r, i);
    uint16_t span = (uint16_t)(w - ins * 2U);
    lcd_fill_rect((uint16_t)(x + ins), (uint16_t)(y + i), span, 1U, color);
    lcd_fill_rect((uint16_t)(x + ins), (uint16_t)(y + h - 1U - i), span, 1U, color);
  }
}

void lcd_draw_round_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t r, uint16_t color) {
  if (r == 0U || w < 8U || h < 8U) {
    lcd_draw_rect(x, y, w, h, color);
    return;
  }
  if (r > 4U) {
    r = 4U;
  }
  {
    uint8_t ins0 = round_inset(r, 0U);
    uint16_t span0 = (uint16_t)(w - ins0 * 2U);
    lcd_fill_rect((uint16_t)(x + ins0), y, span0, 1U, color);
    lcd_fill_rect((uint16_t)(x + ins0), (uint16_t)(y + h - 1U), span0, 1U, color);
  }
  if (h > (uint16_t)(r * 2U)) {
    uint16_t sh = (uint16_t)(h - r * 2U);
    lcd_fill_rect(x, (uint16_t)(y + r), 1U, sh, color);
    lcd_fill_rect((uint16_t)(x + w - 1U), (uint16_t)(y + r), 1U, sh, color);
  }
  for (uint8_t i = 1U; i < r; i++) {
    uint8_t ins = round_inset(r, i);
    lcd_fill_rect((uint16_t)(x + ins), (uint16_t)(y + i), 1U, 1U, color);
    lcd_fill_rect((uint16_t)(x + w - 1U - ins), (uint16_t)(y + i), 1U, 1U, color);
    lcd_fill_rect((uint16_t)(x + ins), (uint16_t)(y + h - 1U - i), 1U, 1U, color);
    lcd_fill_rect((uint16_t)(x + w - 1U - ins), (uint16_t)(y + h - 1U - i), 1U, 1U, color);
  }
}

void lcd_draw_big_char(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg) {
  if (ch == '.') {
    /* Crisp rounded 4x4 decimal dot in an 8x32 cell, baseline aligned */
    lcd_fill_rect(x, y, 8U, 32U, bg);
    lcd_fill_rect((uint16_t)(x + 2U), (uint16_t)(y + 23U), 4U, 4U, fg);
    lcd_fill_rect((uint16_t)(x + 1U), (uint16_t)(y + 24U), 6U, 2U, fg);
    return;
  }
  uint8_t idx = 11U; /* ' ' */
  if (ch >= '0' && ch <= '9') {
    idx = (uint8_t)(ch - '0');
  } else if (ch == '-') {
    idx = 10U;
  }
  lcd_blit_2bit(x, y, 24U, 32U, k_font_big[idx], fg, bg);
}

void lcd_draw_big_str(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg) {
  while (*s != '\0') {
    char c = *s++;
    uint16_t adv = (c == '.') ? 8U : 24U;
    if ((uint32_t)x + adv > LCD_WIDTH) {
      break;
    }
    lcd_draw_big_char(x, y, c, fg, bg);
    x = (uint16_t)(x + adv);
  }
}

void lcd_draw_med_char(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg) {
  uint8_t c = (uint8_t)ch;
  if (c < 0x20U || c > 0x7FU) {
    c = (uint8_t)' ';
  }
  lcd_blit_2bit(x, y, 12U, 16U, k_font_med[c - 0x20U], fg, bg);
}

void lcd_draw_med_str(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg) {
  while (*s != '\0') {
    if ((uint32_t)x + 12U > LCD_WIDTH) {
      break;
    }
    lcd_draw_med_char(x, y, *s++, fg, bg);
    x = (uint16_t)(x + 12U);
  }
}

void lcd_draw_ui_char(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg) {
  uint8_t c = (uint8_t)ch;
  if (c < 0x20U || c > 0x7FU) {
    c = (uint8_t)' ';
  }
  lcd_blit_2bit(x, y, 8U, 11U, k_font_ui[c - 0x20U], fg, bg);
}

void lcd_draw_ui_str(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg) {
  while (*s != '\0') {
    if ((uint32_t)x + 8U > LCD_WIDTH) {
      break;
    }
    lcd_draw_ui_char(x, y, *s++, fg, bg);
    x = (uint16_t)(x + 8U);
  }
}

void lcd_draw_char(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg, uint8_t scale) {
  if (scale == 0U) {
    scale = 1U;
  }
  uint8_t c = (uint8_t)ch;
  if (c < 0x20U || c > 0x7EU) {
    c = (uint8_t)' ';
  }
  const uint8_t *glyph = k_font5x7[c - 0x20U];
  uint16_t cw = (uint16_t)(6U * scale);
  uint16_t ch_h = (uint16_t)(7U * scale);

  if (x + cw > LCD_WIDTH || y + ch_h > LCD_HEIGHT) {
    return;
  }

  lcd_set_window(x, y, (uint16_t)(x + cw - 1U), (uint16_t)(y + ch_h - 1U));

  uint8_t fg_hi = (uint8_t)(fg >> 8), fg_lo = (uint8_t)(fg & 0xFFU);
  uint8_t bg_hi = (uint8_t)(bg >> 8), bg_lo = (uint8_t)(bg & 0xFFU);

  gpio_clear(LCD_CS_PORT, LCD_CS_PIN);
  gpio_set(LCD_DC_PORT, LCD_DC_PIN);

  for (uint8_t row = 0U; row < 7U; row++) {
    for (uint8_t sy = 0U; sy < scale; sy++) {
      for (uint8_t col = 0U; col < 6U; col++) {
        uint8_t on = (col < 5U) ? (uint8_t)((glyph[col] >> row) & 1U) : 0U;
        uint8_t hi = on ? fg_hi : bg_hi;
        uint8_t lo = on ? fg_lo : bg_lo;
        for (uint8_t sx = 0U; sx < scale; sx++) {
          spi2_write_byte(hi);
          spi2_write_byte(lo);
        }
      }
    }
  }

  spi2_wait_idle();
  gpio_set(LCD_CS_PORT, LCD_CS_PIN);
}

void lcd_draw_string(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale) {
  if (scale == 0U) {
    scale = 1U;
  }
  uint16_t step = (uint16_t)(6U * scale);
  while (*s != '\0') {
    if (x + step > LCD_WIDTH) {
      break;
    }
    lcd_draw_char(x, y, *s++, fg, bg, scale);
    x = (uint16_t)(x + step);
  }
}
