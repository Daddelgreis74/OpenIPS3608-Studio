#include "ui_dashboard.h"
#include "lcd_st7789.h"
#include "ips_protocol.h"
#include "buck_ctrl.h"
#include "pulser.h"
#include "sw3518.h"
#include "usb_cdc.h"
#include "board_ips3608.h"

#define SCOPE_LEN     150U
#define SCOPE_X       10U
#define SCOPE_Y       141U
#define SCOPE_W       300U
#define SCOPE_H       78U

#define BAR_X         16U
#define BAR_W         164U
#define BAR_H         3U

static uint16_t g_scope_v[SCOPE_LEN];
static uint16_t g_scope_i[SCOPE_LEN];
static uint8_t  g_prev_yv0[SCOPE_LEN];
static uint8_t  g_prev_yv1[SCOPE_LEN];
static uint8_t  g_prev_yi0[SCOPE_LEN];
static uint8_t  g_prev_yi1[SCOPE_LEN];
static uint8_t  g_scope_bg_ready = 0U;
static uint32_t g_last_scope_max_v = 0UL;
static uint32_t g_last_scope_max_i = 0UL;
static uint16_t g_scope_head = 0U;
static uint8_t  g_scope_filled = 0U;
static uint8_t  g_scope_tick = 0U;

/* Differential UI caches (0% flicker) */
static char     g_prev_vin_str[8];
static uint8_t  g_prev_link = 0xFFU;
static char     g_prev_v_str[8];
static char     g_prev_i_str[8];
static uint16_t g_prev_bar_v = 0xFFFFU;
static uint16_t g_prev_bar_i = 0xFFFFU;
static char     g_prev_p_str[8];
static char     g_prev_t_str[8];
static uint8_t  g_prev_t_hot = 0xFFU;
static uint8_t  g_last_badge = 0xFFU;
static uint8_t  g_last_mode_hash = 0xFFU;
static uint32_t g_last_uset_hash = 0xFFFFFFFFUL;
static uint32_t g_last_iset_hash = 0xFFFFFFFFUL;
static uint8_t  g_last_opt_hash = 0xFFU;
static uint8_t  g_last_footer_mode = 0xFFU;

/* Dedicated full-screen USB Charger differential caches */
static uint8_t  g_prev_usb_proto_hash = 0xFFU;
static uint8_t  g_prev_usb_psu_badge = 0xFFU;
static char     g_prev_usb_v_str[8];
static uint16_t g_prev_usb_bar_v = 0xFFFFU;
static char     g_prev_usb_p_str[8];
static char     g_prev_usb_vin_str[8];
static uint8_t  g_prev_usb_pdver_hash = 0xFFU;
static uint8_t  g_prev_usb_c_act = 0xFFU;
static char     g_prev_usb_ic_str[8];
static uint16_t g_prev_usb_bar_c = 0xFFFFU;
static uint8_t  g_prev_usb_a_act = 0xFFU;
static char     g_prev_usb_ia_str[8];
static uint16_t g_prev_usb_bar_a = 0xFFFFU;
static uint32_t g_prev_usb_row_hash[3];

static uint8_t ui_str_len(const char *s) {
  uint8_t n = 0U;
  while (s[n] != '\0') {
    n++;
  }
  return n;
}

static uint8_t ui_str_eq(const char *a, const char *b) {
  while ((*a != '\0') && (*b != '\0')) {
    if (*a != *b) {
      return 0U;
    }
    a++;
    b++;
  }
  return (*a == *b) ? 1U : 0U;
}

static void ui_str_copy(char *dst, const char *src, uint8_t max_len) {
  uint8_t i = 0U;
  while ((i + 1U < max_len) && (src[i] != '\0')) {
    dst[i] = src[i];
    i++;
  }
  dst[i] = '\0';
}

static void ui_reset_caches(void) {
  g_prev_vin_str[0] = '\0';
  g_prev_link = 0xFFU;
  for (uint8_t i = 0U; i < 8U; i++) {
    g_prev_v_str[i] = '\0';
    g_prev_i_str[i] = '\0';
    g_prev_usb_v_str[i] = '\0';
  }
  g_prev_bar_v = 0xFFFFU;
  g_prev_bar_i = 0xFFFFU;
  g_prev_p_str[0] = '\0';
  g_prev_t_str[0] = '\0';
  g_prev_t_hot = 0xFFU;
  g_last_badge = 0xFFU;
  g_last_mode_hash = 0xFFU;
  g_last_uset_hash = 0xFFFFFFFFUL;
  g_last_iset_hash = 0xFFFFFFFFUL;
  g_last_opt_hash = 0xFFU;
  g_last_footer_mode = 0xFFU;
  g_scope_bg_ready = 0U;
  g_last_scope_max_v = 0UL;
  g_last_scope_max_i = 0UL;

  g_prev_usb_proto_hash = 0xFFU;
  g_prev_usb_psu_badge = 0xFFU;
  g_prev_usb_bar_v = 0xFFFFU;
  g_prev_usb_p_str[0] = '\0';
  g_prev_usb_vin_str[0] = '\0';
  g_prev_usb_pdver_hash = 0xFFU;
  g_prev_usb_c_act = 0xFFU;
  g_prev_usb_ic_str[0] = '\0';
  g_prev_usb_bar_c = 0xFFFFU;
  g_prev_usb_a_act = 0xFFU;
  g_prev_usb_ia_str[0] = '\0';
  g_prev_usb_bar_a = 0xFFFFU;
  for (uint8_t i = 0U; i < 3U; i++) {
    g_prev_usb_row_hash[i] = 0xFFFFFFFFUL;
  }
}

static void fmt_u32_fixed(char *dst, uint32_t v, uint8_t digits) {
  for (uint8_t i = digits; i > 0U; i--) {
    dst[i - 1U] = (char)('0' + (v % 10U));
    v /= 10U;
  }
  dst[digits] = '\0';
}

static void fmt_signed_4(char *dst, int32_t v) {
  uint32_t mag;
  if (v < 0L) {
    dst[0] = '-';
    mag = (uint32_t)(-v);
  } else {
    dst[0] = '+';
    mag = (uint32_t)v;
  }
  if (mag > 999UL) {
    mag = 999UL;
  }
  fmt_u32_fixed(&dst[1], mag, 3U);
}

static void fmt_2_2(char *dst, int32_t milli, char unit) {
  uint32_t centi;
  if (milli < 0L) {
    milli = 0L;
  }
  centi = (uint32_t)((milli + 5L) / 10L);
  if (centi > 9999UL) {
    centi = 9999UL;
  }
  dst[0] = (char)('0' + ((centi / 1000UL) % 10UL));
  dst[1] = (char)('0' + ((centi / 100UL) % 10UL));
  dst[2] = '.';
  dst[3] = (char)('0' + ((centi / 10UL) % 10UL));
  dst[4] = (char)('0' + (centi % 10UL));
  if (unit != '\0') {
    dst[5] = unit;
    dst[6] = '\0';
  } else {
    dst[5] = '\0';
  }
}

static void fmt_1_2_aligned(char *dst, int32_t milli, char unit) {
  uint32_t centi;
  if (milli < 0L) {
    milli = 0L;
  }
  centi = (uint32_t)((milli + 5L) / 10L);
  if (centi > 999UL) {
    centi = 999UL;
  }
  dst[0] = ' ';
  dst[1] = (char)('0' + ((centi / 100UL) % 10UL));
  dst[2] = '.';
  dst[3] = (char)('0' + ((centi / 10UL) % 10UL));
  dst[4] = (char)('0' + (centi % 10UL));
  if (unit != '\0') {
    dst[5] = unit;
    dst[6] = '\0';
  } else {
    dst[5] = '\0';
  }
}

