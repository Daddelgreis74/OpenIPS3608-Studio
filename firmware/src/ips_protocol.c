#include "ips_protocol.h"
#include "at32f415_regs.h"
#include "system_at32f415.h"
#include "lcd_st7789.h"
#include "pulser.h"
#include "sw3518.h"
#include "usb_cdc.h"

/* Frame sync & command bytes matching src/renderer/protocol.js */
#define IPS_SYNC_RX         0xF1U
#define IPS_SYNC_TX         0xF0U

#define CMD_READ            0xA1U
#define CMD_WRITE_FLOAT     0xB0U
#define CMD_WRITE_BYTE      0xB1U
#define CMD_CONFIG          0xC0U
#define CMD_CONNECT         0xC1U

#define REG_INPUT_VOLTAGE   0xC0U
#define REG_SET_VOLTAGE     0xC1U
#define REG_SET_CURRENT     0xC2U
#define REG_LIVE_VALUES     0xC3U
#define REG_TEMPERATURE     0xC4U
#define REG_OVP_LIMIT       0xD1U
#define REG_OCP_LIMIT       0xD2U
#define REG_OPP_LIMIT       0xD3U
#define REG_OTP_LIMIT       0xD4U
#define REG_LVP_LIMIT       0xD5U
#define REG_BRIGHTNESS      0xD6U
#define REG_BUZZER          0xD7U
#define REG_METERING        0xD8U
#define REG_CAPACITY_AH     0xD9U
#define REG_CAPACITY_WH     0xDAU
#define REG_OUTPUT_STATE    0xDBU
#define REG_PROTECTION      0xDCU
#define REG_MODE            0xDDU
#define REG_MODEL           0xDEU
#define REG_SERIAL          0xDFU
#define REG_FIRMWARE        0xE0U
#define REG_MAX_VOLTAGE     0xE2U
#define REG_MAX_CURRENT     0xE3U
#define REG_USB_STATUS      0xE4U
#define REG_USB_CTRL        0xE5U
#define REG_PULSER_CTRL     0xE6U
#define REG_ALL             0xFFU

/* Pre-encoded IEEE-754 float32 constants */
#define F32_0_0             0x00000000UL
#define F32_1_0             0x3F800000UL
#define F32_5_0             0x40A00000UL
#define F32_8_2             0x41033333UL
#define F32_8_5             0x41080000UL
#define F32_36_0            0x42100000UL
#define F32_38_0            0x42180000UL
#define F32_80_0            0x42A00000UL
#define F32_95_0            0x42BE0000UL
#define F32_300_0           0x43960000UL
#define F32_320_0           0x43A00000UL

#define MAX_V_MV            36000L
#define MAX_A_MA            8200L

#define RX_MAX_DATA_LEN     64U
#define ALL_PAYLOAD_LEN     139U

typedef enum {
  PARSE_SYNC = 0,
  PARSE_CMD,
  PARSE_REG,
  PARSE_LEN,
  PARSE_DATA,
  PARSE_CS
} parse_state_t;

static ips_state_t g_state;
static parse_state_t g_parse_state = PARSE_SYNC;
static uint8_t g_rx_cmd = 0U;
static uint8_t g_rx_reg = 0U;
static uint8_t g_rx_len = 0U;
static uint8_t g_rx_idx = 0U;
static uint8_t g_rx_data[RX_MAX_DATA_LEN];

static int32_t g_target_v_mv = 5000L;
static int32_t g_target_a_ma = 1000L;
static int32_t g_ovp_mv      = 36000L;
static int32_t g_ocp_ma      = 8200L;
static int32_t g_opp_mw      = 300000L;
static int32_t g_otp_dc      = 800L;
static int32_t g_lvp_mv      = 0L;

static int32_t g_preset_v_mv[6] = {3300L, 5000L, 9000L, 12000L, 15000L, 20000L};
static int32_t g_preset_a_ma[6] = {1000L, 2000L, 1500L, 2000L, 2000L, 3000L};
static uint8_t g_settings_dirty = 0U;
static uint8_t g_pulser_ui_dirty = 0U;

/* Accumulated energy in micro-Ah / micro-Wh (32-bit safe) */
static uint32_t g_uah_accum = 0UL;
static uint32_t g_uwh_accum = 0UL;

