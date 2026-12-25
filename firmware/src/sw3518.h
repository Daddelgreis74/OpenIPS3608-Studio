#ifndef SW3518_H
#define SW3518_H

#include <stdint.h>

#define SW3518_MODE_AUTO   0U /* All fast-charge protocols up to 20V + PPS */
#define SW3518_MODE_5V     1U /* Pure 5V safe mode (fast-charge disabled) */
#define SW3518_MODE_PD9    2U /* PD only, 9V max */
#define SW3518_MODE_PD12   3U /* PD only, 12V max */
#define SW3518_MODE_PD20   4U /* PD only, 20V + PPS max */

typedef struct {
  uint8_t  detected;
  uint8_t  ic_version;
  uint8_t  port_mask;   /* bit 0 = USB-C active, bit 1 = USB-A active */
  uint8_t  protocol;    /* 0..11 (SW3518S reg 0x06 low nibble) */
  uint8_t  pd_ver;      /* 1..3 */
  uint16_t vin_mv;
  uint16_t vout_mv;
  uint16_t iout_c_ma;
  uint16_t iout_a_ma;
  uint32_t power_mw;
  uint8_t  cfg_mode;    /* 0..4 */
  uint16_t cfg_max_ma;  /* 500..3000 */
} sw3518_status_t;

void sw3518_init(uint8_t mode, uint16_t max_ma);
void sw3518_poll(void);
void sw3518_apply_config(uint8_t mode, uint16_t max_ma);
void sw3518_pd_reset(void);
const sw3518_status_t *sw3518_status(void);
const char *sw3518_proto_name(uint8_t proto);

#endif /* SW3518_H */