static void fmt_tenths(char *dst, int32_t tenths, uint8_t int_digits, char unit) {
  uint8_t pos = 0U;
  uint32_t mag;
  uint32_t div = 1UL;

  if ((int_digits == 2U) && (tenths < 0L)) {
    int32_t neg = -tenths;
    if (neg > 99L) {
      neg = 99L;
    }
    dst[0] = '-';
    dst[1] = (char)('0' + (neg / 10L));
    dst[2] = '.';
    dst[3] = (char)('0' + (neg % 10L));
    dst[4] = unit;
    dst[5] = '\0';
    return;
  }

  if (tenths < 0L) {
    tenths = 0L;
  }
  mag = (uint32_t)tenths;

  for (uint8_t i = 0U; i < int_digits; i++) {
    div *= 10UL;
  }
  if (mag >= (div * 10UL)) {
    mag = (div * 10UL) - 1UL;
  }

  for (uint8_t i = 0U; i < int_digits; i++) {
    dst[pos++] = (char)('0' + ((mag / div) % 10UL));
    div /= 10UL;
  }
  dst[pos++] = '.';
  dst[pos++] = (char)('0' + (mag % 10UL));
  dst[pos++] = unit;
  dst[pos] = '\0';
}

static void fmt_temp_deg(char *dst, int32_t temp_dc) {
  if (temp_dc < 0L) {
    int32_t neg = -temp_dc;
    if (neg > 99L) {
      neg = 99L;
    }
    dst[0] = '-';
    dst[1] = (char)('0' + (neg / 10L));
    dst[2] = '.';
    dst[3] = (char)('0' + (neg % 10L));
    dst[4] = '\x7F';
    dst[5] = 'C';
    dst[6] = '\0';
    return;
  }
  if (temp_dc > 999L) {
    temp_dc = 999L;
  }
  dst[0] = (char)('0' + ((temp_dc / 100L) % 10L));
  dst[1] = (char)('0' + ((temp_dc / 10L) % 10L));
  dst[2] = '.';
  dst[3] = (char)('0' + (temp_dc % 10L));
  dst[4] = '\x7F';
  dst[5] = 'C';
  dst[6] = '\0';
}

static const char *prot_name(uint8_t code) {
  switch (code) {
    case 1U: return "OVP";
    case 2U: return "OCP";
    case 3U: return "OPP";
    case 4U: return "OTP";
    case 5U: return "SCP";
    default: return "OK";
  }
}

static void draw_big_diff(uint16_t x, uint16_t y, const char *cur, char *prev,
                          uint16_t fg, uint16_t bg) {
  uint16_t cx = x;
  uint8_t force = (prev[0] == '\0') ? 1U : 0U;
  for (uint8_t i = 0U; i < 5U; i++) {
    char c = cur[i];
    uint16_t adv = (c == '.') ? 8U : 24U;
    if ((force != 0U) || (prev[i] != c)) {
      lcd_draw_big_char(cx, y, c, fg, bg);
      prev[i] = c;
    }
    cx = (uint16_t)(cx + adv);
  }
  prev[5] = '\0';
}

static void draw_bar_xy(uint16_t x, uint16_t y, uint16_t w, int32_t val, int32_t max_val,
                        uint16_t *prev_w, uint16_t fg, uint16_t track) {
  uint16_t fill = 0U;
  if (val > 0L && max_val > 0L) {
    uint32_t fw = ((uint32_t)val * w) / (uint32_t)max_val;
    if (fw > w) {
      fw = w;
    }
    fill = (uint16_t)fw;
  }
  if (fill == *prev_w) {
    return;
  }
  if (fill > 0U) {
    lcd_fill_rect(x, y, fill, BAR_H, fg);
  }
  if (fill < w) {
    lcd_fill_rect((uint16_t)(x + fill), y, (uint16_t)(w - fill), BAR_H, track);
  }
  *prev_w = fill;
}

static void draw_bar(uint16_t y, int32_t val, int32_t max_val, uint16_t *prev_w,
                     uint16_t fg, uint16_t track) {
  draw_bar_xy(BAR_X, y, BAR_W, val, max_val, prev_w, fg, track);
}

static void draw_keycap(uint16_t x, uint16_t y, const char *key, uint16_t kw,
                        const char *lbl) {
  lcd_fill_round_rect(x, y, kw, 13U, 2U, COLOR_PANEL_ALT);
  lcd_draw_round_rect(x, y, kw, 13U, 2U, COLOR_BORDER);
  lcd_draw_ui_str((uint16_t)(x + 3U), (uint16_t)(y + 1U), key, COLOR_AMBER, COLOR_PANEL_ALT);
  lcd_draw_ui_str((uint16_t)(x + kw + 2U), (uint16_t)(y + 1U), lbl, COLOR_MUTED, COLOR_BG);
}

void ui_init(void) {
  for (uint16_t i = 0U; i < SCOPE_LEN; i++) {
    g_scope_v[i] = 0U;
    g_scope_i[i] = 0U;
    g_prev_yv0[i] = 0xFFU;
    g_prev_yv1[i] = 0xFFU;
    g_prev_yi0[i] = 0xFFU;
    g_prev_yi1[i] = 0xFFU;
  }
  ui_reset_caches();
  g_scope_head = 0U;
  g_scope_filled = 0U;
  g_scope_tick = 0U;
}

void ui_scope_push(int32_t vout_mv, int32_t iout_ma) {
  uint16_t v = (vout_mv > 0L) ? ((vout_mv > 38000L) ? 38000U : (uint16_t)vout_mv) : 0U;
  uint16_t a = (iout_ma > 0L) ? ((iout_ma > 10000L) ? 10000U : (uint16_t)iout_ma) : 0U;

  g_scope_v[g_scope_head] = v;
  g_scope_i[g_scope_head] = a;
  g_scope_head++;
  if (g_scope_head >= SCOPE_LEN) {
    g_scope_head = 0U;
    g_scope_filled = 1U;
  }
  g_scope_tick++;
}

static void scope_erase_span(uint16_t x, uint8_t y0, uint8_t y1) {
  if (y0 == 0xFFU || y1 < y0) {
    return;
  }
  lcd_fill_rect(x, (uint16_t)(SCOPE_Y + y0), 2U, (uint16_t)(y1 - y0 + 1U), COLOR_PANEL);
  if ((y0 <= 28U) && (y1 >= 28U)) {
    lcd_fill_rect(x, (uint16_t)(SCOPE_Y + 28U), 2U, 1U, COLOR_GRID);
  }
  if ((y0 <= 44U) && (y1 >= 44U)) {
    lcd_fill_rect(x, (uint16_t)(SCOPE_Y + 44U), 2U, 1U, COLOR_GRID);
  }
  if ((y0 <= 60U) && (y1 >= 60U)) {
    lcd_fill_rect(x, (uint16_t)(SCOPE_Y + 60U), 2U, 1U, COLOR_GRID);
  }
}