static void write_u32_le(uint8_t *dst, uint32_t val) {
  dst[0] = (uint8_t)(val & 0xFFU);
  dst[1] = (uint8_t)((val >> 8) & 0xFFU);
  dst[2] = (uint8_t)((val >> 16) & 0xFFU);
  dst[3] = (uint8_t)((val >> 24) & 0xFFU);
}

static uint32_t read_u32_le(const uint8_t *src) {
  return (uint32_t)src[0] |
         ((uint32_t)src[1] << 8) |
         ((uint32_t)src[2] << 16) |
         ((uint32_t)src[3] << 24);
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi) {
  if (v < lo) {
    return lo;
  }
  if (v > hi) {
    return hi;
  }
  return v;
}

static void send_frame(uint8_t cmd, uint8_t reg, const uint8_t *data, uint8_t len) {
  uint8_t frame[5U + 144U];
  uint8_t sum = (uint8_t)(reg + len);

  if (len > 144U) {
    return;
  }

  frame[0] = IPS_SYNC_TX;
  frame[1] = cmd;
  frame[2] = reg;
  frame[3] = len;

  for (uint8_t i = 0U; i < len; i++) {
    uint8_t b = data[i];
    frame[4U + i] = b;
    sum = (uint8_t)(sum + b);
  }
  frame[4U + len] = sum;

  if (usb_cdc_write(frame, (uint16_t)(5U + len)) > 0U) {
    g_state.tx_packets++;
  }
}

static void send_u32_le_frame(uint8_t cmd, uint8_t reg, uint32_t val_le) {
  uint8_t buf[4];
  write_u32_le(buf, val_le);
  send_frame(cmd, reg, buf, 4U);
}

static void send_str_frame(uint8_t reg, const char *str) {
  uint8_t buf[32];
  uint8_t len = 0U;
  while ((str[len] != '\0') && (len < 32U)) {
    buf[len] = (uint8_t)str[len];
    len++;
  }
  send_frame(CMD_READ, reg, buf, len);
}

static void send_usb_status_frame(void) {
  const sw3518_status_t *u = sw3518_status();
  uint8_t buf[14];
  buf[0]  = u->detected;
  buf[1]  = u->port_mask;
  buf[2]  = u->protocol;
  buf[3]  = u->pd_ver;
  buf[4]  = (uint8_t)(u->vout_mv & 0xFFU);
  buf[5]  = (uint8_t)(u->vout_mv >> 8);
  buf[6]  = (uint8_t)(u->iout_c_ma & 0xFFU);
  buf[7]  = (uint8_t)(u->iout_c_ma >> 8);
  buf[8]  = (uint8_t)(u->iout_a_ma & 0xFFU);
  buf[9]  = (uint8_t)(u->iout_a_ma >> 8);
  buf[10] = u->cfg_mode;
  buf[11] = (uint8_t)(u->cfg_max_ma & 0xFFU);
  buf[12] = (uint8_t)(u->cfg_max_ma >> 8);
  buf[13] = u->ic_version;
  send_frame(CMD_READ, REG_USB_STATUS, buf, 14U);
}

static void send_pulser_status_frame(void) {
  const pulser_cfg_t *pc = pulser_config();
  uint8_t buf[16];
  uint16_t v_mv = (pc->v_mv > 0L) ? ((pc->v_mv > 36000L) ? 36000U : (uint16_t)pc->v_mv) : 0U;
  uint16_t a_ma = (pc->a_ma > 0L) ? ((pc->a_ma > 8200L) ? 8200U : (uint16_t)pc->a_ma) : 0U;
  uint16_t rise = (pc->rise_ms > 60000UL) ? 60000U : (uint16_t)pc->rise_ms;
  uint16_t fall = (pc->fall_ms > 60000UL) ? 60000U : (uint16_t)pc->fall_ms;
  uint16_t cyc  = (pc->cycles > 999U) ? 999U : pc->cycles;
  uint16_t cur  = (pulser_cycle() > 65535UL) ? 65535U : (uint16_t)pulser_cycle();

  buf[0]  = pulser_is_running();
  buf[1]  = (pc->waveform != 0U) ? 1U : 0U;
  buf[2]  = (uint8_t)(((pc->auto_off != 0U) ? 1U : 0U) | ((pc->beep != 0U) ? 2U : 0U));
  buf[3]  = pulser_last_out_on();
  buf[4]  = (uint8_t)(v_mv & 0xFFU);
  buf[5]  = (uint8_t)(v_mv >> 8);
  buf[6]  = (uint8_t)(a_ma & 0xFFU);
  buf[7]  = (uint8_t)(a_ma >> 8);
  buf[8]  = (uint8_t)(rise & 0xFFU);
  buf[9]  = (uint8_t)(rise >> 8);
  buf[10] = (uint8_t)(fall & 0xFFU);
  buf[11] = (uint8_t)(fall >> 8);
  buf[12] = (uint8_t)(cyc & 0xFFU);
  buf[13] = (uint8_t)(cyc >> 8);
  buf[14] = (uint8_t)(cur & 0xFFU);
  buf[15] = (uint8_t)(cur >> 8);
  send_frame(CMD_READ, REG_PULSER_CTRL, buf, 16U);
}

