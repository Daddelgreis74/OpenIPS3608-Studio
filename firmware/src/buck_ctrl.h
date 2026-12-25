#ifndef BUCK_CTRL_H
#define BUCK_CTRL_H

#include <stdint.h>

#define HW_FLT_OVP_BIT  (1U << 0) /* PF5 */
#define HW_FLT_OCP_BIT  (1U << 1) /* PB1 */
#define HW_FLT_SCP_BIT  (1U << 2) /* PB11 */

void buck_init(void);
void buck_update_trim(uint8_t output_on, uint8_t mode_cv, int32_t target_v_mv, int32_t vout_mv);
void buck_apply(uint8_t output_on, int32_t target_v_mv, int32_t target_a_ma);
uint8_t buck_poll_hw_fault(uint8_t output_on);

void buck_set_fan(uint8_t on);
void buck_beep_pulse(uint8_t level);
void buck_beep_short(uint8_t level);

uint32_t buck_last_ccr1(void);
uint32_t buck_last_ccr2(void);
int32_t buck_last_trim(void);
uint8_t buck_hw_fault_mask(void);

#endif /* BUCK_CTRL_H */
