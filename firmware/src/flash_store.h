#ifndef FLASH_STORE_H
#define FLASH_STORE_H

#include <stdint.h>

#define OPENFW_SETTINGS_ADDR   0x0803E000UL
#define OPENFW_SETTINGS_MAGIC  0x4F495053UL /* "OIPS" */
#define OPENFW_SETTINGS_VER    1U

typedef struct {
  uint32_t magic;
  uint16_t version;
  uint16_t reserved0;

  int32_t target_v_mv;
  int32_t target_a_ma;

  int32_t ovp_mv;
  int32_t ocp_ma;
  int32_t opp_mw;
  int32_t otp_dc;
  int32_t lvp_mv;

  uint8_t brightness;
  uint8_t buzzer;
  uint8_t language;        /* 0 = DE, 1 = EN */
  uint8_t user_cal_active; /* 0 = factory 3-seg only, 1 = fine-cal applied */

  int32_t user_vout_scale_permil; /* 1000 = 1.000x */
  int32_t user_vout_offset_mv;    /* 0 = 0 mV */

  int32_t preset_v_mv[6];
  int32_t preset_a_ma[6];

  uint8_t pulser_waveform; /* 0 = ramp, 1 = square */
  uint8_t pulser_auto_off;
  uint16_t pulser_cycles;  /* 0 = infinite */
  int32_t pulser_v_mv;
  int32_t pulser_a_ma;
  uint32_t pulser_rise_ms;
  uint32_t pulser_fall_ms;

  uint32_t crc32;
} openfw_settings_t;

void flash_store_defaults(openfw_settings_t *cfg);
uint8_t flash_store_load(openfw_settings_t *cfg);
uint8_t flash_store_save(const openfw_settings_t *cfg);

#endif /* FLASH_STORE_H */
