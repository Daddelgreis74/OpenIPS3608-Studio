#include "telemetry.h"
#include "adc_monitor.h"

#define CAL_FLASH_ADDR       0x0803FC00UL
#define CAL_MAGIC_U16        0x5555U

/* Verified fallback calibration constants */
#define DEFAULT_KVIN_MILLI   11575L
#define DEFAULT_BVIN_MILLI   0L
#define DEFAULT_KVOUT_MILLI  9741L
#define DEFAULT_BVOUT_MILLI  -1011L
#define DEFAULT_KIOUT_MILLI  2098L
#define DEFAULT_BIOUT_MILLI  0L

typedef struct {
  int32_t k_milli;
  int32_t b_milli;
} cal_seg_t;

static cal_seg_t g_vout_seg[3];
static int32_t g_kvin_milli  = DEFAULT_KVIN_MILLI;
static int32_t g_bvin_milli  = DEFAULT_BVIN_MILLI;
static int32_t g_kiout_milli = DEFAULT_KIOUT_MILLI;
static int32_t g_biout_milli = DEFAULT_BIOUT_MILLI;
static uint8_t g_cal_valid   = 0U;

static uint8_t g_user_cal_active       = 0U;
static int32_t g_user_vout_scale_pm    = 1000L;
static int32_t g_user_vout_offset_mv   = 0L;

static int32_t g_ema_vout_mv = 0L;
static int32_t g_ema_iout_ma = 0L;
static int32_t g_disp_vout_mv = 0L;
static int32_t g_disp_iout_ma = 0L;
static uint8_t g_ema_init = 0U;