static void ui_draw_scope(void) {
  uint32_t max_v = 5000UL;
  uint32_t max_i = 1000UL;
  uint16_t count = (g_scope_filled != 0U) ? SCOPE_LEN : g_scope_head;
  uint16_t start = (g_scope_filled != 0U) ? g_scope_head : 0U;
  uint8_t prev_col_yv = 0U;
  uint8_t prev_col_yi = 0U;

  /* Auto-scale Y range */
  for (uint16_t n = 0U; n < count; n++) {
    uint16_t idx = (uint16_t)((start + n) % SCOPE_LEN);
    if ((uint32_t)g_scope_v[idx] > max_v) {
      max_v = (uint32_t)g_scope_v[idx];
    }
    if ((uint32_t)g_scope_i[idx] > max_i) {
      max_i = (uint32_t)g_scope_i[idx];
    }
  }
  max_v = max_v + (max_v / 10UL);
  max_i = max_i + (max_i / 10UL);

  /* Draw background, legend title & gridlines once */
  if (g_scope_bg_ready == 0U) {
    lcd_fill_round_rect(4U, 138U, 312U, 84U, 4U, COLOR_PANEL);
    lcd_draw_round_rect(4U, 138U, 312U, 84U, 4U, COLOR_BORDER);
    lcd_draw_ui_str(120U, SCOPE_Y, "LIVE SCOPE", COLOR_MUTED, COLOR_PANEL);
    lcd_draw_hline(SCOPE_X, (uint16_t)(SCOPE_Y + 28U), SCOPE_W, COLOR_GRID);
    lcd_draw_hline(SCOPE_X, (uint16_t)(SCOPE_Y + 44U), SCOPE_W, COLOR_GRID);
    lcd_draw_hline(SCOPE_X, (uint16_t)(SCOPE_Y + 60U), SCOPE_W, COLOR_GRID);
    for (uint16_t i = 0U; i < SCOPE_LEN; i++) {
      g_prev_yv0[i] = 0xFFU;
      g_prev_yv1[i] = 0xFFU;
      g_prev_yi0[i] = 0xFFU;
      g_prev_yi1[i] = 0xFFU;
    }
    g_last_scope_max_v = 0UL;
    g_last_scope_max_i = 0UL;
    g_scope_bg_ready = 1U;
  }

  /* Update cached Y-axis max-scale labels only when auto-range changes */
  if ((max_v != g_last_scope_max_v) || (max_i != g_last_scope_max_i)) {
    char sbuf[12];
    fmt_tenths(sbuf, (int32_t)((max_v + 50UL) / 100UL), 2U, 'V');
    lcd_draw_ui_str(12U, SCOPE_Y, sbuf, COLOR_CYAN, COLOR_PANEL);
    fmt_tenths(sbuf, (int32_t)((max_i + 50UL) / 100UL), 1U, 'A');
    lcd_draw_ui_str(274U, SCOPE_Y, sbuf, COLOR_GREEN, COLOR_PANEL);
    g_last_scope_max_v = max_v;
    g_last_scope_max_i = max_i;
  }

  /* Active trace maps into y_off = 14..75 (62 px vertical range) with connected spans */
  for (uint16_t n = 0U; n < count; n++) {
    uint16_t col = (uint16_t)(SCOPE_LEN - count + n);
    uint16_t idx = (uint16_t)((start + n) % SCOPE_LEN);
    uint16_t x = (uint16_t)(SCOPE_X + (col * 2U));
    uint8_t yv = (uint8_t)(SCOPE_H - 3U - (((uint32_t)g_scope_v[idx] * (SCOPE_H - 17U)) / max_v));
    uint8_t yi = (uint8_t)(SCOPE_H - 3U - (((uint32_t)g_scope_i[idx] * (SCOPE_H - 17U)) / max_i));
    uint8_t pyv = (n == 0U) ? yv : prev_col_yv;
    uint8_t pyi = (n == 0U) ? yi : prev_col_yi;
    uint8_t nyv0 = (yv < pyv) ? yv : pyv;
    uint8_t nyv1 = (yv > pyv) ? yv : pyv;
    uint8_t nyi0 = (yi < pyi) ? yi : pyi;
    uint8_t nyi1 = (yi > pyi) ? yi : pyi;

    prev_col_yv = yv;
    prev_col_yi = yi;

    if (nyv1 == nyv0) {
      nyv1 = (uint8_t)(nyv0 + 1U);
    }
    if (nyi1 == nyi0) {
      nyi1 = (uint8_t)(nyi0 + 1U);
    }

    if ((g_prev_yv0[col] == nyv0) && (g_prev_yv1[col] == nyv1) &&
        (g_prev_yi0[col] == nyi0) && (g_prev_yi1[col] == nyi1)) {
      continue;
    }

    scope_erase_span(x, g_prev_yi0[col], g_prev_yi1[col]);
    scope_erase_span(x, g_prev_yv0[col], g_prev_yv1[col]);

    lcd_fill_rect(x, (uint16_t)(SCOPE_Y + nyi0), 2U, (uint16_t)(nyi1 - nyi0 + 1U), COLOR_GREEN);
    lcd_fill_rect(x, (uint16_t)(SCOPE_Y + nyv0), 2U, (uint16_t)(nyv1 - nyv0 + 1U), COLOR_CYAN);

    g_prev_yv0[col] = nyv0;
    g_prev_yv1[col] = nyv1;
    g_prev_yi0[col] = nyi0;
    g_prev_yi1[col] = nyi1;
  }
}

static void ui_draw_usb_static(const ui_ctx_t *ctx) {
  const uint8_t de = (ctx->language == 0U) ? 1U : 0U;
  ui_reset_caches();

  lcd_fill_rect(0U, 0U, LCD_WIDTH, LCD_HEIGHT, COLOR_BG);

  /* Header Bar */
  lcd_fill_rect(0U, 0U, LCD_WIDTH, 23U, COLOR_HEADER);
  lcd_draw_hline(0U, 23U, LCD_WIDTH, COLOR_BORDER);
  lcd_draw_hline(0U, 23U, 146U, COLOR_CYAN_DIM);
  lcd_draw_med_str(8U, 4U, (de != 0U) ? "USB-LADER" : "USB CHARGER", COLOR_WHITE, COLOR_HEADER);
  lcd_draw_ui_str(282U, 6U, "v1.1", COLOR_CYAN, COLOR_HEADER);

  /* Upper Left Card: USB Voltage, Total Power & Input Voltage */
  lcd_fill_round_rect(4U, 28U, 186U, 106U, 4U, COLOR_PANEL);
  lcd_draw_round_rect(4U, 28U, 186U, 106U, 4U, COLOR_BORDER);

  lcd_fill_rect(8U, 34U, 3U, 30U, COLOR_CYAN);
  lcd_draw_med_str(128U, 47U, "V", COLOR_CYAN, COLOR_PANEL);
  lcd_draw_ui_str(148U, 36U, "USB", COLOR_MUTED, COLOR_PANEL);

  lcd_draw_hline(10U, 80U, 174U, COLOR_GRID);
  lcd_fill_rect(8U, 87U, 3U, 18U, COLOR_AMBER);
  lcd_draw_ui_str(84U, 91U, (de != 0U) ? "GES" : "TOT", COLOR_MUTED, COLOR_PANEL);
  lcd_draw_ui_str(16U, 114U, "IN:", COLOR_MUTED, COLOR_PANEL);

  /* Upper Right Card: USB-C & USB-A Port Currents */
  lcd_fill_round_rect(194U, 28U, 122U, 106U, 4U, COLOR_PANEL);
  lcd_draw_round_rect(194U, 28U, 122U, 106U, 4U, COLOR_BORDER);

  lcd_fill_rect(198U, 34U, 3U, 38U, COLOR_GREEN);
  lcd_draw_ui_str(205U, 35U, "USB-C", COLOR_GREEN, COLOR_PANEL);

  lcd_draw_hline(200U, 80U, 110U, COLOR_GRID);

  lcd_fill_rect(198U, 86U, 3U, 38U, COLOR_AMBER);
  lcd_draw_ui_str(205U, 87U, "USB-A", COLOR_AMBER, COLOR_PANEL);

  /* Lower Control Card Frame */
  lcd_fill_round_rect(4U, 138U, 312U, 84U, 4U, COLOR_PANEL);
  lcd_draw_round_rect(4U, 138U, 312U, 84U, 4U, COLOR_BORDER);
  lcd_draw_ui_str(12U, 141U,
                  (de != 0U) ? "STEUERUNG (SW3518S)" : "CONTROL (SW3518S)",
                  COLOR_CYAN, COLOR_PANEL);
  lcd_draw_ui_str(206U, 141U,
                  (de != 0U) ? "BACK:Netzteil" : "BACK:PSU     ",
                  COLOR_MUTED, COLOR_PANEL);

  /* Static Footer */
  lcd_fill_rect(0U, 224U, LCD_WIDTH, 16U, COLOR_BG);
  if (de != 0U) {
    draw_keycap(4U,   225U, "UP/DN", 46U, "Zeile");
    draw_keycap(98U,  225U, "L/R",   30U, "Wert");
    draw_keycap(168U, 225U, "OK",    22U, "Reset");
    draw_keycap(238U, 225U, "BACK",  38U, "PSU");
  } else {
    draw_keycap(4U,   225U, "UP/DN", 46U, "Row");
    draw_keycap(86U,  225U, "L/R",   30U, "Value");
    draw_keycap(166U, 225U, "OK",    22U, "Reset");
    draw_keycap(238U, 225U, "BACK",  38U, "PSU");
  }
}