static int32_t disp_vout_mv(const telemetry_t *tel) {
  return ((g_state.output_on == 0U) && (tel->vout_mv < 250L)) ? 0L : tel->vout_mv;
}

static int32_t disp_iout_ma(const telemetry_t *tel) {
  return ((g_state.output_on == 0U) && (tel->iout_ma < 15L)) ? 0L : tel->iout_ma;
}

static int32_t disp_power_mw(const telemetry_t *tel, int32_t v_mv) {
  return ((g_state.output_on == 0U) && (v_mv == 0L)) ? 0L : tel->power_mw;
}

static void send_all_snapshot(const telemetry_t *tel) {
  uint8_t all[ALL_PAYLOAD_LEN];
  int32_t dv = disp_vout_mv(tel);
  int32_t di = disp_iout_ma(tel);
  int32_t dp = disp_power_mw(tel, dv);

  for (uint8_t i = 0U; i < ALL_PAYLOAD_LEN; i++) {
    all[i] = 0U;
  }

  write_u32_le(&all[0], milli_to_f32_bits(tel->vin_mv));
  write_u32_le(&all[4], g_state.target_v_bits);
  write_u32_le(&all[8], g_state.target_a_bits);
  write_u32_le(&all[12], milli_to_f32_bits(dv));
  write_u32_le(&all[16], milli_to_f32_bits(di));
  write_u32_le(&all[20], milli_to_f32_bits(dp));
  write_u32_le(&all[24], milli_to_f32_bits(tel->temp_dc * 100L));

  for (uint8_t i = 0U; i < 6U; i++) {
    write_u32_le(&all[28U + ((uint32_t)i * 8U)], milli_to_f32_bits(g_preset_v_mv[i]));
    write_u32_le(&all[32U + ((uint32_t)i * 8U)], milli_to_f32_bits(g_preset_a_ma[i]));
  }

  write_u32_le(&all[76], g_state.ovp_bits);
  write_u32_le(&all[80], g_state.ocp_bits);
  write_u32_le(&all[84], g_state.opp_bits);
  write_u32_le(&all[88], g_state.otp_bits);
  write_u32_le(&all[92], g_state.lvp_bits);

  all[96] = g_state.brightness;
  all[97] = g_state.buzzer;
  all[98] = g_state.metering;
  write_u32_le(&all[99], milli_to_f32_bits((int32_t)(g_uah_accum / 1000UL)));
  write_u32_le(&all[103], milli_to_f32_bits((int32_t)(g_uwh_accum / 1000UL)));

  all[107] = g_state.output_on;
  all[108] = g_state.protection;
  all[109] = g_state.mode_cv;

  write_u32_le(&all[111], F32_36_0);  /* maxVoltage */
  write_u32_le(&all[115], F32_8_2);   /* maxCurrent */
  write_u32_le(&all[119], F32_38_0);  /* maxLimits.ovp */
  write_u32_le(&all[123], F32_8_5);   /* maxLimits.ocp */
  write_u32_le(&all[127], F32_320_0); /* maxLimits.opp */
  write_u32_le(&all[131], F32_95_0);  /* maxLimits.otp */
  write_u32_le(&all[135], F32_36_0);  /* maxLimits.lvp */

  send_frame(CMD_READ, REG_ALL, all, ALL_PAYLOAD_LEN);
}

