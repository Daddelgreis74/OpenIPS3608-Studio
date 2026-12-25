#include "sw3518.h"
#include "at32f415_regs.h"
#include "system_at32f415.h"

/* Verified soft-I2C pins from stock V1.9 @ 0x08019BA0 */
#define SW_SCL_PORT       GPIOC
#define SW_SCL_PIN        2U
#define SW_SDA_PORT       GPIOB
#define SW_SDA_PIN        7U

#define SW_ADDR_W         0x78U /* 7-bit 0x3C << 1 | 0 */
#define SW_ADDR_R         0x79U /* 7-bit 0x3C << 1 | 1 */

#define SW_REG_VERSION    0x01U
#define SW_REG_FCX_STS    0x06U
#define SW_REG_PORT_STS   0x08U
#define SW_REG_I2C_EN     0x12U
#define SW_REG_I2C_CTRL   0x13U
#define SW_REG_ADC_TYPE   0x3AU
#define SW_REG_ADC_BUF_H  0x3BU
#define SW_REG_ADC_BUF_L  0x3CU
#define SW_REG_PD_REQ     0x70U
#define SW_REG_PD_RENEG   0x73U
#define SW_REG_PD_CONF1   0xB0U /* 5V */
#define SW_REG_PD_CONF2   0xB1U /* 9V */
#define SW_REG_PD_CONF3   0xB2U /* 12V */
#define SW_REG_PD_CONF4   0xB3U /* 15V */
#define SW_REG_PD_CONF5   0xB4U /* 20V */
#define SW_REG_PD_CONF6   0xB5U /* PPS1 */
#define SW_REG_PD_CONF7   0xB6U /* PPS2 */
#define SW_REG_PD_CONF8   0xB7U /* Rail enable mask */
#define SW_REG_QC_CONF1   0xB9U
#define SW_REG_QC_CONF2   0xBAU
#define SW_REG_INIT_D2    0xD2U

static sw3518_status_t g_sw;

static void i2c_delay(void) {
  /* ~3-4 us at 144 MHz -> ~100 kHz soft-I2C */
  for (volatile uint32_t i = 0UL; i < 120UL; i++) {
    __asm__ volatile ("nop");
  }
}

static void sda_out_mode(void) {
  gpio_config_pin(SW_SDA_PORT, SW_SDA_PIN, GPIO_CFG_OUT_PP_50);
}

static void sda_in_mode(void) {
  /* Input pull-up (ODT=1 selects pull-up on AT32F415) */
  gpio_set(SW_SDA_PORT, SW_SDA_PIN);
  gpio_config_pin(SW_SDA_PORT, SW_SDA_PIN, GPIO_CFG_IN_PUPD);
}

static void scl_hi(void) { gpio_set(SW_SCL_PORT, SW_SCL_PIN); }
static void scl_lo(void) { gpio_clear(SW_SCL_PORT, SW_SCL_PIN); }
static void sda_hi(void) { gpio_set(SW_SDA_PORT, SW_SDA_PIN); }
static void sda_lo(void) { gpio_clear(SW_SDA_PORT, SW_SDA_PIN); }

static void i2c_start(void) {
  sda_out_mode();
  sda_hi();
  scl_hi();
  i2c_delay();
  sda_lo();
  i2c_delay();
  scl_lo();
  i2c_delay();
}

static void i2c_stop(void) {
  sda_out_mode();
  scl_lo();
  sda_lo();
  i2c_delay();
  scl_hi();
  i2c_delay();
  sda_hi();
  i2c_delay();
}

static uint8_t i2c_write_byte(uint8_t b) {
  uint8_t ack;
  sda_out_mode();
  for (uint8_t i = 0U; i < 8U; i++) {
    if ((b & 0x80U) != 0U) {
      sda_hi();
    } else {
      sda_lo();
    }
    i2c_delay();
    scl_hi();
    i2c_delay();
    scl_lo();
    b = (uint8_t)(b << 1);
  }
  sda_in_mode();
  i2c_delay();
  scl_hi();
  i2c_delay();
  ack = (gpio_read(SW_SDA_PORT, SW_SDA_PIN) == 0U) ? 1U : 0U;
  scl_lo();
  i2c_delay();
  return ack;
}

