#include "input_ctrl.h"
#include "at32f415_regs.h"
#include "board_ips3608.h"

typedef struct {
  GPIO_TypeDef *port;
  uint8_t pin;
} key_pin_t;

static const key_pin_t k_keys[8] = {
  { GPIOB, 3U  }, /* K1: UP */
  { GPIOB, 5U  }, /* K2: DOWN */
  { GPIOC, 12U }, /* K3: LEFT */
  { GPIOC, 13U }, /* K4: RIGHT */
  { GPIOB, 4U  }, /* K5: V/A */
  { GPIOC, 15U }, /* K6: RUN/STOP */
  { GPIOC, 14U }, /* K7: BACK */
  { GPIOC, 9U  }  /* K8: ENC SW */
};

static uint8_t g_prev_enc = 0U;
static int8_t g_enc_accum = 0;
static int16_t g_enc_delta = 0;

static uint8_t g_key_stable = 0U;
static uint8_t g_key_last_raw = 0U;
static uint8_t g_key_edges = 0U;
static uint32_t g_key_debounce_ms = 0UL;
static uint32_t g_k7_press_start_ms = 0UL;
static uint8_t g_k7_pressed = 0U;

static uint8_t g_rep_key = 0U;
static uint32_t g_rep_start_ms = 0UL;
static uint32_t g_rep_next_ms = 0UL;

static uint8_t read_enc_ab(void) {
  uint8_t a = gpio_read(ENC_A_PORT, ENC_A_PIN);
  uint8_t b = gpio_read(ENC_B_PORT, ENC_B_PIN);
  return (uint8_t)((a << 1) | b);
}

static uint8_t read_keys_raw(void) {
  uint8_t mask = 0U;
  for (uint8_t i = 0U; i < 8U; i++) {
    if (gpio_read(k_keys[i].port, k_keys[i].pin) == 0U) {
      mask |= (uint8_t)(1U << i);
    }
  }
  return mask;
}

void input_init(void) {
  CRM->apb2en |= CRM_APB2_GPIOB | CRM_APB2_GPIOC;

  gpio_config_input_pu(ENC_A_PORT, ENC_A_PIN);
  gpio_config_input_pu(ENC_B_PORT, ENC_B_PIN);
  for (uint8_t i = 0U; i < 8U; i++) {
    gpio_config_input_pu(k_keys[i].port, k_keys[i].pin);
  }

  g_prev_enc = read_enc_ab();
  g_enc_accum = 0;
  g_enc_delta = 0;
  g_key_stable = 0U;
  g_key_last_raw = 0U;
  g_key_edges = 0U;
  g_key_debounce_ms = 0UL;
  g_k7_press_start_ms = 0UL;
  g_k7_pressed = 0U;
  g_rep_key = 0U;
  g_rep_start_ms = 0UL;
  g_rep_next_ms = 0UL;
}

void input_poll(uint32_t now_ms) {
  static const int8_t k_quad_lut[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
  };
  uint8_t cur_enc = read_enc_ab();
  uint8_t idx = (uint8_t)((g_prev_enc << 2) | cur_enc);
  int8_t step = k_quad_lut[idx];
  uint8_t raw;

  g_prev_enc = cur_enc;
  if (step != 0) {
    g_enc_accum = (int8_t)(g_enc_accum + step);
    if (g_enc_accum >= 4) {
      g_enc_delta--;
      g_enc_accum = 0;
    } else if (g_enc_accum <= -4) {
      g_enc_delta++;
      g_enc_accum = 0;
    }
  }

  raw = read_keys_raw();
  if (raw != g_key_last_raw) {
    g_key_last_raw = raw;
    g_key_debounce_ms = now_ms;
  } else if ((now_ms - g_key_debounce_ms) >= 20UL) {
    uint8_t newly_pressed = (uint8_t)(raw & (uint8_t)(~g_key_stable));
    g_key_edges |= newly_pressed;
    g_key_stable = raw;

    if ((raw & (1U << 6)) != 0U) {
      if (g_k7_pressed == 0U) {
        g_k7_pressed = 1U;
        g_k7_press_start_ms = now_ms;
      }
    } else {
      g_k7_pressed = 0U;
      g_k7_press_start_ms = 0UL;
    }
  }

  /* 2-stage accelerated auto-repeat for UP/DOWN/LEFT/RIGHT (bits 0..3) */
  {
    uint8_t dir_mask = (uint8_t)(g_key_stable & 0x0FU);
    if (dir_mask != 0U) {
      if (dir_mask != g_rep_key) {
        g_rep_key = dir_mask;
        g_rep_start_ms = now_ms;
        g_rep_next_ms = now_ms + 400UL;
      } else if ((int32_t)(now_ms - g_rep_next_ms) >= 0L) {
        uint32_t held = now_ms - g_rep_start_ms;
        g_key_edges |= g_rep_key;
        g_rep_next_ms = now_ms + ((held >= 1400UL) ? 45UL : 110UL);
      }
    } else {
      g_rep_key = 0U;
    }
  }
}

int16_t input_take_enc_delta(void) {
  int16_t d = g_enc_delta;
  g_enc_delta = 0;
  return d;
}

uint8_t input_take_edges(void) {
  uint8_t e = g_key_edges;
  g_key_edges = 0U;
  return e;
}

uint8_t input_raw_mask(void) {
  return g_key_stable;
}

uint32_t input_k7_held_ms(uint32_t now_ms) {
  if (g_k7_pressed == 0U) {
    return 0UL;
  }
  return now_ms - g_k7_press_start_ms;
}