static void handle_frame(uint8_t cmd, uint8_t reg, const uint8_t *data, uint8_t len,
                         const telemetry_t *tel) {
  g_state.rx_packets++;

  if (cmd == CMD_CONNECT) {
    g_state.connected = ((len >= 1U) && (data[0] != 0U)) ? 1U : 0U;
    send_frame(CMD_CONNECT, reg, &g_state.connected, 1U);
    return;
  }

  if (cmd == CMD_CONFIG) {
    if ((reg == 0x00U) && (len >= 1U) && (data[0] == 0x01U)) {
      uint8_t ack = 0x01U;
      send_frame(CMD_CONFIG, 0x00U, &ack, 1U);
      delay_ms(30U);
      system_reboot_bootloader();
    }
    return;
  }

  if (cmd == CMD_READ) {
    switch (reg) {
      case REG_MODEL:       send_str_frame(reg, "IPS3608"); break;
      case REG_SERIAL:      send_str_frame(reg, "OPENFW-116"); break;
      case REG_FIRMWARE:    send_str_frame(reg, "OpenFW 1.1.6"); break;
      case REG_USB_STATUS:  send_usb_status_frame(); break;
      case REG_PULSER_CTRL: send_pulser_status_frame(); break;
      case REG_MAX_VOLTAGE: send_u32_le_frame(CMD_READ, reg, F32_36_0); break;
      case REG_MAX_CURRENT: send_u32_le_frame(CMD_READ, reg, F32_8_2); break;
      case REG_INPUT_VOLTAGE: send_u32_le_frame(CMD_READ, reg, milli_to_f32_bits(tel->vin_mv)); break;
      case REG_SET_VOLTAGE: send_u32_le_frame(CMD_READ, reg, g_state.target_v_bits); break;
      case REG_SET_CURRENT: send_u32_le_frame(CMD_READ, reg, g_state.target_a_bits); break;
      case REG_TEMPERATURE: send_u32_le_frame(CMD_READ, reg, milli_to_f32_bits(tel->temp_dc * 100L)); break;
      case REG_OVP_LIMIT:   send_u32_le_frame(CMD_READ, reg, g_state.ovp_bits); break;
      case REG_OCP_LIMIT:   send_u32_le_frame(CMD_READ, reg, g_state.ocp_bits); break;
      case REG_OPP_LIMIT:   send_u32_le_frame(CMD_READ, reg, g_state.opp_bits); break;
      case REG_OTP_LIMIT:   send_u32_le_frame(CMD_READ, reg, g_state.otp_bits); break;
      case REG_LVP_LIMIT:   send_u32_le_frame(CMD_READ, reg, g_state.lvp_bits); break;
      case REG_CAPACITY_AH: send_u32_le_frame(CMD_READ, reg, milli_to_f32_bits((int32_t)(g_uah_accum / 1000UL))); break;
      case REG_CAPACITY_WH: send_u32_le_frame(CMD_READ, reg, milli_to_f32_bits((int32_t)(g_uwh_accum / 1000UL))); break;
      case REG_LIVE_VALUES: {
        uint8_t live[12];
        int32_t dv = disp_vout_mv(tel);
        int32_t di = disp_iout_ma(tel);
        int32_t dp = disp_power_mw(tel, dv);
        write_u32_le(&live[0], milli_to_f32_bits(dv));
        write_u32_le(&live[4], milli_to_f32_bits(di));
        write_u32_le(&live[8], milli_to_f32_bits(dp));
        send_frame(CMD_READ, REG_LIVE_VALUES, live, 12U);
        break;
      }
      case REG_OUTPUT_STATE:
        send_frame(CMD_READ, REG_OUTPUT_STATE, &g_state.output_on, 1U);
        break;
      case REG_PROTECTION:
        send_frame(CMD_READ, REG_PROTECTION, &g_state.protection, 1U);
        break;
      case REG_MODE:
        send_frame(CMD_READ, REG_MODE, &g_state.mode_cv, 1U);
        break;
      case REG_ALL:
        send_all_snapshot(tel);
        break;
      default:
        if (reg >= 0xC5U && reg <= 0xD0U) {
          uint8_t idx = (uint8_t)(reg - 0xC5U);
          uint8_t slot = (uint8_t)(idx >> 1);
          int32_t mv = ((idx & 1U) == 0U) ? g_preset_v_mv[slot] : g_preset_a_ma[slot];
          send_u32_le_frame(CMD_READ, reg, milli_to_f32_bits(mv));
        }
        break;
    }
    return;
  }

  if ((cmd == CMD_WRITE_FLOAT) || (cmd == CMD_WRITE_BYTE)) {
    if ((reg == REG_SET_VOLTAGE) && (len >= 4U)) {
      uint32_t bits = read_u32_le(data);
      g_target_v_mv = clamp_i32(f32_bits_to_milli(bits), 0L, MAX_V_MV);
      g_state.target_v_bits = milli_to_f32_bits(g_target_v_mv);
      send_u32_le_frame(cmd, reg, g_state.target_v_bits);
    } else if ((reg == REG_SET_CURRENT) && (len >= 4U)) {
      uint32_t bits = read_u32_le(data);
      g_target_a_ma = clamp_i32(f32_bits_to_milli(bits), 0L, MAX_A_MA);
      g_state.target_a_bits = milli_to_f32_bits(g_target_a_ma);
      send_u32_le_frame(cmd, reg, g_state.target_a_bits);
    } else if ((reg == REG_OVP_LIMIT) && (len >= 4U)) {
      uint32_t bits = read_u32_le(data);
      g_ovp_mv = clamp_i32(f32_bits_to_milli(bits), 0L, 38000L);
      g_state.ovp_bits = milli_to_f32_bits(g_ovp_mv);
      g_settings_dirty = 1U;
      send_u32_le_frame(cmd, reg, g_state.ovp_bits);
    } else if ((reg == REG_OCP_LIMIT) && (len >= 4U)) {
      uint32_t bits = read_u32_le(data);
      g_ocp_ma = clamp_i32(f32_bits_to_milli(bits), 0L, 8500L);
      g_state.ocp_bits = milli_to_f32_bits(g_ocp_ma);
      g_settings_dirty = 1U;
      send_u32_le_frame(cmd, reg, g_state.ocp_bits);
    } else if ((reg == REG_OPP_LIMIT) && (len >= 4U)) {
      uint32_t bits = read_u32_le(data);
      g_opp_mw = clamp_i32(f32_bits_to_milli(bits), 0L, 320000L);
      g_state.opp_bits = milli_to_f32_bits(g_opp_mw);
      g_settings_dirty = 1U;
      send_u32_le_frame(cmd, reg, g_state.opp_bits);
    } else if ((reg == REG_OTP_LIMIT) && (len >= 4U)) {
      uint32_t bits = read_u32_le(data);
      g_otp_dc = clamp_i32(f32_bits_to_milli(bits) / 100L, 200L, 1200L);
      g_state.otp_bits = milli_to_f32_bits(g_otp_dc * 100L);
      g_settings_dirty = 1U;
      send_u32_le_frame(cmd, reg, g_state.otp_bits);
    } else if ((reg == REG_LVP_LIMIT) && (len >= 4U)) {
      uint32_t bits = read_u32_le(data);
      g_lvp_mv = clamp_i32(f32_bits_to_milli(bits), 0L, 36000L);
      g_state.lvp_bits = milli_to_f32_bits(g_lvp_mv);
      g_settings_dirty = 1U;
      send_u32_le_frame(cmd, reg, g_state.lvp_bits);
    } else if ((reg == REG_BRIGHTNESS) && (len >= 1U)) {
      g_state.brightness = data[0];
      lcd_set_backlight((data[0] != 0U) ? 1U : 0U);
      g_settings_dirty = 1U;
      send_frame(cmd, reg, &g_state.brightness, 1U);
    } else if ((reg == REG_BUZZER) && (len >= 1U)) {
      g_state.buzzer = (data[0] != 0U) ? 1U : 0U;
      g_settings_dirty = 1U;
      send_frame(cmd, reg, &g_state.buzzer, 1U);
    } else if ((reg == REG_METERING) && (len >= 1U)) {
      if ((data[0] == 0U) || (data[0] == 2U)) {
        g_uah_accum = 0UL;
        g_uwh_accum = 0UL;
        g_state.metering = (data[0] == 2U) ? g_state.metering : 0U;
      } else {
        g_state.metering = 1U;
      }
      send_frame(cmd, reg, data, 1U);
    } else if ((reg == REG_OUTPUT_STATE) && (len >= 1U)) {
      if (pulser_is_running() != 0U) {
        pulser_stop();
        g_pulser_ui_dirty = 1U;
      }
      ips_protocol_set_output((data[0] != 0U) ? 1U : 0U);
      send_frame(cmd, REG_OUTPUT_STATE, &g_state.output_on, 1U);
    } else if ((reg == REG_USB_CTRL) && (len >= 1U)) {
      if (data[0] == 1U) {
        sw3518_pd_reset();
      } else if (len >= 4U) {
        uint8_t mode = data[1];
        uint16_t max_ma = (uint16_t)data[2] | ((uint16_t)data[3] << 8);
        sw3518_apply_config(mode, max_ma);
        g_settings_dirty = 1U;
      }
      sw3518_poll();
      send_usb_status_frame();
    } else if ((reg == REG_PULSER_CTRL) && (len >= 1U)) {
      uint8_t action = data[0];
      pulser_cfg_t *pc = pulser_config();
      if (len >= 14U) {
        uint16_t v_mv = (uint16_t)data[4] | ((uint16_t)data[5] << 8);
        uint16_t a_ma = (uint16_t)data[6] | ((uint16_t)data[7] << 8);
        uint16_t rise = (uint16_t)data[8] | ((uint16_t)data[9] << 8);
        uint16_t fall = (uint16_t)data[10] | ((uint16_t)data[11] << 8);
        uint16_t cyc  = (uint16_t)data[12] | ((uint16_t)data[13] << 8);
        pc->waveform = (data[1] != 0U) ? 1U : 0U;
        pc->auto_off = ((data[2] & 0x01U) != 0U) ? 1U : 0U;
        pc->beep     = ((data[2] & 0x02U) != 0U) ? 1U : 0U;
        pc->v_mv     = clamp_i32((int32_t)v_mv, 0L, MAX_V_MV);
        pc->a_ma     = clamp_i32((int32_t)a_ma, 0L, MAX_A_MA);
        pc->rise_ms  = (rise < 200U) ? 200UL : ((rise > 60000U) ? 60000UL : (uint32_t)rise);
        pc->fall_ms  = (fall < 200U) ? 200UL : ((fall > 60000U) ? 60000UL : (uint32_t)fall);
        pc->cycles   = (cyc > 999U) ? 999U : cyc;
        g_settings_dirty = 1U;
      }
      if (action == 1U) {
        ips_protocol_clear_protection();
        pulser_start(millis());
      } else if (action == 0U) {
        pulser_stop();
        if (pc->auto_off != 0U) {
          ips_protocol_set_output(0U);
        }
      }
      g_pulser_ui_dirty = 1U;
      send_pulser_status_frame();
    } else if ((reg >= 0xC5U && reg <= 0xD0U) && (len >= 4U)) {
      uint8_t idx = (uint8_t)(reg - 0xC5U);
      uint8_t slot = (uint8_t)(idx >> 1);
      int32_t val = f32_bits_to_milli(read_u32_le(data));
      if ((idx & 1U) == 0U) {
        g_preset_v_mv[slot] = clamp_i32(val, 0L, MAX_V_MV);
        send_u32_le_frame(cmd, reg, milli_to_f32_bits(g_preset_v_mv[slot]));
      } else {
        g_preset_a_ma[slot] = clamp_i32(val, 0L, MAX_A_MA);
        send_u32_le_frame(cmd, reg, milli_to_f32_bits(g_preset_a_ma[slot]));
      }
      g_settings_dirty = 1U;
    }
  }
}

