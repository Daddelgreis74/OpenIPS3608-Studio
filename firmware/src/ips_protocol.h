#ifndef IPS_PROTOCOL_H
#define IPS_PROTOCOL_H

#include <stdint.h>
#include "telemetry.h"
#include "flash_store.h"

typedef struct {
  uint8_t connected;
  uint8_t output_on;
  uint8_t mode_cv;
  uint8_t protection;
  uint8_t brightness;
  uint8_t buzzer;
  uint8_t metering;
  uint32_t rx_packets;
  uint32_t tx_packets;
  uint32_t target_v_bits;  /* IEEE-754 float32 bits */
  uint32_t target_a_bits;
  uint32_t ovp_bits;
  uint32_t ocp_bits;
  uint32_t opp_bits;
  uint32_t otp_bits;
  uint32_t lvp_bits;
} ips_state_t;

void ips_protocol_init(void);
void ips_protocol_poll(const telemetry_t *tel);
const ips_state_t *ips_protocol_state(void);

uint8_t ips_protocol_output_on(void);
uint8_t ips_protocol_buzzer(void);
int32_t ips_protocol_target_v_mv(void);
int32_t ips_protocol_target_a_ma(void);
int32_t ips_protocol_ovp_mv(void);
int32_t ips_protocol_ocp_ma(void);
int32_t ips_protocol_opp_mw(void);
int32_t ips_protocol_otp_dc(void);
int32_t ips_protocol_lvp_mv(void);

void ips_protocol_set_output(uint8_t on);
void ips_protocol_set_buzzer(uint8_t on);
void ips_protocol_load_preset(uint8_t slot);
void ips_protocol_adjust_target_v_mv(int32_t delta_mv);
void ips_protocol_adjust_target_a_ma(int32_t delta_ma);
void ips_protocol_set_mode_cv(uint8_t cv);
void ips_protocol_set_protection(uint8_t code);
void ips_protocol_clear_protection(void);
void ips_protocol_accumulate(int32_t vout_mv, int32_t iout_ma, uint32_t dt_ms);

void ips_protocol_load_settings(const openfw_settings_t *cfg);
void ips_protocol_export_settings(openfw_settings_t *cfg);
uint8_t ips_protocol_take_settings_dirty(void);
uint8_t ips_protocol_take_pulser_dirty(void);
void ips_protocol_notify_pulser_status(void);

#endif /* IPS_PROTOCOL_H */
