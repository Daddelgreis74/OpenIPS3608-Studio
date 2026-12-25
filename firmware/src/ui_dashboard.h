#ifndef UI_DASHBOARD_H
#define UI_DASHBOARD_H

#include <stdint.h>
#include "telemetry.h"

#define UI_VIEW_SCOPE   0U
#define UI_VIEW_MENU    1U
#define UI_VIEW_PULSER  2U
#define UI_VIEW_USB     3U

typedef struct {
  uint8_t language;      /* 0 = DE, 1 = EN */
  uint8_t active_field;  /* 0 = U-SET, 1 = I-SET */
  uint8_t step_idx;      /* 0 = 1.00, 1 = 0.10, 2 = 0.01 */
  uint8_t settings_ok;
  uint8_t diag_enabled;
  uint8_t view_mode;     /* 0 = Scope, 1 = Menu, 2 = Pulser, 3 = USB Charger */
  uint8_t panel_dirty;   /* 1 = redraw Menu/Pulser/USB panel once */
  uint8_t menu_cursor;   /* 0..6 */
  uint8_t pulser_cursor; /* 0..4 */
  uint8_t usb_cursor;    /* 0..2 */
  uint8_t preset_slot;   /* 0..5 -> M1..M6 */
  uint8_t raw_keys;
  uint8_t last_key;
} ui_ctx_t;

void ui_init(void);
void ui_scope_push(int32_t vout_mv, int32_t iout_ma);
void ui_draw_static(const ui_ctx_t *ctx);
void ui_draw_live(const telemetry_t *tel, ui_ctx_t *ctx);
void ui_draw_menu(const ui_ctx_t *ctx);
void ui_draw_pulser(const ui_ctx_t *ctx);
void ui_draw_usb(const ui_ctx_t *ctx);

#endif /* UI_DASHBOARD_H */
