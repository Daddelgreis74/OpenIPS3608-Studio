#include "buck_ctrl.h"
#include "at32f415_regs.h"
#include "board_ips3608.h"
#include "system_at32f415.h"
#include "telemetry.h"

/* TMR3 @ 144 MHz, PR = 29999 -> 30000 counts = 4.8 kHz DAC filter PWM */
#define BUCK_PWM_PERIOD      30000UL
#define BUCK_PWM_MAX_CCR     29500UL

/* V1.9 default PWM calibration constants (from 0x0800FEE8 / 0x0800FF60) */
#define DEFAULT_KVSET_MILLI  752889L
#define DEFAULT_BVSET        867L
#define DEFAULT_KISET_MILLI  3521321L
#define DEFAULT_BISET        58L

#define CAL_FLASH_ADDR       0x0803FC00UL
#define CAL_MAGIC_U16        0x5555U

typedef struct {
  int32_t k_milli;
  int32_t b_counts;
} pwm_seg_t;

static pwm_seg_t g_vset_seg[3];
static int32_t g_kiset_milli = DEFAULT_KISET_MILLI;
static int32_t g_biset       = DEFAULT_BISET;
static int32_t g_v_trim_counts = 0L;
static int32_t g_last_target_v_mv = -1L;
static int32_t g_prev_vout_mv = 0L;
static uint32_t g_last_ccr1 = 0UL;
static uint32_t g_last_ccr2 = 0UL;
static uint8_t g_output_active = 0U;
static uint32_t g_pb0_release_ms = 0UL;
static uint8_t g_hw_fault_mask = 0U;
static uint8_t g_hw_fault_cnt = 0U;

