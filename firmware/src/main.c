#include "board_ips3608.h"
#include "system_at32f415.h"
#include "lcd_st7789.h"
#include "adc_monitor.h"
#include "telemetry.h"
#include "input_ctrl.h"
#include "buck_ctrl.h"
#include "flash_store.h"
#include "pulser.h"
#include "sw3518.h"
#include "ui_dashboard.h"
#include "usart_diag.h"
#include "usb_cdc.h"
#include "ips_protocol.h"

/* Verified front-panel key bitmasks (K1..K8 -> bits 0..7) */
#define KEY_UP_BIT          (1U << 0) /* K1: PB3 */
#define KEY_DOWN_BIT        (1U << 1) /* K2: PB5 */
#define KEY_LEFT_BIT        (1U << 2) /* K3: PC12 */
#define KEY_RIGHT_BIT       (1U << 3) /* K4: PC13 */
#define KEY_VA_BIT          (1U << 4) /* K5: PB4 */
#define KEY_RUN_STOP_BIT    (1U << 5) /* K6: PC15 */
#define KEY_BACK_BIT        (1U << 6) /* K7: PC14 */
#define KEY_ENC_BIT         (1U << 7) /* K8: PC9 */

static uint8_t check_protections(const telemetry_t *tel) {
  if (ips_protocol_output_on() == 0U) {
    return 0U;
  }
  if (tel->vout_mv > ips_protocol_ovp_mv()) {
    return 1U;
  }
  if (tel->iout_ma > ips_protocol_ocp_ma()) {
    return 2U;
  }
  if (tel->power_mw > ips_protocol_opp_mw()) {
    return 3U;
  }
  if (tel->temp_dc > ips_protocol_otp_dc()) {
    return 4U;
  }
  {
    int32_t lvp = ips_protocol_lvp_mv();
    if ((lvp > 0L) && (tel->vin_mv < lvp)) {
      return 5U;
    }
  }
  return 0U;
}

static void handle_menu_action(ui_ctx_t *ui, int8_t dir, uint8_t activate,
                               uint8_t *save_pending, uint32_t *save_due_ms, uint32_t now) {
  switch (ui->menu_cursor) {
    case 0U: /* Open Pulser screen */
      if (activate != 0U) {
        ui->view_mode = UI_VIEW_PULSER;
        ui->panel_dirty = 1U;
      }
      break;
    case 1U: /* Open USB Charger screen */
      if (activate != 0U) {
        ui->view_mode = UI_VIEW_USB;
        ui_draw_static(ui);
      }
      break;
    case 2U: /* Language DE / EN */
      if ((dir != 0) || (activate != 0U)) {
        ui->language ^= 1U;
        ui->panel_dirty = 1U;
        *save_pending = 1U;
        *save_due_ms = now + 1500UL;
      }
      break;
    case 3U: /* Buzzer ON / OFF */
      if ((dir != 0) || (activate != 0U)) {
        ips_protocol_set_buzzer(ips_protocol_buzzer() ^ 1U);
        ui->panel_dirty = 1U;
        *save_pending = 1U;
        *save_due_ms = now + 1500UL;
      }
      break;
    case 4U: /* Preset M1..M6 */
      if (dir > 0) {
        ui->preset_slot = (uint8_t)((ui->preset_slot + 1U) % 6U);
        ui->panel_dirty = 1U;
      } else if (dir < 0) {
        ui->preset_slot = (ui->preset_slot > 0U) ? (uint8_t)(ui->preset_slot - 1U) : 5U;
        ui->panel_dirty = 1U;
      }
      if (activate != 0U) {
        ips_protocol_load_preset(ui->preset_slot);
        ui->view_mode = UI_VIEW_SCOPE;
        ui_draw_static(ui);
        *save_pending = 1U;
        *save_due_ms = now + 1500UL;
      }
      break;
    case 5U: /* Diagnostics footer ON / OFF */
      if ((dir != 0) || (activate != 0U)) {
        ui->diag_enabled ^= 1U;
        ui->panel_dirty = 1U;
        lcd_fill_rect(0U, 222U, LCD_WIDTH, 18U, COLOR_BG);
      }
      break;
    case 6U: /* USB-Bootloader */
      if (activate != 0U) {
        system_reboot_bootloader();
      }
      break;
    default:
      break;
  }
}