static uint8_t i2c_read_byte(uint8_t send_ack) {
  uint8_t val = 0U;
  sda_in_mode();
  for (uint8_t i = 0U; i < 8U; i++) {
    val = (uint8_t)(val << 1);
    scl_lo();
    i2c_delay();
    scl_hi();
    i2c_delay();
    if (gpio_read(SW_SDA_PORT, SW_SDA_PIN) != 0U) {
      val |= 1U;
    }
  }
  scl_lo();
  sda_out_mode();
  if (send_ack != 0U) {
    sda_lo();
  } else {
    sda_hi();
  }
  i2c_delay();
  scl_hi();
  i2c_delay();
  scl_lo();
  i2c_delay();
  return val;
}

static uint8_t sw_read_reg(uint8_t reg, uint8_t *out_val) {
  i2c_start();
  if (i2c_write_byte(SW_ADDR_W) == 0U) {
    i2c_stop();
    return 0U;
  }
  if (i2c_write_byte(reg) == 0U) {
    i2c_stop();
    return 0U;
  }
  i2c_start();
  if (i2c_write_byte(SW_ADDR_R) == 0U) {
    i2c_stop();
    return 0U;
  }
  *out_val = i2c_read_byte(0U);
  i2c_stop();
  return 1U;
}

static uint8_t sw_write_reg(uint8_t reg, uint8_t val) {
  i2c_start();
  if (i2c_write_byte(SW_ADDR_W) == 0U) {
    i2c_stop();
    return 0U;
  }
  if (i2c_write_byte(reg) == 0U) {
    i2c_stop();
    return 0U;
  }
  if (i2c_write_byte(val) == 0U) {
    i2c_stop();
    return 0U;
  }
  i2c_stop();
  return 1U;
}

static void sw_unlock(void) {
  (void)sw_write_reg(SW_REG_I2C_EN, 0x20U);
  (void)sw_write_reg(SW_REG_I2C_EN, 0x40U);
  (void)sw_write_reg(SW_REG_I2C_EN, 0x80U);
}

static void sw_lock(void) {
  (void)sw_write_reg(SW_REG_I2C_EN, 0x00U);
}

static uint16_t sw_read_adc_buf(uint8_t type) {
  uint8_t hi = 0U;
  uint8_t lo = 0U;
  if (sw_write_reg(SW_REG_ADC_TYPE, type) == 0U) {
    return 0U;
  }
  if (sw_read_reg(SW_REG_ADC_BUF_H, &hi) == 0U) {
    return 0U;
  }
  if (sw_read_reg(SW_REG_ADC_BUF_L, &lo) == 0U) {
    return 0U;
  }
  return (uint16_t)(((uint16_t)hi << 4) | (uint16_t)(lo & 0x0FU));
}

static uint8_t clamp_mode(uint8_t mode) {
  return (mode > SW3518_MODE_PD20) ? SW3518_MODE_AUTO : mode;
}

static uint16_t clamp_max_ma(uint16_t max_ma) {
  if (max_ma < 500U) {
    return 500U;
  }
  if (max_ma > 3000U) {
    return 3000U;
  }
  return max_ma;
}

static void sw_hw_boot_init(void) {
  uint8_t d2 = 0U;
  uint8_t ctrl = 0U;
  sw_unlock();
  if (sw_read_reg(SW_REG_INIT_D2, &d2) != 0U) {
    (void)sw_write_reg(SW_REG_INIT_D2, (uint8_t)((d2 & 0xF8U) | 0x01U));
  }
  sw_lock();
  if (sw_read_reg(SW_REG_I2C_CTRL, &ctrl) != 0U) {
    (void)sw_write_reg(SW_REG_I2C_CTRL, (uint8_t)(ctrl | 0x02U));
  } else {
    (void)sw_write_reg(SW_REG_I2C_CTRL, 0x02U);
  }
}