static uint32_t read_flash_u32_le(uint32_t addr) {
  const volatile uint8_t *p = (const volatile uint8_t *)addr;
  return (uint32_t)p[0] |
         ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

int32_t f32_bits_to_milli(uint32_t bits) {
  uint32_t sign = (bits >> 31) & 1UL;
  int32_t exp   = (int32_t)((bits >> 23) & 0xFFUL) - 127;
  uint32_t mant = bits & 0x7FFFFFUL;
  uint32_t val;

  if ((bits & 0x7FFFFFFFUL) == 0UL) {
    return 0L;
  }
  if (exp > 16 || exp < -20) {
    return 0L;
  }

  mant |= 0x800000UL;
  /* Scale mantissa (23 fractional bits) by 1000 * 2^exp using 32-bit safe shifts */
  if (exp >= 0) {
    val = ((mant * 125UL) >> (20 - exp));
  } else {
    int32_t sh = 20 - exp;
    if (sh >= 31) {
      val = 0UL;
    } else {
      val = ((mant * 125UL) >> sh);
    }
  }

  return (sign != 0UL) ? -(int32_t)val : (int32_t)val;
}

uint32_t milli_to_f32_bits(int32_t milli) {
  uint32_t sign = 0UL;
  uint32_t mag;
  uint32_t q;
  uint32_t rem;
  int32_t exp = 23;
  uint32_t mant;

  if (milli == 0L) {
    return 0UL;
  }
  if (milli < 0L) {
    sign = 1UL;
    mag = (uint32_t)(-milli);
  } else {
    mag = (uint32_t)milli;
  }

  /* Compute fixed-point val = mag * 2^23 / 1000 without 64-bit division */
  q = mag / 1000UL;
  rem = mag % 1000UL;
  if (q >= 256UL) {
    /* Shift down first to keep 32-bit headroom */
    while (q >= 256UL) {
      q >>= 1;
      rem >>= 1;
      exp++;
    }
  }
  mant = (q << 23) + ((rem << 23) / 1000UL);
  if (mant == 0UL) {
    return 0UL;
  }

  while (mant >= 0x1000000UL) {
    mant >>= 1;
    exp++;
  }
  while (mant < 0x800000UL) {
    mant <<= 1;
    exp--;
  }

  return (sign << 31) | ((uint32_t)(exp + 127 - 23) << 23) | (mant & 0x7FFFFFUL);
}

static int32_t apply_linear_u16(uint16_t raw, int32_t k_milli, int32_t b_milli) {
  int32_t r = (int32_t)raw;
  int32_t k_whole = k_milli / 1000L;
  int32_t k_frac  = k_milli % 1000L;
  int32_t mv = (r * k_whole) + ((r * k_frac) / 1000L) + b_milli;
  return (mv < 0L) ? 0L : mv;
}

static int32_t estimate_temp_dc(uint16_t raw) {
  /* NTC divider approximation around 25 C (ADC ~1900..2200) */
  int32_t diff = 2048L - (int32_t)raw;
  int32_t dc = 250L + (diff / 6L);
  if (dc < -200L) {
    dc = -200L;
  } else if (dc > 1250L) {
    dc = 1250L;
  }
  return dc;
}

void telemetry_init(void) {
  uint16_t magic = *(const volatile uint16_t *)CAL_FLASH_ADDR;

  for (uint8_t i = 0U; i < 3U; i++) {
    g_vout_seg[i].k_milli = DEFAULT_KVOUT_MILLI;
    g_vout_seg[i].b_milli = DEFAULT_BVOUT_MILLI;
  }
  g_kvin_milli  = DEFAULT_KVIN_MILLI;
  g_bvin_milli  = DEFAULT_BVIN_MILLI;
  g_kiout_milli = DEFAULT_KIOUT_MILLI;
  g_biout_milli = DEFAULT_BIOUT_MILLI;
  g_cal_valid   = 0U;
  g_ema_init    = 0U;

  if (magic == CAL_MAGIC_U16) {
    uint8_t ok = 1U;
    cal_seg_t tmp[3];

    for (uint8_t i = 0U; i < 3U; i++) {
      uint32_t off = 2UL + ((uint32_t)i * 8UL);
      tmp[i].k_milli = f32_bits_to_milli(read_flash_u32_le(CAL_FLASH_ADDR + off));
      tmp[i].b_milli = f32_bits_to_milli(read_flash_u32_le(CAL_FLASH_ADDR + off + 4UL));
      if ((tmp[i].k_milli < 8000L) || (tmp[i].k_milli > 18000L) ||
          (tmp[i].b_milli < -10000L) || (tmp[i].b_milli > 10000L)) {
        ok = 0U;
      }
    }
    if (ok != 0U) {
      for (uint8_t i = 0U; i < 3U; i++) {
        /* Convert factory V/V_adc to mV/ADC_count with measured bench reference offset */
        g_vout_seg[i].k_milli = (tmp[i].k_milli * 820L) / 1024L;
        g_vout_seg[i].b_milli = tmp[i].b_milli - 70L;
      }
      g_cal_valid = 1U;
    }

    {
      int32_t ik = f32_bits_to_milli(read_flash_u32_le(CAL_FLASH_ADDR + 50UL));
      int32_t ib = f32_bits_to_milli(read_flash_u32_le(CAL_FLASH_ADDR + 54UL));
      if ((ik >= 1500L) && (ik <= 4500L) && (ib >= -500L) && (ib <= 500L)) {
        g_kiout_milli = (ik * 825L) / 1024L;
        g_biout_milli = ib;
      }
    }
  }
}

void telemetry_set_user_cal(uint8_t active, int32_t scale_permil, int32_t offset_mv) {
  if ((scale_permil < 800L) || (scale_permil > 1200L)) {
    scale_permil = 1000L;
  }
  if ((offset_mv < -2000L) || (offset_mv > 2000L)) {
    offset_mv = 0L;
  }
  g_user_cal_active     = (active != 0U) ? 1U : 0U;
  g_user_vout_scale_pm  = scale_permil;
  g_user_vout_offset_mv = offset_mv;
}

void telemetry_sample(telemetry_t *out) {
  uint32_t sum[ADC_CH_COUNT];
  uint16_t tmp[ADC_CH_COUNT];
  int32_t vout_raw_mv;
  int32_t iout_raw_ma;
  uint8_t seg;

  for (uint8_t ch = 0U; ch < ADC_CH_COUNT; ch++) {
    sum[ch] = 0UL;
  }

  /* 8x oversampling to suppress switching ripple */
  for (uint8_t s = 0U; s < 8U; s++) {
    adc_read_all(tmp);
    for (uint8_t ch = 0U; ch < ADC_CH_COUNT; ch++) {
      sum[ch] += (uint32_t)tmp[ch];
    }
  }

  for (uint8_t ch = 0U; ch < ADC_CH_COUNT; ch++) {
    out->raw[ch] = (uint16_t)(sum[ch] >> 3);
  }

  /* Segment selection for Vout (PA3 = ch 2, verified against V1.9 @ 0x0800785A) */
  if (out->raw[2] < 1100U) {
    seg = 0U;
  } else if (out->raw[2] < 2600U) {
    seg = 1U;
  } else {
    seg = 2U;
  }

  out->vin_mv = apply_linear_u16(out->raw[5], g_kvin_milli, g_bvin_milli);
  vout_raw_mv = apply_linear_u16(out->raw[2], g_vout_seg[seg].k_milli, g_vout_seg[seg].b_milli);
  if (g_user_cal_active != 0U) {
    vout_raw_mv = ((vout_raw_mv * g_user_vout_scale_pm) / 1000L) + g_user_vout_offset_mv;
    if (vout_raw_mv < 0L) {
      vout_raw_mv = 0L;
    }
  }
  iout_raw_ma = apply_linear_u16(out->raw[3], g_kiout_milli, g_biout_milli);

  /* EMA (alpha = 1/4) + display hysteresis (6 mV / 6 mA) for jitter-free readout */
  if (g_ema_init == 0U) {
    g_ema_vout_mv = vout_raw_mv;
    g_ema_iout_ma = iout_raw_ma;
    g_disp_vout_mv = vout_raw_mv;
    g_disp_iout_ma = iout_raw_ma;
    g_ema_init = 1U;
  } else {
    g_ema_vout_mv += (vout_raw_mv - g_ema_vout_mv) / 4L;
    g_ema_iout_ma += (iout_raw_ma - g_ema_iout_ma) / 4L;
    if ((g_ema_vout_mv - g_disp_vout_mv > 6L) || (g_disp_vout_mv - g_ema_vout_mv > 6L)) {
      g_disp_vout_mv = g_ema_vout_mv;
    }
    if ((g_ema_iout_ma - g_disp_iout_ma > 6L) || (g_disp_iout_ma - g_ema_iout_ma > 6L)) {
      g_disp_iout_ma = g_ema_iout_ma;
    }
  }

  out->vout_mv   = (g_disp_vout_mv < 0L) ? 0L : g_disp_vout_mv;
  out->iout_ma   = (g_disp_iout_ma < 30L) ? 0L : g_disp_iout_ma;
  out->power_mw  = (out->vout_mv / 10L) * (out->iout_ma / 100L);
  out->temp_dc    = estimate_temp_dc(out->raw[4]);
  out->cal_valid  = g_cal_valid;
  out->hw_cc_mode = (out->raw[1] > 620U) ? 1U : 0U;
}