static void handle_usb_action(ui_ctx_t *ui, int8_t dir, uint8_t activate,
                              uint8_t *save_pending, uint32_t *save_due_ms, uint32_t now) {
  const sw3518_status_t *u = sw3518_status();
  if (ui->usb_cursor == 0U && dir != 0) {
    int32_t m = (int32_t)u->cfg_mode + ((dir > 0) ? 1L : -1L);
    if (m < 0L) {
      m = 4L;
    } else if (m > 4L) {
      m = 0L;
    }
    sw3518_apply_config((uint8_t)m, u->cfg_max_ma);
    ui->panel_dirty = 1U;
    *save_pending = 1U;
    *save_due_ms = now + 1500UL;
  } else if (ui->usb_cursor == 1U && dir != 0) {
    int32_t ma = (int32_t)u->cfg_max_ma + ((dir > 0) ? 250L : -250L);
    if (ma < 500L) {
      ma = 500L;
    } else if (ma > 3000L) {
      ma = 3000L;
    }
    sw3518_apply_config(u->cfg_mode, (uint16_t)ma);
    ui->panel_dirty = 1U;
    *save_pending = 1U;
    *save_due_ms = now + 1500UL;
  } else if (ui->usb_cursor == 2U && activate != 0U) {
    sw3518_pd_reset();
    buck_beep_pulse(ips_protocol_buzzer());
    ui->panel_dirty = 1U;
  }
}

static void handle_pulser_adjust(ui_ctx_t *ui, int8_t dir,
                                 uint8_t *save_pending, uint32_t *save_due_ms, uint32_t now) {
  pulser_cfg_t *pc = pulser_config();
  if (dir == 0) {
    return;
  }
  switch (ui->pulser_cursor) {
    case 0U: /* Waveform toggle */
      pc->waveform ^= 1U;
      break;
    case 1U: { /* Target voltage +/- 0.10 V */
      int32_t v = pc->v_mv + ((dir > 0) ? 100L : -100L);
      if (v < 0L) {
        v = 0L;
      } else if (v > 36000L) {
        v = 36000L;
      }
      pc->v_mv = v;
      break;
    }
    case 2U: { /* Current limit +/- 0.10 A */
      int32_t a = pc->a_ma + ((dir > 0) ? 100L : -100L);
      if (a < 0L) {
        a = 0L;
      } else if (a > 8200L) {
        a = 8200L;
      }
      pc->a_ma = a;
      break;
    }
    case 3U: { /* Rise / Pulse time +/- 0.1 s */
      int32_t ms = (int32_t)pc->rise_ms + ((dir > 0) ? 100L : -100L);
      if (ms < 200L) {
        ms = 200L;
      } else if (ms > 10000L) {
        ms = 10000L;
      }
      pc->rise_ms = (uint32_t)ms;
      break;
    }
    case 4U: { /* Fall / Pause time +/- 0.1 s */
      int32_t ms = (int32_t)pc->fall_ms + ((dir > 0) ? 100L : -100L);
      if (ms < 200L) {
        ms = 200L;
      } else if (ms > 10000L) {
        ms = 10000L;
      }
      pc->fall_ms = (uint32_t)ms;
      break;
    }
    case 5U: /* Pulse ON beep toggle */
      pc->beep ^= 1U;
      break;
    default:
      break;
  }
  ui->panel_dirty = 1U;
  *save_pending = 1U;
  *save_due_ms = now + 1500UL;
}