void ips_protocol_init(void) {
  g_state.connected     = 0U;
  g_state.output_on     = 0U;
  g_state.mode_cv       = 1U;
  g_state.protection    = 0U;
  g_state.brightness    = 20U;
  g_state.buzzer        = 1U;
  g_state.metering      = 1U;
  g_state.rx_packets    = 0U;
  g_state.tx_packets    = 0U;
  g_target_v_mv         = 5000L;
  g_target_a_ma         = 1000L;
  g_ovp_mv              = 36000L;
  g_ocp_ma              = 8200L;
  g_opp_mw              = 300000L;
  g_otp_dc              = 800L;
  g_lvp_mv              = 0L;
  g_uah_accum           = 0UL;
  g_uwh_accum           = 0UL;
  g_state.target_v_bits = F32_5_0;
  g_state.target_a_bits = F32_1_0;
  g_state.ovp_bits      = F32_36_0;
  g_state.ocp_bits      = F32_8_2;
  g_state.opp_bits      = F32_300_0;
  g_state.otp_bits      = F32_80_0;
  g_state.lvp_bits      = F32_0_0;
  g_parse_state         = PARSE_SYNC;
}

void ips_protocol_poll(const telemetry_t *tel) {
  uint8_t buf[64];
  uint16_t n = usb_cdc_read(buf, (uint16_t)sizeof(buf));

  for (uint16_t i = 0U; i < n; i++) {
    uint8_t b = buf[i];
    switch (g_parse_state) {
      case PARSE_SYNC:
        if (b == IPS_SYNC_RX) {
          g_parse_state = PARSE_CMD;
        }
        break;
      case PARSE_CMD:
        g_rx_cmd = b;
        g_parse_state = PARSE_REG;
        break;
      case PARSE_REG:
        g_rx_reg = b;
        g_parse_state = PARSE_LEN;
        break;
      case PARSE_LEN:
        g_rx_len = b;
        g_rx_idx = 0U;
        if (g_rx_len > RX_MAX_DATA_LEN) {
          g_parse_state = PARSE_SYNC;
        } else if (g_rx_len == 0U) {
          g_parse_state = PARSE_CS;
        } else {
          g_parse_state = PARSE_DATA;
        }
        break;
      case PARSE_DATA:
        g_rx_data[g_rx_idx++] = b;
        if (g_rx_idx >= g_rx_len) {
          g_parse_state = PARSE_CS;
        }
        break;
      case PARSE_CS: {
        uint8_t sum = (uint8_t)(g_rx_reg + g_rx_len);
        for (uint8_t j = 0U; j < g_rx_len; j++) {
          sum = (uint8_t)(sum + g_rx_data[j]);
        }
        g_parse_state = PARSE_SYNC;
        if (sum == b) {
          handle_frame(g_rx_cmd, g_rx_reg, g_rx_data, g_rx_len, tel);
        }
        break;
      }
      default:
        g_parse_state = PARSE_SYNC;
        break;
    }
  }
}

