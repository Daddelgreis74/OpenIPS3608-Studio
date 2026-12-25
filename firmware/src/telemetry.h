#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdint.h>
#include "board_ips3608.h"

typedef struct {
  uint16_t raw[ADC_CH_COUNT];
  int32_t vin_mv;
  int32_t vout_mv;
  int32_t iout_ma;
  int32_t power_mw;
  int32_t temp_dc;    /* 0.1 C units (e.g. 253 = 25.3 C) */
  uint8_t cal_valid;  /* 1 = 3-seg factory cal loaded, 0 = default */
  uint8_t hw_cc_mode; /* 1 = PA2 hardware CC mode sense active, 0 = CV */
} telemetry_t;

void telemetry_init(void);
void telemetry_set_user_cal(uint8_t active, int32_t scale_permil, int32_t offset_mv);
void telemetry_sample(telemetry_t *out);

int32_t f32_bits_to_milli(uint32_t bits);
uint32_t milli_to_f32_bits(int32_t milli);

#endif /* TELEMETRY_H */