static void ui_draw_usb_live(const ui_ctx_t *ctx) {
  static const char *k_modes[5] = {
    "< AUTO 20V >", "< 5V SAFE > ", "< PD 9V >   ", "< PD 12V >  ", "< PD 20V >  "
  };
  const uint8_t de = (ctx->language == 0U) ? 1U : 0U;
  const sw3518_status_t *u = sw3518_status();
  const ips_state_t *st = ips_protocol_state();
  char buf[16];

  /* Header Protocol Pill (cached) */
  {
    uint8_t phash = (u->detected != 0U) ? (uint8_t)(0x80U | (u->protocol & 0x0FU)) : 0U;
    if (phash != g_prev_usb_proto_hash) {
      const char *pname = (u->detected != 0U) ? sw3518_proto_name(u->protocol) : "NO IC";
      uint8_t plen = ui_str_len(pname);
      uint16_t tw = (uint16_t)(plen * 8U);
      uint16_t px = (uint16_t)(146U + ((tw < 66U) ? ((66U - tw) / 2U) : 0U));
      uint16_t pcol = (u->detected == 0U) ? COLOR_RED
                                          : ((u->protocol > 0U) ? COLOR_GREEN : COLOR_CYAN);
      lcd_fill_round_rect(146U, 4U, 66U, 15U, 3U, COLOR_PANEL_ALT);
      lcd_draw_round_rect(146U, 4U, 66U, 15U, 3U, pcol);
      lcd_draw_ui_str(px, 6U, pname, pcol, COLOR_PANEL_ALT);
      g_prev_usb_proto_hash = phash;
    }
  }

  /* Header PSU Output Badge (cached) */
  {
    uint8_t prot = st->protection;
    uint8_t out_on = st->output_on;
    uint8_t badge = (uint8_t)((prot << 1) | (out_on & 1U));
    if (badge != g_prev_usb_psu_badge) {
      if (prot != 0U) {
        const char *pn = prot_name(prot);
        uint16_t tw = (uint16_t)(ui_str_len(pn) * 8U);
        uint16_t px = (uint16_t)(216U + ((tw < 62U) ? ((62U - tw) / 2U) : 0U));
        lcd_fill_round_rect(216U, 4U, 62U, 15U, 3U, COLOR_RED);
        lcd_draw_ui_str(px, 6U, pn, COLOR_WHITE, COLOR_RED);
      } else if (out_on != 0U) {
        lcd_fill_round_rect(216U, 4U, 62U, 15U, 3U, COLOR_SAFE_OK);
        lcd_draw_ui_str(223U, 6U, "PSU:ON", COLOR_WHITE, COLOR_SAFE_OK);
      } else {
        lcd_fill_round_rect(216U, 4U, 62U, 15U, 3U, COLOR_OFF_BG);
        lcd_draw_round_rect(216U, 4U, 62U, 15U, 3U, COLOR_BORDER);
        lcd_draw_ui_str(219U, 6U, "PSU:OFF", COLOR_MUTED, COLOR_OFF_BG);
      }
      g_prev_usb_psu_badge = badge;
    }
  }

  /* Upper Left Card: Big USB Voltage + Bar */
  fmt_2_2(buf, (int32_t)u->vout_mv, '\0');
  draw_big_diff(18U, 33U, buf, g_prev_usb_v_str, COLOR_CYAN, COLOR_PANEL);
  draw_bar_xy(16U, 69U, 164U, (int32_t)u->vout_mv, 21000L, &g_prev_usb_bar_v,
              COLOR_CYAN, COLOR_CYAN_DIM);

  /* Upper Left Card: Total Power (cached) */
  fmt_tenths(buf, (int32_t)((u->power_mw + 50UL) / 100UL), 2U, 'W');
  if (ui_str_eq(buf, g_prev_usb_p_str) == 0U) {
    lcd_draw_med_str(16U, 87U, buf, COLOR_AMBER, COLOR_PANEL);
    ui_str_copy(g_prev_usb_p_str, buf, (uint8_t)sizeof(g_prev_usb_p_str));
  }

  /* Upper Left Card: SW3518S Input Voltage (cached) */
  fmt_tenths(buf, (int32_t)((u->vin_mv + 50U) / 100U), 2U, 'V');
  if (ui_str_eq(buf, g_prev_usb_vin_str) == 0U) {
    lcd_draw_ui_str(42U, 114U, buf, COLOR_WHITE, COLOR_PANEL);
    ui_str_copy(g_prev_usb_vin_str, buf, (uint8_t)sizeof(g_prev_usb_vin_str));
  }

  /* Upper Left Card: PD Version (cached) */
  {
    uint8_t vhash = (u->detected != 0U) ? (uint8_t)(0x80U | (u->pd_ver & 0x0FU)) : 0U;
    if (vhash != g_prev_usb_pdver_hash) {
      const char *pd_str = "FAST  ";
      uint16_t pd_col = COLOR_CYAN;
      if (u->detected == 0U) {
        pd_str = "NO IC ";
        pd_col = COLOR_RED;
      } else if (u->pd_ver >= 3U) {
        pd_str = "PD 3.0";
      } else if (u->pd_ver == 2U) {
        pd_str = "PD 2.0";
      } else if (u->pd_ver == 1U) {
        pd_str = "PD 1.0";
      }
      lcd_draw_ui_str(112U, 114U, pd_str, pd_col, COLOR_PANEL);
      g_prev_usb_pdver_hash = vhash;
    }
  }

  /* Upper Right Card: USB-C */
  {
    uint8_t c_on = ((u->port_mask & 1U) != 0U) ? 1U : 0U;
    uint8_t c_hash = (uint8_t)(c_on | (uint8_t)((de & 1U) << 1));
    uint8_t c_changed = (c_hash != g_prev_usb_c_act) ? 1U : 0U;
    if (c_changed != 0U) {
      lcd_fill_round_rect(264U, 34U, 46U, 13U, 2U, (c_on != 0U) ? COLOR_SEL_GREEN : COLOR_PANEL_ALT);
      lcd_draw_round_rect(264U, 34U, 46U, 13U, 2U, (c_on != 0U) ? COLOR_GREEN : COLOR_BORDER);
      if (c_on != 0U) {
        lcd_draw_ui_str((de != 0U) ? 267U : 271U, 35U, (de != 0U) ? "AKTIV" : "LIVE",
                        COLOR_GREEN, COLOR_SEL_GREEN);
      } else {
        lcd_draw_ui_str(271U, 35U, "IDLE", COLOR_MUTED, COLOR_PANEL_ALT);
      }
      g_prev_usb_c_act = c_hash;
    }
    fmt_1_2_aligned(buf, (int32_t)u->iout_c_ma, 'A');
    if ((c_changed != 0U) || (ui_str_eq(buf, g_prev_usb_ic_str) == 0U)) {
      lcd_draw_med_str(205U, 50U, buf, (c_on != 0U) ? COLOR_GREEN : COLOR_WHITE, COLOR_PANEL);
      ui_str_copy(g_prev_usb_ic_str, buf, (uint8_t)sizeof(g_prev_usb_ic_str));
    }
    draw_bar_xy(205U, 71U, 104U, (int32_t)u->iout_c_ma, 3000L, &g_prev_usb_bar_c,
                COLOR_GREEN, COLOR_GREEN_DIM);
  }

  /* Upper Right Card: USB-A */
  {
    uint8_t a_on = ((u->port_mask & 2U) != 0U) ? 1U : 0U;
    uint8_t a_hash = (uint8_t)(a_on | (uint8_t)((de & 1U) << 1));
    uint8_t a_changed = (a_hash != g_prev_usb_a_act) ? 1U : 0U;
    if (a_changed != 0U) {
      lcd_fill_round_rect(264U, 86U, 46U, 13U, 2U, COLOR_PANEL_ALT);
      lcd_draw_round_rect(264U, 86U, 46U, 13U, 2U, (a_on != 0U) ? COLOR_AMBER : COLOR_BORDER);
      if (a_on != 0U) {
        lcd_draw_ui_str((de != 0U) ? 267U : 271U, 87U, (de != 0U) ? "AKTIV" : "LIVE",
                        COLOR_AMBER, COLOR_PANEL_ALT);
      } else {
        lcd_draw_ui_str(271U, 87U, "IDLE", COLOR_MUTED, COLOR_PANEL_ALT);
      }
      g_prev_usb_a_act = a_hash;
    }
    fmt_1_2_aligned(buf, (int32_t)u->iout_a_ma, 'A');
    if ((a_changed != 0U) || (ui_str_eq(buf, g_prev_usb_ia_str) == 0U)) {
      lcd_draw_med_str(205U, 102U, buf, (a_on != 0U) ? COLOR_AMBER : COLOR_WHITE, COLOR_PANEL);
      ui_str_copy(g_prev_usb_ia_str, buf, (uint8_t)sizeof(g_prev_usb_ia_str));
    }
    draw_bar_xy(205U, 123U, 104U, (int32_t)u->iout_a_ma, 3000L, &g_prev_usb_bar_a,
                COLOR_AMBER, COLOR_AMBER_DIM);
  }

  /* Lower Control Card: Per-row differential cache (0 redraws on telemetry poll) */
  for (uint8_t row = 0U; row < 3U; row++) {
    uint8_t sel = (ctx->usb_cursor == row) ? 1U : 0U;
    uint32_t rhash = ((uint32_t)sel << 24) | ((uint32_t)de << 25);
    uint16_t y = (uint16_t)(158U + (row * 20U));
    uint16_t bg;
    uint16_t fg;

    if (row == 0U) {
      rhash |= (uint32_t)(u->cfg_mode & 0xFFU);
    } else if (row == 1U) {
      rhash |= (uint32_t)(u->cfg_max_ma & 0xFFFFU);
    }

    if (rhash == g_prev_usb_row_hash[row]) {
      continue;
    }
    g_prev_usb_row_hash[row] = rhash;

    bg = (sel != 0U) ? COLOR_SEL_BG : COLOR_PANEL;
    fg = (sel != 0U) ? COLOR_WHITE : COLOR_MUTED;

    lcd_fill_round_rect(10U, y, 300U, 18U, 3U, bg);
    if (sel != 0U) {
      lcd_fill_rect(11U, (uint16_t)(y + 2U), 3U, 14U, COLOR_CYAN);
    }

    if (row == 0U) {
      lcd_draw_ui_str(20U, (uint16_t)(y + 3U), (de != 0U) ? "Lade-Modus" : "Charge Mode", fg, bg);
      lcd_draw_ui_str(180U, (uint16_t)(y + 3U), k_modes[u->cfg_mode % 5U],
                      (sel != 0U) ? COLOR_AMBER : COLOR_WHITE, bg);
    } else if (row == 1U) {
      char ibuf[12];
      char mbuf[12];
      fmt_1_2_aligned(ibuf, (int32_t)u->cfg_max_ma, 'A');
      mbuf[0] = '<';
      mbuf[1] = ' ';
      mbuf[2] = ibuf[1];
      mbuf[3] = ibuf[2];
      mbuf[4] = ibuf[3];
      mbuf[5] = ibuf[4];
      mbuf[6] = ibuf[5];
      mbuf[7] = ' ';
      mbuf[8] = '>';
      mbuf[9] = '\0';
      lcd_draw_ui_str(20U, (uint16_t)(y + 3U), (de != 0U) ? "Max. Strom" : "Max Current", fg, bg);
      lcd_draw_ui_str(180U, (uint16_t)(y + 3U), mbuf,
                      (sel != 0U) ? COLOR_AMBER : COLOR_WHITE, bg);
    } else {
      lcd_draw_ui_str(20U, (uint16_t)(y + 3U), "PD Reset", fg, bg);
      lcd_draw_ui_str(160U, (uint16_t)(y + 3U),
                      (de != 0U) ? "[OK = NEU START]" : "[OK = RENEGOTIATE]",
                      (sel != 0U) ? COLOR_AMBER : COLOR_WHITE, bg);
    }
  }
}