void sw3518_init(uint8_t mode, uint16_t max_ma) {
  uint8_t ver = 0U;

  CRM->apb2en |= CRM_APB2_GPIOB | CRM_APB2_GPIOC;

  g_sw.detected   = 0U;
  g_sw.ic_version = 0U;
  g_sw.port_mask  = 0U;
  g_sw.protocol   = 0U;
  g_sw.pd_ver     = 0U;
  g_sw.vin_mv     = 0U;
  g_sw.vout_mv    = 0U;
  g_sw.iout_c_ma  = 0U;
  g_sw.iout_a_ma  = 0U;
  g_sw.power_mw   = 0UL;
  g_sw.cfg_mode   = clamp_mode(mode);
  g_sw.cfg_max_ma = clamp_max_ma(max_ma);

  scl_hi();
  sda_hi();
  gpio_config_pin(SW_SCL_PORT, SW_SCL_PIN, GPIO_CFG_OUT_PP_50);
  sda_out_mode();
  delay_ms(5U);

  if ((sw_read_reg(SW_REG_VERSION, &ver) != 0U) && (ver != 0xFFU)) {
    g_sw.detected   = 1U;
    g_sw.ic_version = ver;
    sw_hw_boot_init();
    sw3518_apply_config(g_sw.cfg_mode, g_sw.cfg_max_ma);
  }
}

void sw3518_apply_config(uint8_t mode, uint16_t max_ma) {
  uint8_t m = clamp_mode(mode);
  uint16_t ma = clamp_max_ma(max_ma);
  uint8_t step = (uint8_t)(ma / 50U);
  uint8_t qc1 = 0xFDU;
  uint8_t qc2 = 0xCCU;
  uint8_t en_mask = 0xFCU;
  uint8_t b7 = 0U;

  g_sw.cfg_mode   = m;
  g_sw.cfg_max_ma = (uint16_t)((uint16_t)step * 50U);

  if (g_sw.detected == 0U) {
    return;
  }

  switch (m) {
    case SW3518_MODE_5V:
      qc1 = 0x00U;
      qc2 = 0x00U;
      en_mask = 0x00U;
      break;
    case SW3518_MODE_PD9:
      qc1 = 0xE0U;
      qc2 = 0x00U;
      en_mask = 0x04U;
      break;
    case SW3518_MODE_PD12:
      qc1 = 0xE0U;
      qc2 = 0x04U;
      en_mask = 0x0CU;
      break;
    case SW3518_MODE_PD20:
      qc1 = 0xE0U;
      qc2 = 0x0CU;
      en_mask = 0xFCU;
      break;
    default: /* SW3518_MODE_AUTO */
      qc1 = 0xFDU;
      qc2 = 0xCCU;
      en_mask = 0xFCU;
      break;
  }

  (void)sw_read_reg(SW_REG_PD_CONF8, &b7);
  b7 = (uint8_t)((b7 & 0x03U) | en_mask);

  sw_unlock();
  (void)sw_write_reg(SW_REG_PD_CONF8, b7);
  (void)sw_write_reg(SW_REG_PD_CONF1, step);
  (void)sw_write_reg(SW_REG_PD_CONF2, ((en_mask & 0x04U) != 0U) ? step : 0U);
  (void)sw_write_reg(SW_REG_PD_CONF3, ((en_mask & 0x08U) != 0U) ? step : 0U);
  (void)sw_write_reg(SW_REG_PD_CONF4, ((en_mask & 0x10U) != 0U) ? step : 0U);
  (void)sw_write_reg(SW_REG_PD_CONF5, ((en_mask & 0x20U) != 0U) ? (uint8_t)(step | 0x80U) : 0U);
  (void)sw_write_reg(SW_REG_PD_CONF6, ((en_mask & 0x40U) != 0U) ? step : 0U);
  (void)sw_write_reg(SW_REG_PD_CONF7, ((en_mask & 0x80U) != 0U) ? step : 0U);
  (void)sw_write_reg(SW_REG_QC_CONF1, qc1);
  (void)sw_write_reg(SW_REG_QC_CONF2, qc2);
  sw_lock();

  /* Rebroadcast PDO & renegotiate */
  (void)sw_write_reg(SW_REG_I2C_CTRL, 0x03U);
  (void)sw_write_reg(SW_REG_PD_RENEG, 0x80U);
}