const ips_state_t *ips_protocol_state(void) {
  return &g_state;
}

uint8_t ips_protocol_output_on(void) {
  return g_state.output_on;
}

uint8_t ips_protocol_buzzer(void) {
  return g_state.buzzer;
}

int32_t ips_protocol_target_v_mv(void) {
  return g_target_v_mv;
}

int32_t ips_protocol_target_a_ma(void) {
  return g_target_a_ma;
}

int32_t ips_protocol_ovp_mv(void) {
  return g_ovp_mv;
}

int32_t ips_protocol_ocp_ma(void) {
  return g_ocp_ma;
}

int32_t ips_protocol_opp_mw(void) {
  return g_opp_mw;
}

int32_t ips_protocol_otp_dc(void) {
  return g_otp_dc;
}

int32_t ips_protocol_lvp_mv(void) {
  return g_lvp_mv;
}

void ips_protocol_set_output(uint8_t on) {
  if ((on != 0U) && (g_state.protection != 0U)) {
    g_state.output_on = 0U;
    return;
  }
  g_state.output_on = (on != 0U) ? 1U : 0U;
}

void ips_protocol_set_buzzer(uint8_t on) {
  g_state.buzzer = (on != 0U) ? 1U : 0U;
  g_settings_dirty = 1U;
}