void ui_draw_static(const ui_ctx_t *ctx) {
  if ((ctx != 0) && (ctx->view_mode == UI_VIEW_USB)) {
    ui_draw_usb_static(ctx);
    return;
  }
  ui_reset_caches();

  lcd_fill_rect(0U, 0U, LCD_WIDTH, LCD_HEIGHT, COLOR_BG);

  /* Header Bar */
  lcd_fill_rect(0U, 0U, LCD_WIDTH, 23U, COLOR_HEADER);
  lcd_draw_hline(0U, 23U, LCD_WIDTH, COLOR_BORDER);
  lcd_draw_hline(0U, 23U, 146U, COLOR_CYAN_DIM);
  lcd_draw_med_str(8U, 4U, "OpenIPS3608", COLOR_WHITE, COLOR_HEADER);
  lcd_draw_ui_str(152U, 6U, "IN ", COLOR_MUTED, COLOR_HEADER);
  lcd_draw_ui_str(278U, 6U, "v1.1", COLOR_CYAN, COLOR_HEADER);

  /* Left Telemetry Card */
  lcd_fill_round_rect(4U, 28U, 186U, 106U, 4U, COLOR_PANEL);
  lcd_draw_round_rect(4U, 28U, 186U, 106U, 4U, COLOR_BORDER);

  lcd_fill_rect(8U, 34U, 3U, 30U, COLOR_CYAN);
  lcd_draw_med_str(128U, 47U, "V", COLOR_CYAN, COLOR_PANEL);
  lcd_draw_ui_str(148U, 36U, "OUT", COLOR_MUTED, COLOR_PANEL);

  lcd_fill_rect(8U, 74U, 3U, 30U, COLOR_GREEN);
  lcd_draw_med_str(128U, 87U, "A", COLOR_GREEN, COLOR_PANEL);
  lcd_draw_ui_str(148U, 76U, "CUR", COLOR_MUTED, COLOR_PANEL);

  lcd_draw_hline(10U, 113U, 174U, COLOR_GRID);
  lcd_fill_rect(8U, 117U, 3U, 13U, COLOR_AMBER);

  /* Right Control Card */
  lcd_fill_round_rect(194U, 28U, 122U, 106U, 4U, COLOR_PANEL);
  lcd_draw_round_rect(194U, 28U, 122U, 106U, 4U, COLOR_BORDER);

  /* Lower Card Frame (Scope / Menu / Pulser) */
  lcd_fill_round_rect(4U, 138U, 312U, 84U, 4U, COLOR_PANEL);
  lcd_draw_round_rect(4U, 138U, 312U, 84U, 4U, COLOR_BORDER);

  /* Footer background */
  lcd_fill_rect(0U, 224U, LCD_WIDTH, 16U, COLOR_BG);
}

