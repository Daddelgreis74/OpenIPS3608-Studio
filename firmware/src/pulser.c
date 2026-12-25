#include "pulser.h"

static pulser_cfg_t g_cfg;
static uint8_t g_running = 0U;
static uint32_t g_start_ms = 0UL;
static uint32_t g_cycle = 0UL;
static uint8_t g_last_out_on = 0U;
static uint32_t g_last_cycle = 0xFFFFFFFFUL;
static uint8_t g_pulse_edge = 0U;

static uint32_t clamp_u32(uint32_t v, uint32_t lo, uint32_t hi) {
  if (v < lo) {
    return lo;
  }
  if (v > hi) {
    return hi;
  }
  return v;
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

void pulser_init(const openfw_settings_t *cfg) {
  g_cfg.waveform = (cfg->pulser_waveform != 0U) ? 1U : 0U;
  g_cfg.auto_off = ((cfg->pulser_auto_off & 0x01U) != 0U) ? 1U : 0U;
  g_cfg.beep     = ((cfg->pulser_auto_off & 0x02U) == 0U) ? 1U : 0U;
  g_cfg.cycles   = (cfg->pulser_cycles <= 999U) ? cfg->pulser_cycles : 0U;
  g_cfg.v_mv     = clamp_i32(cfg->pulser_v_mv, 0L, 36000L);
  g_cfg.a_ma     = clamp_i32(cfg->pulser_a_ma, 0L, 8200L);
  g_cfg.rise_ms  = clamp_u32(cfg->pulser_rise_ms, 200UL, 60000UL);
  g_cfg.fall_ms  = clamp_u32(cfg->pulser_fall_ms, 200UL, 60000UL);
  g_running = 0U;
  g_start_ms = 0UL;
  g_cycle = 0UL;
  g_last_out_on = 0U;
  g_last_cycle = 0xFFFFFFFFUL;
  g_pulse_edge = 0U;
}

void pulser_export(openfw_settings_t *cfg) {
  cfg->pulser_waveform = g_cfg.waveform;
  cfg->pulser_auto_off = (uint8_t)(((g_cfg.auto_off != 0U) ? 1U : 0U) |
                                   ((g_cfg.beep == 0U) ? 2U : 0U));
  cfg->pulser_cycles   = g_cfg.cycles;
  cfg->pulser_v_mv     = g_cfg.v_mv;
  cfg->pulser_a_ma     = g_cfg.a_ma;
  cfg->pulser_rise_ms  = g_cfg.rise_ms;
  cfg->pulser_fall_ms  = g_cfg.fall_ms;
}

pulser_cfg_t *pulser_config(void) {
  return &g_cfg;
}

uint8_t pulser_is_running(void) {
  return g_running;
}

void pulser_start(uint32_t now_ms) {
  if ((g_cfg.v_mv <= 0L) && (g_cfg.a_ma <= 0L)) {
    g_running = 0U;
    return;
  }
  g_cfg.rise_ms = clamp_u32(g_cfg.rise_ms, 200UL, 60000UL);
  g_cfg.fall_ms = clamp_u32(g_cfg.fall_ms, 200UL, 60000UL);
  g_start_ms = now_ms;
  g_cycle = 0UL;
  g_last_out_on = 0U;
  g_last_cycle = 0xFFFFFFFFUL;
  g_pulse_edge = 0U;
  g_running = 1U;
}

void pulser_stop(void) {
  g_running = 0U;
  g_last_out_on = 0U;
  g_last_cycle = 0xFFFFFFFFUL;
  g_pulse_edge = 0U;
}

void pulser_tick(uint32_t now_ms, uint8_t *out_on, int32_t *out_v_mv, int32_t *out_a_ma) {
  uint32_t period;
  uint32_t elapsed;
  uint32_t cycle_now;
  uint32_t phase;

  if (g_running == 0U) {
    *out_on = 0U;
    *out_v_mv = 0L;
    *out_a_ma = 0L;
    g_last_out_on = 0U;
    return;
  }

  period = g_cfg.rise_ms + g_cfg.fall_ms;
  if (period < 400UL) {
    period = 400UL;
  }

  elapsed = now_ms - g_start_ms;
  cycle_now = elapsed / period;
  phase = elapsed % period;
  g_cycle = cycle_now + 1UL;

  if ((g_cfg.cycles > 0U) && (cycle_now >= (uint32_t)g_cfg.cycles)) {
    g_running = 0U;
    *out_on = 0U;
    *out_v_mv = 0L;
    *out_a_ma = 0L;
    g_last_out_on = 0U;
    return;
  }

  if (g_cfg.waveform == 1U) {
    /* Square wave: ON for rise_ms, OFF pause for fall_ms */
    if (phase < g_cfg.rise_ms) {
      *out_on = 1U;
      *out_v_mv = g_cfg.v_mv;
      *out_a_ma = g_cfg.a_ma;
    } else {
      *out_on = 0U;
      *out_v_mv = g_cfg.v_mv;
      *out_a_ma = g_cfg.a_ma;
    }
  } else {
    /* Ramp wave: linear rise over rise_ms, linear fall + cool trough over fall_ms */
    if (phase < g_cfg.rise_ms) {
      uint32_t pct = (phase * 100UL) / g_cfg.rise_ms;
      if (pct < 5UL) {
        pct = 5UL;
      } else if (pct > 100UL) {
        pct = 100UL;
      }
      *out_on = 1U;
      *out_v_mv = (g_cfg.v_mv * (int32_t)pct) / 100L;
      *out_a_ma = (g_cfg.a_ma * (int32_t)pct) / 100L;
    } else {
      uint32_t rem = g_cfg.fall_ms - (phase - g_cfg.rise_ms);
      uint32_t pct = (rem * 100UL) / g_cfg.fall_ms;
      if (pct < 5UL) {
        *out_on = 0U;
        *out_v_mv = 0L;
        *out_a_ma = 0L;
      } else {
        *out_on = 1U;
        *out_v_mv = (g_cfg.v_mv * (int32_t)pct) / 100L;
        *out_a_ma = (g_cfg.a_ma * (int32_t)pct) / 100L;
      }
    }
  }

  if ((*out_on != 0U) && ((g_last_out_on == 0U) || (cycle_now != g_last_cycle))) {
    g_pulse_edge = 1U;
  }
  g_last_out_on = *out_on;
  g_last_cycle = cycle_now;
}

uint8_t pulser_take_pulse_edge(void) {
  uint8_t e = g_pulse_edge;
  g_pulse_edge = 0U;
  return e;
}

uint8_t pulser_last_out_on(void) {
  return g_last_out_on;
}

uint32_t pulser_cycle(void) {
  return g_cycle;
}