void ips_protocol_load_preset(uint8_t slot) {
  if (slot >= 6U) {
    return;
  }
  g_target_v_mv = clamp_i32(g_preset_v_mv[slot], 0L, MAX_V_MV);
  g_target_a_ma = clamp_i32(g_preset_a_ma[slot], 0L, MAX_A_MA);
  g_state.target_v_bits = milli_to_f32_bits(g_target_v_mv);
  g_state.target_a_bits = milli_to_f32_bits(g_target_a_ma);
  g_settings_dirty = 1U;
}

void ips_protocol_adjust_target_v_mv(int32_t delta_mv) {
  g_target_v_mv = clamp_i32(g_target_v_mv + delta_mv, 0L, MAX_V_MV);
  g_state.target_v_bits = milli_to_f32_bits(g_target_v_mv);
}

void ips_protocol_adjust_target_a_ma(int32_t delta_ma) {
  g_target_a_ma = clamp_i32(g_target_a_ma + delta_ma, 0L, MAX_A_MA);
  g_state.target_a_bits = milli_to_f32_bits(g_target_a_ma);
}

void ips_protocol_set_mode_cv(uint8_t cv) {
  g_state.mode_cv = (cv != 0U) ? 1U : 0U;
}

void ips_protocol_set_protection(uint8_t code) {
  g_state.protection = code;
  if (code != 0U) {
    g_state.output_on = 0U;
  }
}