void ui_draw_live(const telemetry_t *tel, ui_ctx_t *ctx) {
  static const char *k_step_lbl[3] = {"ST:1.00", "ST:0.10", "ST:0.01"};
  static const uint16_t k_cursor_x[3] = {265U, 281U, 289U};
  char buf[16];
  const ips_state_t *st;
  int32_t vset_mv;
  int32_t iset_ma;
  uint8_t usb_cfg;
  uint8_t out_on;
  uint8_t prot;
  uint8_t pls_run;
  uint8_t step_i;

  if (ctx->view_mode == UI_VIEW_USB) {
    ui_draw_usb_live(ctx);
    ctx->panel_dirty = 0U;
    return;
  }

  st = ips_protocol_state();
  vset_mv = ips_protocol_target_v_mv();
  iset_ma = ips_protocol_target_a_ma();
  usb_cfg = usb_cdc_is_configured();
  out_on = st->output_on;
  prot = st->protection;
  pls_run = pulser_is_running();
  step_i = (uint8_t)(ctx->step_idx % 3U);

  /* Header IN voltage (cached) */
  fmt_tenths(buf, (tel->vin_mv + 50L) / 100L, 2U, 'V');
  if (ui_str_eq(buf, g_prev_vin_str) == 0U) {
    lcd_draw_ui_str(176U, 6U, buf, COLOR_AMBER, COLOR_HEADER);
    ui_str_copy(g_prev_vin_str, buf, (uint8_t)sizeof(g_prev_vin_str));
  }

  /* Header link pill (cached) */
  {
    uint8_t link = (st->connected != 0U) ? 2U : ((usb_cfg != 0U) ? 1U : 0U);
    if (link != g_prev_link) {
      lcd_fill_round_rect(224U, 4U, 36U, 15U, 3U, COLOR_PANEL_ALT);
      lcd_draw_round_rect(224U, 4U, 36U, 15U, 3U,
                          (link == 2U) ? COLOR_GREEN : ((link == 1U) ? COLOR_CYAN : COLOR_BORDER));
      lcd_draw_ui_str(230U, 6U,
                      (link == 2U) ? "PC " : ((link == 1U) ? "USB" : "---"),
                      (link == 2U) ? COLOR_GREEN : ((link == 1U) ? COLOR_CYAN : COLOR_MUTED),
                      COLOR_PANEL_ALT);
      g_prev_link = link;
    }
  }

  /* Left Card: Big AA digits, bars, Power & Temp (standby zeroing when OFF) */
  {
    int32_t disp_v = ((out_on == 0U) && (tel->vout_mv < 250L)) ? 0L : tel->vout_mv;
    int32_t disp_i = ((out_on == 0U) && (tel->iout_ma < 15L)) ? 0L : tel->iout_ma;
    int32_t disp_p = ((out_on == 0U) && (disp_v == 0L)) ? 0L : tel->power_mw;
    uint8_t t_hot = (tel->temp_dc >= 550L) ? 1U : 0U;

    fmt_2_2(buf, disp_v, '\0');
    draw_big_diff(18U, 33U, buf, g_prev_v_str, COLOR_CYAN, COLOR_PANEL);
    draw_bar(67U, disp_v, 36000L, &g_prev_bar_v, COLOR_CYAN, COLOR_CYAN_DIM);

    fmt_1_2_aligned(buf, disp_i, '\0');
    draw_big_diff(18U, 73U, buf, g_prev_i_str, COLOR_GREEN, COLOR_PANEL);
    draw_bar(107U, disp_i, 8200L, &g_prev_bar_i, COLOR_GREEN, COLOR_GREEN_DIM);

    fmt_tenths(buf, (disp_p + 50L) / 100L, 3U, 'W');
    if (ui_str_eq(buf, g_prev_p_str) == 0U) {
      lcd_draw_med_str(16U, 116U, buf, COLOR_AMBER, COLOR_PANEL);
      ui_str_copy(g_prev_p_str, buf, (uint8_t)sizeof(g_prev_p_str));
    }

    fmt_temp_deg(buf, tel->temp_dc);
    if ((ui_str_eq(buf, g_prev_t_str) == 0U) || (t_hot != g_prev_t_hot)) {
      lcd_draw_med_str(108U, 116U, buf, (t_hot != 0U) ? COLOR_AMBER : COLOR_WHITE, COLOR_PANEL);
      ui_str_copy(g_prev_t_str, buf, (uint8_t)sizeof(g_prev_t_str));
      g_prev_t_hot = t_hot;
    }
  }

  /* Right Card: Status Pill (cached) */
  {
    uint8_t badge = (uint8_t)((prot << 1) | (out_on & 1U));
    if (badge != g_last_badge) {
      if (prot != 0U) {
        const char *pn = prot_name(prot);
        lcd_fill_round_rect(200U, 33U, 110U, 24U, 4U, COLOR_RED);
        lcd_draw_med_str(237U, 37U, pn, COLOR_WHITE, COLOR_RED);
      } else if (out_on != 0U) {
        lcd_fill_round_rect(200U, 33U, 110U, 24U, 4U, COLOR_SAFE_OK);
        lcd_fill_round_rect(218U, 41U, 8U, 8U, 2U, COLOR_WHITE);
        lcd_draw_med_str(246U, 37U, "ON", COLOR_WHITE, COLOR_SAFE_OK);
      } else {
        lcd_fill_round_rect(200U, 33U, 110U, 24U, 4U, COLOR_OFF_BG);
        lcd_draw_round_rect(200U, 33U, 110U, 24U, 4U, COLOR_BORDER);
        lcd_draw_med_str(237U, 37U, "OFF", COLOR_AMBER, COLOR_OFF_BG);
      }
      g_last_badge = badge;
    }
  }

  /* Right Card: Mode & State Micro-Pills (cached) */
  {
    uint8_t src = (pls_run != 0U) ? 3U : ((st->connected != 0U) ? 2U : ((usb_cfg != 0U) ? 1U : 0U));
    uint8_t mhash = (uint8_t)((st->mode_cv != 0U ? 1U : 0U) | (src << 1));
    if (mhash != g_last_mode_hash) {
      uint16_t mcol = (st->mode_cv != 0U) ? COLOR_CYAN : COLOR_AMBER;
      const char *slbl = "LOCAL";
      uint16_t scol = COLOR_MUTED;
      uint16_t sbdr = COLOR_BORDER;
      uint16_t sx = 259U;

      lcd_fill_round_rect(200U, 61U, 44U, 15U, 3U, COLOR_PANEL_ALT);
      lcd_draw_round_rect(200U, 61U, 44U, 15U, 3U, mcol);
      lcd_draw_ui_str(214U, 63U, (st->mode_cv != 0U) ? "CV" : "CC", mcol, COLOR_PANEL_ALT);

      if (src == 3U) {
        slbl = "PULSER";
        scol = COLOR_AMBER;
        sbdr = COLOR_AMBER;
        sx = 255U;
      } else if (src == 2U) {
        slbl = "PC";
        scol = COLOR_GREEN;
        sbdr = COLOR_GREEN;
        sx = 271U;
      } else if (src == 1U) {
        slbl = "USB";
        scol = COLOR_CYAN;
        sbdr = COLOR_CYAN;
        sx = 267U;
      }
      lcd_fill_round_rect(248U, 61U, 62U, 15U, 3U, COLOR_PANEL_ALT);
      lcd_draw_round_rect(248U, 61U, 62U, 15U, 3U, sbdr);
      lcd_draw_ui_str(sx, 63U, slbl, scol, COLOR_PANEL_ALT);
      g_last_mode_hash = mhash;
    }
  }

  /* Right Card: U-SET row with active highlight + digit cursor (cached) */
  {
    uint8_t act = (ctx->active_field == 0U) ? 1U : 0U;
    uint32_t uhash = ((uint32_t)(vset_mv & 0xFFFFFUL)) |
                     ((uint32_t)act << 20) |
                     ((uint32_t)step_i << 21);
    if (uhash != g_last_uset_hash) {
      uint16_t rbg = (act != 0U) ? COLOR_SEL_BG : COLOR_PANEL;
      fmt_2_2(buf, vset_mv, 'V');
      lcd_fill_round_rect(199U, 80U, 112U, 17U, 3U, rbg);
      if (act != 0U) {
        lcd_fill_rect(200U, 82U, 2U, 13U, COLOR_CYAN);
      }
      lcd_draw_ui_str(205U, 82U, "V-SET", (act != 0U) ? COLOR_CYAN : COLOR_MUTED, rbg);
      lcd_draw_ui_str(257U, 82U, buf, (act != 0U) ? COLOR_CYAN : COLOR_WHITE, rbg);
      if (act != 0U) {
        lcd_fill_rect(k_cursor_x[step_i], 94U, 8U, 2U, COLOR_CYAN);
      }
      g_last_uset_hash = uhash;
    }
  }

  /* Right Card: I-SET row with active highlight + digit cursor (cached) */
  {
    uint8_t act = (ctx->active_field == 1U) ? 1U : 0U;
    uint32_t ihash = ((uint32_t)(iset_ma & 0xFFFFFUL)) |
                     ((uint32_t)act << 20) |
                     ((uint32_t)step_i << 21);
    if (ihash != g_last_iset_hash) {
      uint16_t rbg = (act != 0U) ? COLOR_SEL_GREEN : COLOR_PANEL;
      fmt_1_2_aligned(buf, iset_ma, 'A');
      lcd_fill_round_rect(199U, 99U, 112U, 17U, 3U, rbg);
      if (act != 0U) {
        lcd_fill_rect(200U, 101U, 2U, 13U, COLOR_GREEN);
      }
      lcd_draw_ui_str(205U, 101U, "A-SET", (act != 0U) ? COLOR_GREEN : COLOR_MUTED, rbg);
      lcd_draw_ui_str(257U, 101U, buf, (act != 0U) ? COLOR_GREEN : COLOR_WHITE, rbg);
      if (act != 0U) {
        lcd_fill_rect(k_cursor_x[step_i], 113U, 8U, 2U, COLOR_GREEN);
      }
      g_last_iset_hash = ihash;
    }
  }

  /* Right Card: Step & Buzzer row (cached) */
  {
    uint8_t ohash = (uint8_t)((step_i << 1) | (st->buzzer != 0U ? 1U : 0U));
    if (ohash != g_last_opt_hash) {
      lcd_draw_ui_str(201U, 120U, k_step_lbl[step_i], COLOR_AMBER, COLOR_PANEL);
      lcd_draw_ui_str(277U, 120U, (st->buzzer != 0U) ? "BEEP" : "MUTE", COLOR_MUTED, COLOR_PANEL);
      g_last_opt_hash = ohash;
    }
  }

  /* Lower Panel: Anti-flicker — Menu & Pulser redraw ONLY when panel_dirty is set */
  if (ctx->view_mode == UI_VIEW_SCOPE) {
    if ((g_scope_tick & 1U) == 0U) {
      ui_draw_scope();
    }
  } else if (ctx->view_mode == UI_VIEW_MENU) {
    if (ctx->panel_dirty != 0U) {
      ui_draw_menu(ctx);
      ctx->panel_dirty = 0U;
    }
  } else if (ctx->view_mode == UI_VIEW_PULSER) {
    if (ctx->panel_dirty != 0U) {
      ui_draw_pulser(ctx);
      ctx->panel_dirty = 0U;
    }
  }

  /* Footer: diagnostics or keycap pills */
  if (ctx->diag_enabled != 0U) {
    uint8_t flt = buck_hw_fault_mask();
    if (g_last_footer_mode != 2U) {
      lcd_fill_rect(0U, 224U, LCD_WIDTH, 16U, COLOR_BG);
      g_last_footer_mode = 2U;
    }
    lcd_draw_string(4U, 228U, "P:", COLOR_MUTED, COLOR_BG, 1U);
    fmt_u32_fixed(buf, buck_last_ccr1() % 100000UL, 5U);
    lcd_draw_string(16U, 228U, buf, COLOR_CYAN, COLOR_BG, 1U);
    lcd_draw_string(48U, 228U, "/", COLOR_MUTED, COLOR_BG, 1U);
    fmt_u32_fixed(buf, buck_last_ccr2() % 100000UL, 5U);
    lcd_draw_string(56U, 228U, buf, COLOR_GREEN, COLOR_BG, 1U);

    lcd_draw_string(96U, 228U, "T:", COLOR_MUTED, COLOR_BG, 1U);
    fmt_signed_4(buf, buck_last_trim());
    lcd_draw_string(108U, 228U, buf, COLOR_WHITE, COLOR_BG, 1U);

    lcd_draw_string(142U, 228U, "F:", COLOR_MUTED, COLOR_BG, 1U);
    buf[0] = ((flt & HW_FLT_OVP_BIT) != 0U) ? 'O' : '-';
    buf[1] = ((flt & HW_FLT_OCP_BIT) != 0U) ? 'C' : '-';
    buf[2] = ((flt & HW_FLT_SCP_BIT) != 0U) ? 'S' : '-';
    buf[3] = '\0';
    lcd_draw_string(154U, 228U, buf, (flt != 0U) ? COLOR_AMBER : COLOR_GREEN, COLOR_BG, 1U);

    lcd_draw_string(186U, 228U, "USB:", COLOR_MUTED, COLOR_BG, 1U);
    fmt_u32_fixed(buf, st->rx_packets % 1000UL, 3U);
    lcd_draw_string(212U, 228U, buf, COLOR_GREEN, COLOR_BG, 1U);
    lcd_draw_string(232U, 228U, "/", COLOR_MUTED, COLOR_BG, 1U);
    fmt_u32_fixed(buf, st->tx_packets % 1000UL, 3U);
    lcd_draw_string(240U, 228U, buf, COLOR_CYAN, COLOR_BG, 1U);
    lcd_draw_string(270U, 228U, "BACK:M", COLOR_AMBER, COLOR_BG, 1U);
  } else {
    uint8_t fmode = (ctx->language == 0U) ? 0U : 1U;
    if (fmode != g_last_footer_mode) {
      lcd_fill_rect(0U, 224U, LCD_WIDTH, 16U, COLOR_BG);
      if (fmode == 0U) {
        draw_keycap(4U,   225U, "RUN",  30U, "Ein/Aus");
        draw_keycap(98U,  225U, "V/A",  30U, "Feld");
        draw_keycap(168U, 225U, "BACK", 38U, "Menue");
        draw_keycap(254U, 225U, "2s",   22U, "BOOT");
      } else {
        draw_keycap(4U,   225U, "RUN",  30U, "On/Off");
        draw_keycap(94U,  225U, "V/A",  30U, "Field");
        draw_keycap(174U, 225U, "BACK", 38U, "Menu");
        draw_keycap(256U, 225U, "2s",   22U, "BOOT");
      }
      g_last_footer_mode = fmode;
    }
  }
}