int main(void) {
  static const int32_t k_step_milli[3] = {1000L, 100L, 10L};
  openfw_settings_t cfg;
  telemetry_t tel;
  ui_ctx_t ui;
  uint32_t last_refresh = 0U;
  uint32_t loop_count = 0U;
  uint32_t save_due_ms = 0UL;
  uint8_t prev_raw_keys = 0U;
  uint8_t ui_dirty = 1U;
  uint8_t save_pending = 0U;

  buck_init();
  usart_diag_init();
  usart_puts("\n=== OpenIPS3608 FW v1.1.6 ===\n");

  input_init();
  adc_monitor_init();
  telemetry_init();
  lcd_init();
  ips_protocol_init();
  ui_init();

  ui.language      = 0U;
  ui.active_field  = 0U;
  ui.step_idx      = 1U; /* Default 0.10 V / 0.10 A */
  ui.settings_ok   = flash_store_load(&cfg);
  ui.diag_enabled  = 0U;
  ui.view_mode     = UI_VIEW_SCOPE;
  ui.panel_dirty   = 0U;
  ui.menu_cursor   = 0U;
  ui.pulser_cursor = 0U;
  ui.usb_cursor    = 0U;
  ui.preset_slot   = 0U;
  ui.raw_keys      = 0U;
  ui.last_key      = 0U;

  ui.language = (cfg.language != 0U) ? 1U : 0U;
  telemetry_set_user_cal(cfg.user_cal_active, cfg.user_vout_scale_permil, cfg.user_vout_offset_mv);
  ips_protocol_load_settings(&cfg);
  pulser_init(&cfg);
  {
    uint8_t usb_mode = (uint8_t)(cfg.reserved0 & 0xFFU);
    uint8_t usb_step = (uint8_t)((cfg.reserved0 >> 8) & 0xFFU);
    uint16_t usb_ma = (usb_step >= 10U && usb_step <= 60U) ? (uint16_t)((uint16_t)usb_step * 50U) : 3000U;
    sw3518_init(usb_mode, usb_ma);
  }
  usb_cdc_init();

  /* Draw complete initial dashboard BEFORE turning backlight ON (no white flash) */
  ui_draw_static(&ui);
  telemetry_sample(&tel);
  ui_scope_push(tel.vout_mv, tel.iout_ma);
  ui_draw_live(&tel, &ui);
  lcd_set_backlight((cfg.brightness != 0U) ? 1U : 0U);

  for (;;) {
    uint32_t now = millis();
    int16_t enc_delta;
    uint8_t edges;
    uint8_t raw_keys;
    uint8_t hw_trip;
    int32_t step_val = k_step_milli[ui.step_idx % 3U];

    input_poll(now);

    if (input_k7_held_ms(now) >= 2000UL) {
      system_reboot_bootloader();
    }

    hw_trip = buck_poll_hw_fault(ips_protocol_output_on());
    if (hw_trip != 0U) {
      pulser_stop();
      ips_protocol_set_protection(hw_trip);
      buck_beep_pulse(ips_protocol_buzzer());
      ui.panel_dirty = 1U;
      ui_dirty = 1U;
    }

    ips_protocol_poll(&tel);
    if (ips_protocol_take_settings_dirty() != 0U) {
      save_pending = 1U;
      save_due_ms = now + 1500UL;
    }
    if (ips_protocol_take_pulser_dirty() != 0U) {
      ui.panel_dirty = 1U;
      ui_dirty = 1U;
    }

    enc_delta = input_take_enc_delta();
    if (enc_delta != 0) {
      if (ui.view_mode == UI_VIEW_MENU) {
        int32_t c = (int32_t)ui.menu_cursor + (enc_delta > 0 ? 1L : -1L);
        if (c < 0L) {
          c = 6L;
        } else if (c > 6L) {
          c = 0L;
        }
        ui.menu_cursor = (uint8_t)c;
        ui.panel_dirty = 1U;
      } else if (ui.view_mode == UI_VIEW_PULSER) {
        handle_pulser_adjust(&ui, (enc_delta > 0) ? 1 : -1, &save_pending, &save_due_ms, now);
      } else if (ui.view_mode == UI_VIEW_USB) {
        handle_usb_action(&ui, (enc_delta > 0) ? 1 : -1, 0U, &save_pending, &save_due_ms, now);
      } else {
        int32_t delta = (int32_t)enc_delta * step_val;
        if (ui.active_field == 0U) {
          ips_protocol_adjust_target_v_mv(delta);
        } else {
          ips_protocol_adjust_target_a_ma(delta);
        }
        save_pending = 1U;
        save_due_ms = now + 1500UL;
      }
      ui_dirty = 1U;
    }

    edges = input_take_edges();
    if (edges != 0U) {
      for (uint8_t k = 0U; k < 8U; k++) {
        if ((edges & (1U << k)) != 0U) {
          ui.last_key = (uint8_t)(k + 1U);
        }
      }

      if ((edges & KEY_RUN_STOP_BIT) != 0U) {
        if (pulser_is_running() != 0U) {
          pulser_stop();
          ips_protocol_set_output(0U);
          buck_beep_pulse(ips_protocol_buzzer());
          ui.panel_dirty = 1U;
        } else if (ui.view_mode == UI_VIEW_PULSER) {
          ips_protocol_clear_protection();
          pulser_start(now);
          if (pulser_config()->beep == 0U) {
            buck_beep_pulse(ips_protocol_buzzer());
          }
          ui.panel_dirty = 1U;
        } else if (ips_protocol_state()->protection != 0U) {
          ips_protocol_clear_protection();
        } else {
          ips_protocol_set_output(ips_protocol_output_on() ^ 1U);
          buck_beep_pulse(ips_protocol_buzzer());
        }
      } else if ((edges & KEY_BACK_BIT) != 0U) {
        if (ips_protocol_state()->protection != 0U) {
          ips_protocol_clear_protection();
        } else if (ui.view_mode == UI_VIEW_PULSER) {
          ui.view_mode = UI_VIEW_SCOPE;
          ui_draw_static(&ui);
        } else if (ui.view_mode == UI_VIEW_USB) {
          ui.view_mode = UI_VIEW_SCOPE;
          ui_draw_static(&ui);
        } else if (ui.view_mode == UI_VIEW_MENU) {
          ui.view_mode = UI_VIEW_SCOPE;
          ui_draw_static(&ui);
        } else {
          ui.view_mode = UI_VIEW_MENU;
          ui.panel_dirty = 1U;
        }
      } else if (ui.view_mode == UI_VIEW_MENU) {
        if ((edges & KEY_UP_BIT) != 0U) {
          ui.menu_cursor = (ui.menu_cursor > 0U) ? (uint8_t)(ui.menu_cursor - 1U) : 6U;
          ui.panel_dirty = 1U;
        }
        if ((edges & KEY_DOWN_BIT) != 0U) {
          ui.menu_cursor = (uint8_t)((ui.menu_cursor + 1U) % 7U);
          ui.panel_dirty = 1U;
        }
        if ((edges & KEY_LEFT_BIT) != 0U) {
          handle_menu_action(&ui, -1, 0U, &save_pending, &save_due_ms, now);
        }
        if ((edges & KEY_RIGHT_BIT) != 0U) {
          handle_menu_action(&ui, 1, 0U, &save_pending, &save_due_ms, now);
        }
        if ((edges & KEY_ENC_BIT) != 0U) {
          handle_menu_action(&ui, 0, 1U, &save_pending, &save_due_ms, now);
        }
      } else if (ui.view_mode == UI_VIEW_USB) {
        if ((edges & KEY_UP_BIT) != 0U) {
          ui.usb_cursor = (ui.usb_cursor > 0U) ? (uint8_t)(ui.usb_cursor - 1U) : 2U;
          ui.panel_dirty = 1U;
        }
        if ((edges & KEY_DOWN_BIT) != 0U) {
          ui.usb_cursor = (uint8_t)((ui.usb_cursor + 1U) % 3U);
          ui.panel_dirty = 1U;
        }
        if ((edges & KEY_LEFT_BIT) != 0U) {
          handle_usb_action(&ui, -1, 0U, &save_pending, &save_due_ms, now);
        }
        if ((edges & KEY_RIGHT_BIT) != 0U) {
          handle_usb_action(&ui, 1, 0U, &save_pending, &save_due_ms, now);
        }
        if ((edges & KEY_ENC_BIT) != 0U) {
          handle_usb_action(&ui, 0, 1U, &save_pending, &save_due_ms, now);
        }
      } else if (ui.view_mode == UI_VIEW_PULSER) {
        if ((edges & KEY_UP_BIT) != 0U) {
          ui.pulser_cursor = (ui.pulser_cursor > 0U) ? (uint8_t)(ui.pulser_cursor - 1U) : 5U;
          ui.panel_dirty = 1U;
        }
        if ((edges & KEY_DOWN_BIT) != 0U) {
          ui.pulser_cursor = (uint8_t)((ui.pulser_cursor + 1U) % 6U);
          ui.panel_dirty = 1U;
        }
        if ((edges & KEY_LEFT_BIT) != 0U) {
          handle_pulser_adjust(&ui, -1, &save_pending, &save_due_ms, now);
        }
        if ((edges & KEY_RIGHT_BIT) != 0U) {
          handle_pulser_adjust(&ui, 1, &save_pending, &save_due_ms, now);
        }
        if ((edges & KEY_ENC_BIT) != 0U) {
          handle_pulser_adjust(&ui, 1, &save_pending, &save_due_ms, now);
        }
      } else {
        if ((edges & KEY_VA_BIT) != 0U) {
          ui.active_field ^= 1U;
        }
        if ((edges & KEY_UP_BIT) != 0U) {
          if (ui.active_field == 0U) {
            ips_protocol_adjust_target_v_mv(step_val);
          } else {
            ips_protocol_adjust_target_a_ma(step_val);
          }
          save_pending = 1U;
          save_due_ms = now + 1500UL;
        }
        if ((edges & KEY_DOWN_BIT) != 0U) {
          if (ui.active_field == 0U) {
            ips_protocol_adjust_target_v_mv(-step_val);
          } else {
            ips_protocol_adjust_target_a_ma(-step_val);
          }
          save_pending = 1U;
          save_due_ms = now + 1500UL;
        }
        if ((edges & KEY_LEFT_BIT) != 0U) {
          ui.step_idx = (ui.step_idx > 0U) ? (uint8_t)(ui.step_idx - 1U) : 2U;
        }
        if ((edges & KEY_RIGHT_BIT) != 0U) {
          ui.step_idx = (uint8_t)((ui.step_idx + 1U) % 3U);
        }
        if ((edges & KEY_ENC_BIT) != 0U) {
          ui.step_idx = (uint8_t)((ui.step_idx + 1U) % 3U);
        }
      }
      ui_dirty = 1U;
    }

    raw_keys = input_raw_mask();
    if (raw_keys != prev_raw_keys) {
      prev_raw_keys = raw_keys;
      ui.raw_keys = raw_keys;
      ui_dirty = 1U;
    }

    if ((ui_dirty != 0U) || ((now - last_refresh) >= 100U)) {
      uint8_t apply_on;
      int32_t apply_v;
      int32_t apply_a;

      if ((now - last_refresh) >= 100U) {
        uint32_t dt_ms = now - last_refresh;
        uint8_t trip;
        last_refresh = now;
        telemetry_sample(&tel);
        ui_scope_push(tel.vout_mv, tel.iout_ma);
        ips_protocol_accumulate(tel.vout_mv, tel.iout_ma, dt_ms);

        trip = check_protections(&tel);
        if (trip != 0U) {
          pulser_stop();
          ips_protocol_set_protection(trip);
          buck_beep_pulse(ips_protocol_buzzer());
          ui.panel_dirty = 1U;
        } else if (ips_protocol_output_on() != 0U) {
          int32_t t_a = (pulser_is_running() != 0U) ? pulser_config()->a_ma : ips_protocol_target_a_ma();
          uint8_t is_cc = ((tel.hw_cc_mode != 0U) || ((t_a > 0L) && (tel.iout_ma >= (t_a - 30L)))) ? 1U : 0U;
          ips_protocol_set_mode_cv(is_cc == 0U ? 1U : 0U);
        } else {
          ips_protocol_set_mode_cv(1U);
        }

        buck_set_fan(((tel.temp_dc >= 450L) || (tel.power_mw >= 30000L)) ? 1U : 0U);
        if (pulser_is_running() == 0U) {
          buck_update_trim(ips_protocol_output_on(), ips_protocol_state()->mode_cv,
                           ips_protocol_target_v_mv(), tel.vout_mv);
        }

        if ((loop_count % 5U) == 0U) {
          sw3518_poll();
        }
        if ((loop_count % 10U) == 0U) {
          usart_puts("VIN=");
          usart_put_u32((uint32_t)(tel.vin_mv > 0L ? tel.vin_mv : 0L));
          usart_puts(" VOUT=");
          usart_put_u32((uint32_t)(tel.vout_mv > 0L ? tel.vout_mv : 0L));
          usart_puts(" OUT=");
          usart_put_u32(ips_protocol_output_on());
          usart_putc('\n');
        }
        loop_count++;
      }

      if (pulser_is_running() != 0U) {
        pulser_tick(now, &apply_on, &apply_v, &apply_a);
        ips_protocol_set_output(apply_on);
        if (pulser_is_running() == 0U) {
          ips_protocol_notify_pulser_status();
          ui.panel_dirty = 1U;
        }
      } else {
        apply_on = ips_protocol_output_on();
        apply_v  = ips_protocol_target_v_mv();
        apply_a  = ips_protocol_target_a_ma();
      }
      buck_apply(apply_on, apply_v, apply_a);
      if (pulser_take_pulse_edge() != 0U) {
        ips_protocol_notify_pulser_status();
        if (pulser_config()->beep != 0U) {
          buck_beep_short(1U);
        }
      }

      /* Auto-save dirty settings to 0x0803E000 after 1.5s idle while output is OFF */
      if ((save_pending != 0U) && (pulser_is_running() == 0U) &&
          (ips_protocol_output_on() == 0U) && ((int32_t)(now - save_due_ms) >= 0L)) {
        cfg.language = ui.language;
        {
          const sw3518_status_t *u = sw3518_status();
          cfg.reserved0 = (uint16_t)(((uint16_t)(u->cfg_max_ma / 50U) << 8) | (uint16_t)(u->cfg_mode & 0xFFU));
        }
        ips_protocol_export_settings(&cfg);
        pulser_export(&cfg);
        if (flash_store_save(&cfg) != 0U) {
          ui.settings_ok = 1U;
        }
        save_pending = 0U;
      }

      ui_dirty = 0U;
      ui_draw_live(&tel, &ui);
    }
  }
}