void ips_protocol_clear_protection(void) {
  g_state.protection = 0U;
}

void ips_protocol_accumulate(int32_t vout_mv, int32_t iout_ma, uint32_t dt_ms) {
  if ((g_state.output_on != 0U) && (g_state.metering != 0U) && (iout_ma > 0L)) {
    uint32_t ma = (uint32_t)iout_ma;
    uint32_t mw = (uint32_t)((vout_mv / 10L) * (iout_ma / 100L));
    g_uah_accum += (ma * dt_ms) / 3600UL;
    g_uwh_accum += (mw * dt_ms) / 3600UL;
  }
}

void ips_protocol_load_settings(const openfw_settings_t *cfg) {
  g_target_v_mv = clamp_i32(cfg->target_v_mv, 0L, MAX_V_MV);
  g_target_a_ma = clamp_i32(cfg->target_a_ma, 0L, MAX_A_MA);
  g_ovp_mv      = clamp_i32(cfg->ovp_mv, 0L, 38000L);
  g_ocp_ma      = clamp_i32(cfg->ocp_ma, 0L, 8500L);
  g_opp_mw      = clamp_i32(cfg->opp_mw, 0L, 320000L);
  g_otp_dc      = clamp_i32(cfg->otp_dc, 200L, 1200L);
  g_lvp_mv      = clamp_i32(cfg->lvp_mv, 0L, 36000L);

  g_state.brightness    = cfg->brightness;
  g_state.buzzer        = (cfg->buzzer != 0U) ? 1U : 0U;
  g_state.target_v_bits = milli_to_f32_bits(g_target_v_mv);
  g_state.target_a_bits = milli_to_f32_bits(g_target_a_ma);
  g_state.ovp_bits      = milli_to_f32_bits(g_ovp_mv);
  g_state.ocp_bits      = milli_to_f32_bits(g_ocp_ma);
  g_state.opp_bits      = milli_to_f32_bits(g_opp_mw);
  g_state.otp_bits      = milli_to_f32_bits(g_otp_dc * 100L);
  g_state.lvp_bits      = milli_to_f32_bits(g_lvp_mv);

  for (uint8_t i = 0U; i < 6U; i++) {
    g_preset_v_mv[i] = clamp_i32(cfg->preset_v_mv[i], 0L, MAX_V_MV);
    g_preset_a_ma[i] = clamp_i32(cfg->preset_a_ma[i], 0L, MAX_A_MA);
  }
  g_settings_dirty = 0U;
}

void ips_protocol_export_settings(openfw_settings_t *cfg) {
  cfg->target_v_mv = g_target_v_mv;
  cfg->target_a_ma = g_target_a_ma;
  cfg->ovp_mv      = g_ovp_mv;
  cfg->ocp_ma      = g_ocp_ma;
  cfg->opp_mw      = g_opp_mw;
  cfg->otp_dc      = g_otp_dc;
  cfg->lvp_mv      = g_lvp_mv;
  cfg->brightness  = g_state.brightness;
  cfg->buzzer      = g_state.buzzer;

  for (uint8_t i = 0U; i < 6U; i++) {
    cfg->preset_v_mv[i] = g_preset_v_mv[i];
    cfg->preset_a_ma[i] = g_preset_a_ma[i];
  }
}

uint8_t ips_protocol_take_settings_dirty(void) {
  uint8_t d = g_settings_dirty;
  g_settings_dirty = 0U;
  return d;
}

uint8_t ips_protocol_take_pulser_dirty(void) {
  uint8_t d = g_pulser_ui_dirty;
  g_pulser_ui_dirty = 0U;
  return d;
}

void ips_protocol_notify_pulser_status(void) {
  if (usb_cdc_is_configured() != 0U) {
    send_pulser_status_frame();
  }
}