static uint32_t read_flash_u32_le(uint32_t addr) {
  const volatile uint8_t *p = (const volatile uint8_t *)addr;
  return (uint32_t)p[0] |
         ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

static uint32_t calc_ccr(int32_t val_milli, int32_t k_milli, int32_t b_counts) {
  int32_t counts;
  if (val_milli < 0L) {
    val_milli = 0L;
  }
  counts = ((val_milli * (k_milli / 1000L)) / 1000L) +
           ((val_milli * (k_milli % 1000L)) / 1000000L) + b_counts;
  if (counts < 0L) {
    return 0UL;
  }
  if ((uint32_t)counts > BUCK_PWM_MAX_CCR) {
    return BUCK_PWM_MAX_CCR;
  }
  return (uint32_t)counts;
}

void buck_init(void) {
  uint16_t magic;

  g_output_active = 0U;
  g_pb0_release_ms = 0UL;
  g_prev_vout_mv = 0L;
  g_hw_fault_mask = 0U;
  g_hw_fault_cnt = 0U;
  board_safe_power_off();

  CRM->apb1en |= CRM_APB1_TMR3;
  CRM->apb2en |= CRM_APB2_GPIOA | CRM_APB2_GPIOB | CRM_APB2_GPIOC | CRM_APB2_GPIOF;

  /* Configure TMR3 CH1 (PA6 = VSET) & CH2 (PA7 = ISET): 4.8 kHz PWM Mode A */
  TMR3->ctrl1 = 0UL;
  TMR3->div   = 0UL;
  TMR3->pr    = BUCK_PWM_PERIOD - 1UL;
  TMR3->c1dt  = 0UL;
  TMR3->c2dt  = 0UL;
  TMR3->cm1   = (6UL << 4) | (1UL << 3) | (6UL << 12) | (1UL << 11);
  TMR3->cctrl = (1UL << 0) | (1UL << 4);
  TMR3->swevt = (1UL << 0);
  TMR3->ctrl1 = (1UL << 7) | (1UL << 0);

  for (uint8_t i = 0U; i < 3U; i++) {
    g_vset_seg[i].k_milli  = DEFAULT_KVSET_MILLI;
    g_vset_seg[i].b_counts = DEFAULT_BVSET;
  }
  g_kiset_milli = DEFAULT_KISET_MILLI;
  g_biset       = DEFAULT_BISET;

  magic = *(const volatile uint16_t *)CAL_FLASH_ADDR;
  if (magic == CAL_MAGIC_U16) {
    uint8_t seg_ok = 1U;
    pwm_seg_t tmp[3];

    for (uint8_t i = 0U; i < 3U; i++) {
      uint32_t off = 26UL + ((uint32_t)i * 8UL);
      tmp[i].k_milli  = f32_bits_to_milli(read_flash_u32_le(CAL_FLASH_ADDR + off));
      tmp[i].b_counts = f32_bits_to_milli(read_flash_u32_le(CAL_FLASH_ADDR + off + 4UL)) / 1000L;
      if ((tmp[i].k_milli < 500000L) || (tmp[i].k_milli > 1200000L) ||
          (tmp[i].b_counts < -3000L) || (tmp[i].b_counts > 3000L)) {
        seg_ok = 0U;
      }
    }
    if (seg_ok != 0U) {
      for (uint8_t i = 0U; i < 3U; i++) {
        g_vset_seg[i] = tmp[i];
      }
    }

    {
      int32_t ki = f32_bits_to_milli(read_flash_u32_le(CAL_FLASH_ADDR + 212UL));
      int32_t bi = f32_bits_to_milli(read_flash_u32_le(CAL_FLASH_ADDR + 216UL)) / 1000L;
      if ((ki >= 2000000L) && (ki <= 5000000L) && (bi >= -3000L) && (bi <= 3000L)) {
        g_kiset_milli = ki;
        g_biset       = bi;
      }
    }
  }
}

void buck_update_trim(uint8_t output_on, uint8_t mode_cv, int32_t target_v_mv, int32_t vout_mv) {
  int32_t err_mv;
  int32_t dv;
  int32_t step;

  if (output_on == 0U) {
    g_v_trim_counts = 0L;
    g_last_target_v_mv = -1L;
    g_prev_vout_mv = 0L;
    return;
  }

  if (target_v_mv != g_last_target_v_mv) {
    g_v_trim_counts = 0L;
    g_last_target_v_mv = target_v_mv;
    g_prev_vout_mv = vout_mv;
    return;
  }

  dv = vout_mv - g_prev_vout_mv;
  g_prev_vout_mv = vout_mv;
  if ((dv > 25L) || (dv < -25L)) {
    return;
  }

  if (mode_cv == 0U) {
    return;
  }

  err_mv = target_v_mv - vout_mv;
  if ((err_mv > -15L) && (err_mv < 15L)) {
    return;
  }

  step = err_mv / 4L;
  if (step == 0L) {
    step = (err_mv > 0L) ? 1L : -1L;
  } else if (step > 25L) {
    step = 25L;
  } else if (step < -25L) {
    step = -25L;
  }

  g_v_trim_counts += step;
  if (g_v_trim_counts > 600L) {
    g_v_trim_counts = 600L;
  } else if (g_v_trim_counts < -600L) {
    g_v_trim_counts = -600L;
  }
}

void buck_apply(uint8_t output_on, int32_t target_v_mv, int32_t target_a_ma) {
  uint8_t seg;

  if (output_on == 0U) {
    if (g_output_active != 0U) {
      uint32_t rel;
      g_output_active = 0U;
      gpio_clear(PWR_HOLD_PORT, PWR_HOLD_PIN);
      gpio_clear(BUCK_EN_PORT, BUCK_EN_PIN);
      gpio_set(GPIOF, 4U);
      gpio_set(GPIOF, 7U);
      gpio_clear(GPIOC, 0U);
      gpio_set(GPIOC, 1U);
      TMR3->c1dt = 0UL;
      TMR3->c2dt = 0UL;
      g_last_ccr1 = 0UL;
      g_last_ccr2 = 0UL;
      gpio_clear(BUCK_VSET_PORT, BUCK_VSET_PIN);
      gpio_clear(BUCK_ISET_PORT, BUCK_ISET_PIN);
      gpio_config_pin(BUCK_VSET_PORT, BUCK_VSET_PIN, GPIO_CFG_OUT_PP_50);
      gpio_config_pin(BUCK_ISET_PORT, BUCK_ISET_PIN, GPIO_CFG_OUT_PP_50);
      delay_ms(50U);
      gpio_clear(GPIOF, 6U);
      rel = millis() + 400UL;
      g_pb0_release_ms = (rel != 0UL) ? rel : 1UL;
    } else {
      gpio_clear(BUCK_EN_PORT, BUCK_EN_PIN);
      gpio_set(GPIOF, 4U);
      gpio_clear(GPIOF, 6U);
      gpio_set(GPIOF, 7U);
      TMR3->c1dt = 0UL;
      TMR3->c2dt = 0UL;
      g_last_ccr1 = 0UL;
      g_last_ccr2 = 0UL;
      gpio_clear(BUCK_VSET_PORT, BUCK_VSET_PIN);
      gpio_clear(BUCK_ISET_PORT, BUCK_ISET_PIN);
      gpio_config_pin(BUCK_VSET_PORT, BUCK_VSET_PIN, GPIO_CFG_OUT_PP_50);
      gpio_config_pin(BUCK_ISET_PORT, BUCK_ISET_PIN, GPIO_CFG_OUT_PP_50);
      if ((g_pb0_release_ms != 0UL) && ((int32_t)(millis() - g_pb0_release_ms) >= 0L)) {
        gpio_set(PWR_HOLD_PORT, PWR_HOLD_PIN);
        g_pb0_release_ms = 0UL;
      }
    }
    return;
  }

  if (target_v_mv < 10000L) {
    seg = 0U;
  } else if (target_v_mv < 25000L) {
    seg = 1U;
  } else {
    seg = 2U;
  }

  g_last_ccr1 = calc_ccr(target_v_mv, g_vset_seg[seg].k_milli, g_vset_seg[seg].b_counts + g_v_trim_counts);
  g_last_ccr2 = calc_ccr(target_a_ma, g_kiset_milli, g_biset);
  if ((target_a_ma > 0L) && (g_last_ccr2 < 150UL)) {
    g_last_ccr2 = 150UL;
  }

  if (g_output_active == 0U) {
    /* V1.9 turn-on sequence (0x0800DE00 + 0x0800FC08) with PB0 latch reset & soft-start */
    g_pb0_release_ms = 0UL;
    g_hw_fault_cnt = 0U;
    gpio_set(GPIOF, 6U);
    delay_ms(20U);
    gpio_clear(GPIOF, 6U);
    gpio_clear(PWR_HOLD_PORT, PWR_HOLD_PIN);
    delay_ms(10U);
    gpio_set(PWR_HOLD_PORT, PWR_HOLD_PIN);
    delay_ms(5U);
    gpio_set(GPIOF, 6U);
    gpio_clear(GPIOF, 7U);
    delay_ms(10U);

    TMR3->c1dt = 0UL;
    TMR3->c2dt = g_last_ccr2;
    gpio_config_pin(BUCK_VSET_PORT, BUCK_VSET_PIN, GPIO_CFG_MUX_PP_50);
    gpio_config_pin(BUCK_ISET_PORT, BUCK_ISET_PIN, GPIO_CFG_MUX_PP_50);
    TMR3->swevt = (1UL << 0);
    delay_ms(10U);

    gpio_clear(GPIOF, 4U);
    gpio_set(BUCK_EN_PORT, BUCK_EN_PIN);
    for (uint32_t s = 1UL; s <= 10UL; s++) {
      TMR3->c1dt = (g_last_ccr1 * s) / 10UL;
      delay_ms(2U);
    }

    gpio_clear(GPIOC, 1U);
    gpio_set(GPIOC, 0U);
    g_output_active = 1U;
  } else {
    TMR3->c1dt = g_last_ccr1;
    TMR3->c2dt = g_last_ccr2;
  }
}

uint8_t buck_poll_hw_fault(uint8_t output_on) {
  uint8_t flt = 0U;

  if (gpio_read(GPIOF, 5U) != 0U) {
    flt |= HW_FLT_OVP_BIT;
  }
  if (gpio_read(GPIOB, 1U) != 0U) {
    flt |= HW_FLT_OCP_BIT;
  }
  if (gpio_read(GPIOB, 11U) != 0U) {
    flt |= HW_FLT_SCP_BIT;
  }
  g_hw_fault_mask = flt;

  if ((output_on == 0U) || (g_output_active == 0U)) {
    g_hw_fault_cnt = 0U;
    return 0U;
  }

  if (flt != 0U) {
    if (g_hw_fault_cnt < 10U) {
      g_hw_fault_cnt++;
    }
    /* Require 3 consecutive polls (~3 ms) to ignore switching spikes */
    if (g_hw_fault_cnt >= 3U) {
      buck_apply(0U, 0L, 0L);
      if ((flt & HW_FLT_OVP_BIT) != 0U) {
        return 1U; /* OVP */
      }
      if ((flt & HW_FLT_OCP_BIT) != 0U) {
        return 2U; /* OCP */
      }
      return 5U; /* LVP / SCP */
    }
  } else {
    g_hw_fault_cnt = 0U;
  }

  return 0U;
}

void buck_set_fan(uint8_t on) {
  if (on != 0U) {
    gpio_set(FAN_PORT, FAN_PIN);
  } else {
    gpio_clear(FAN_PORT, FAN_PIN);
  }
}

void buck_beep_pulse(uint8_t level) {
  if (level == 0U) {
    return;
  }
  /* Passive piezo resonance verified from V1.9 TMR4 (PSC=143, ARR=380 -> 2.63 kHz) */
  for (uint16_t i = 0U; i < 120U; i++) {
    gpio_set(BUZZER_PORT, BUZZER_PIN);
    delay_us(190U);
    gpio_clear(BUZZER_PORT, BUZZER_PIN);
    delay_us(190U);
  }
}

void buck_beep_short(uint8_t level) {
  if (level == 0U) {
    return;
  }
  /* Crisp ~59 ms chirp at 2.70 kHz for Pulser ON edge */
  for (uint16_t i = 0U; i < 160U; i++) {
    gpio_set(BUZZER_PORT, BUZZER_PIN);
    delay_us(185U);
    gpio_clear(BUZZER_PORT, BUZZER_PIN);
    delay_us(185U);
  }
}

uint32_t buck_last_ccr1(void) {
  return g_last_ccr1;
}

uint32_t buck_last_ccr2(void) {
  return g_last_ccr2;
}

int32_t buck_last_trim(void) {
  return g_v_trim_counts;
}

uint8_t buck_hw_fault_mask(void) {
  return g_hw_fault_mask;
}