void ui_draw_menu(const ui_ctx_t *ctx) {
  const uint8_t de = (ctx->language == 0U) ? 1U : 0U;
  const ips_state_t *st = ips_protocol_state();
  char preset_lbl[4];

  preset_lbl[0] = 'M';
  preset_lbl[1] = (char)('1' + (ctx->preset_slot % 6U));
  preset_lbl[2] = '\0';

  lcd_fill_round_rect(4U, 138U, 312U, 84U, 4U, COLOR_PANEL);
  lcd_draw_round_rect(4U, 138U, 312U, 84U, 4U, COLOR_CYAN);

  lcd_draw_ui_str(12U, 141U, (de != 0U) ? "EINSTELLUNGEN" : "SETTINGS", COLOR_CYAN, COLOR_PANEL);
  lcd_draw_ui_str(212U, 141U, (de != 0U) ? "BACK:Zurueck" : "BACK:Exit   ", COLOR_MUTED, COLOR_PANEL);

  {
    uint8_t top = (ctx->menu_cursor >= 6U) ? 1U : 0U;
    for (uint8_t slot = 0U; slot < 6U; slot++) {
      uint8_t row = (uint8_t)(top + slot);
      uint16_t y = (uint16_t)(154U + (slot * 11U));
      uint8_t sel = (ctx->menu_cursor == row) ? 1U : 0U;
      uint16_t bg = (sel != 0U) ? COLOR_SEL_BG : COLOR_PANEL;
      uint16_t fg = (sel != 0U) ? COLOR_WHITE : COLOR_MUTED;
      const char *lbl = "";
      const char *val = "";

      lcd_fill_round_rect(10U, y, 300U, 11U, 2U, bg);
      if (sel != 0U) {
        lcd_fill_rect(11U, (uint16_t)(y + 1U), 2U, 9U, COLOR_CYAN);
      }

      switch (row) {
        case 0U:
          lbl = "Pulser";
          val = (de != 0U) ? "[OK=OEFFNEN]" : "[OK=OPEN]";
          break;
        case 1U:
          lbl = (de != 0U) ? "USB-Lader" : "USB Charger";
          val = (de != 0U) ? "[OK=OEFFNEN]" : "[OK=OPEN]";
          break;
        case 2U:
          lbl = (de != 0U) ? "Sprache" : "Language";
          val = (de != 0U) ? "< DE >" : "< EN >";
          break;
        case 3U:
          lbl = "Buzzer";
          val = (st->buzzer != 0U) ? ((de != 0U) ? "< EIN >" : "< ON >")
                                   : ((de != 0U) ? "< AUS >" : "< OFF >");
          break;
        case 4U:
          lbl = (de != 0U) ? "Preset laden" : "Load Preset";
          val = preset_lbl;
          break;
        case 5U:
          lbl = (de != 0U) ? "Diagnose-Zeile" : "Diagnostics";
          val = (ctx->diag_enabled != 0U) ? ((de != 0U) ? "< EIN >" : "< ON >")
                                          : ((de != 0U) ? "< AUS >" : "< OFF >");
          break;
        default:
          lbl = "USB-Bootloader";
          val = (de != 0U) ? "[OK=START]" : "[OK=ENTER]";
          break;
      }

      lcd_draw_ui_str(20U, y, lbl, fg, bg);
      lcd_draw_ui_str(208U, y, val, (sel != 0U) ? COLOR_AMBER : COLOR_WHITE, bg);
    }
  }
}

