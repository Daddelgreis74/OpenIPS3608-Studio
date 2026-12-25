#ifndef PULSER_H
#define PULSER_H

#include <stdint.h>
#include "flash_store.h"

typedef struct {
  uint8_t waveform;   /* 0 = ramp, 1 = square */
  uint8_t auto_off;
  uint8_t beep;       /* 0 = off, 1 = beep on pulse ON */
  uint16_t cycles;    /* 0 = infinite */
  int32_t v_mv;
  int32_t a_ma;
  uint32_t rise_ms;
  uint32_t fall_ms;
} pulser_cfg_t;

void pulser_init(const openfw_settings_t *cfg);
void pulser_export(openfw_settings_t *cfg);
pulser_cfg_t *pulser_config(void);

uint8_t pulser_is_running(void);
void pulser_start(uint32_t now_ms);
void pulser_stop(void);
void pulser_tick(uint32_t now_ms, uint8_t *out_on, int32_t *out_v_mv, int32_t *out_a_ma);
uint8_t pulser_take_pulse_edge(void);
uint8_t pulser_last_out_on(void);
uint32_t pulser_cycle(void);

#endif /* PULSER_H */