void sw3518_pd_reset(void) {
  if (g_sw.detected == 0U) {
    return;
  }
  (void)sw_write_reg(SW_REG_PD_REQ, 0x01U);
  (void)sw_write_reg(SW_REG_PD_REQ, 0x81U);
  (void)sw_write_reg(SW_REG_I2C_CTRL, 0x03U);
  (void)sw_write_reg(SW_REG_PD_RENEG, 0x80U);
}

void sw3518_poll(void) {
  uint8_t r6 = 0U;
  uint8_t r8 = 0U;
  uint8_t pm = 0U;
  uint16_t raw_vin;
  uint16_t raw_vout;
  uint16_t raw_ic;
  uint16_t raw_ia;

  if (g_sw.detected == 0U) {
    uint8_t ver = 0U;
    if ((sw_read_reg(SW_REG_VERSION, &ver) != 0U) && (ver != 0xFFU)) {
      g_sw.detected   = 1U;
      g_sw.ic_version = ver;
      sw_hw_boot_init();
      sw3518_apply_config(g_sw.cfg_mode, g_sw.cfg_max_ma);
    } else {
      return;
    }
  }

  if (sw_read_reg(SW_REG_FCX_STS, &r6) == 0U) {
    return;
  }
  g_sw.protocol = (uint8_t)(r6 & 0x0FU);
  g_sw.pd_ver   = (uint8_t)(((r6 >> 4) & 0x03U) + 1U);

  if (sw_read_reg(SW_REG_PORT_STS, &r8) != 0U) {
    uint8_t p = (uint8_t)(r8 >> 4);
    if ((p == 6U) || (p == 8U)) {
      pm |= 0x02U; /* USB-A */
    }
    if ((p == 7U) || (p == 8U)) {
      pm |= 0x01U; /* USB-C */
    }
  }

  raw_vin  = sw_read_adc_buf(1U);
  raw_vout = sw_read_adc_buf(2U);
  raw_ic   = sw_read_adc_buf(3U);
  raw_ia   = sw_read_adc_buf(4U);

  g_sw.vin_mv    = (uint16_t)(raw_vin * 10U);
  g_sw.vout_mv   = (uint16_t)(raw_vout * 6U);
  g_sw.iout_c_ma = (raw_ic > 15U) ? (uint16_t)(((uint32_t)raw_ic * 5UL) / 2UL) : 0U;
  g_sw.iout_a_ma = (raw_ia > 15U) ? (uint16_t)(((uint32_t)raw_ia * 5UL) / 2UL) : 0U;

  if (g_sw.iout_c_ma > 0U) {
    pm |= 0x01U;
  }
  if (g_sw.iout_a_ma > 0U) {
    pm |= 0x02U;
  }
  g_sw.port_mask = pm;
  g_sw.power_mw  = ((uint32_t)g_sw.vout_mv * (uint32_t)(g_sw.iout_c_ma + g_sw.iout_a_ma)) / 1000UL;
}

const sw3518_status_t *sw3518_status(void) {
  return &g_sw;
}

const char *sw3518_proto_name(uint8_t proto) {
  static const char *k_names[12] = {
    "5V", "QC2.0", "QC3.0", "FCP", "SCP", "PD-FIX",
    "PD-PPS", "PE1.1", "PE2.0", "LVDC", "SFCP", "AFC"
  };
  return (proto < 12U) ? k_names[proto] : "5V";
}