void ui_draw_pulser(const ui_ctx_t *ctx) {
  const uint8_t de = (ctx->language == 0U) ? 1U : 0U;
  const pulser_cfg_t *pc = pulser_config();
  uint8_t running = pulser_is_running();
  char vbuf[16];
  char abuf[16];
  char rbuf[16];
  char fbuf[16];

  fmt_2_2(vbuf, pc->v_mv, 'V');
  fmt_1_2_aligned(abuf, pc->a_ma, 'A');
  fmt_tenths(rbuf, (int32_t)(pc->rise_ms / 100UL), 2U, 's');
  fmt_tenths(fbuf, (int32_t)(pc->fall_ms / 100UL), 2U, 's');

  lcd_fill_round_rect(4U, 138U, 312U, 84U, 4U, COLOR_PANEL);
  lcd_draw_round_rect(4U, 138U, 312U, 84U, 4U, (running != 0U) ? COLOR_AMBER : COLOR_GREEN);

  lcd_draw_ui_str(12U, 141U, "PULSER", COLOR_CYAN, COLOR_PANEL);
  if (running != 0U) {
    lcd_fill_round_rect(70U, 140U, 46U, 13U, 2U, COLOR_AMBER);
    lcd_draw_ui_str(73U, 141U, (de != 0U) ? "AKTIV" : " RUN ", COLOR_BG, COLOR_AMBER);
  }
  lcd_draw_ui_str(140U, 141U, "RUN:Start  BACK:Scope", COLOR_MUTED, COLOR_PANEL);

  for (uint8_t row = 0U; row < 6U; row++) {
    uint16_t y = (uint16_t)(154U + (row * 11U));
    uint8_t sel = (ctx->pulser_cursor == row) ? 1U : 0U;
    uint16_t bg = (sel != 0U) ? COLOR_SEL_BG : COLOR_PANEL;
    uint16_t fg = (sel != 0U) ? COLOR_WHITE : COLOR_MUTED;
    const char *lbl = "";
    const char *val = "";

    lcd_fill_round_rect(10U, y, 300U, 11U, 2U, bg);
    if (sel != 0U) {
      lcd_fill_rect(11U, (uint16_t)(y + 1U), 2U, 9U, (running != 0U) ? COLOR_AMBER : COLOR_GREEN);
    }

    switch (row) {
      case 0U:
        lbl = (de != 0U) ? "Wellenform" : "Waveform";
        val = (pc->waveform == 0U)
                ? ((de != 0U) ? "< RAMPE >" : "< RAMP >")
                : ((de != 0U) ? "< RECHTECK >" : "< SQUARE >");
        break;
      case 1U:
        lbl = (de != 0U) ? "Spannung" : "Voltage";
        val = vbuf;
        break;
      case 2U:
        lbl = (de != 0U) ? "Strom" : "Current";
        val = abuf;
        break;
      case 3U:
        lbl = (de != 0U) ? "Anstieg / Puls" : "Rise / Pulse";
        val = rbuf;
        break;
      case 4U:
        lbl = (de != 0U) ? "Abfall / Pause" : "Fall / Pause";
        val = fbuf;
        break;
      default:
        lbl = (de != 0U) ? "Signalton" : "Pulse Beep";
        val = (pc->beep != 0U) ? ((de != 0U) ? "< EIN >" : "< ON >")
                               : ((de != 0U) ? "< AUS >" : "< OFF >");
        break;
    }

    lcd_draw_ui_str(20U, y, lbl, fg, bg);
    lcd_draw_ui_str(208U, y, val, (sel != 0U) ? COLOR_AMBER : COLOR_WHITE, bg);
  }
}
