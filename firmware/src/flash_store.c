#include "flash_store.h"
#include "at32f415_regs.h"

/* FLASH->sts bits */
#define FLASH_STS_OBF      (1UL << 0)
#define FLASH_STS_PRGMERR  (1UL << 2)
#define FLASH_STS_EPPERR   (1UL << 4)
#define FLASH_STS_ODF      (1UL << 5)
#define FLASH_STS_CLR_MASK (FLASH_STS_PRGMERR | FLASH_STS_EPPERR | FLASH_STS_ODF)

/* FLASH->ctrl bits */
#define FLASH_CTRL_FPRGM   (1UL << 0)
#define FLASH_CTRL_SECERS  (1UL << 1)
#define FLASH_CTRL_ERSTR   (1UL << 6)
#define FLASH_CTRL_OPLK    (1UL << 7)

static uint32_t crc32_calc(const uint8_t *data, uint32_t len) {
  uint32_t crc = 0xFFFFFFFFUL;
  for (uint32_t i = 0UL; i < len; i++) {
    crc ^= (uint32_t)data[i];
    for (uint8_t b = 0U; b < 8U; b++) {
      uint32_t mask = (uint32_t)(-(int32_t)(crc & 1UL));
      crc = (crc >> 1) ^ (0xEDB88320UL & mask);
    }
  }
  return ~crc;
}

static uint8_t flash_wait_busy(void) {
  for (uint32_t guard = 0UL; guard < 2000000UL; guard++) {
    if ((FLASH->sts & FLASH_STS_OBF) == 0UL) {
      return ((FLASH->sts & (FLASH_STS_PRGMERR | FLASH_STS_EPPERR)) == 0UL) ? 1U : 0U;
    }
  }
  return 0U;
}

void flash_store_defaults(openfw_settings_t *cfg) {
  static const int32_t k_def_v[6] = {3300L, 5000L, 9000L, 12000L, 15000L, 20000L};
  static const int32_t k_def_a[6] = {1000L, 2000L, 1500L, 2000L, 2000L, 3000L};
  uint8_t *p = (uint8_t *)cfg;

  for (uint32_t i = 0UL; i < (uint32_t)sizeof(*cfg); i++) {
    p[i] = 0U;
  }

  cfg->magic                  = OPENFW_SETTINGS_MAGIC;
  cfg->version                = OPENFW_SETTINGS_VER;
  cfg->target_v_mv            = 5000L;
  cfg->target_a_ma            = 1000L;
  cfg->ovp_mv                 = 36000L;
  cfg->ocp_ma                 = 8200L;
  cfg->opp_mw                 = 300000L;
  cfg->otp_dc                 = 800L;
  cfg->lvp_mv                 = 0L;
  cfg->brightness             = 20U;
  cfg->buzzer                 = 1U;
  cfg->language               = 0U;
  cfg->user_cal_active        = 0U;
  cfg->user_vout_scale_permil = 1000L;
  cfg->user_vout_offset_mv    = 0L;

  for (uint8_t i = 0U; i < 6U; i++) {
    cfg->preset_v_mv[i] = k_def_v[i];
    cfg->preset_a_ma[i] = k_def_a[i];
  }

  cfg->pulser_waveform = 0U;
  cfg->pulser_auto_off = 1U;
  cfg->pulser_cycles   = 0U;
  cfg->pulser_v_mv     = 1000L;
  cfg->pulser_a_ma     = 1500L;
  cfg->pulser_rise_ms  = 1500UL;
  cfg->pulser_fall_ms  = 1500UL;
  cfg->crc32           = crc32_calc((const uint8_t *)cfg, (uint32_t)sizeof(*cfg) - 4UL);
}

uint8_t flash_store_load(openfw_settings_t *cfg) {
  const volatile uint8_t *src = (const volatile uint8_t *)OPENFW_SETTINGS_ADDR;
  uint8_t *dst = (uint8_t *)cfg;
  uint32_t payload_len = (uint32_t)sizeof(*cfg) - 4UL;
  uint32_t expected_crc;

  for (uint32_t i = 0UL; i < (uint32_t)sizeof(*cfg); i++) {
    dst[i] = src[i];
  }

  if ((cfg->magic != OPENFW_SETTINGS_MAGIC) || (cfg->version != OPENFW_SETTINGS_VER)) {
    flash_store_defaults(cfg);
    return 0U;
  }

  expected_crc = crc32_calc((const uint8_t *)cfg, payload_len);
  if (cfg->crc32 != expected_crc) {
    flash_store_defaults(cfg);
    return 0U;
  }

  return 1U;
}

uint8_t flash_store_save(const openfw_settings_t *cfg) {
  openfw_settings_t buf;
  const uint16_t *src16;
  volatile uint16_t *dst16;
  uint32_t halfwords;
  uint8_t ok = 1U;

  /* Hard address & size safety guard: NEVER touch 0x0803F000 factory calibration */
  if ((OPENFW_SETTINGS_ADDR != 0x0803E000UL) || (sizeof(buf) > 1024U) || ((sizeof(buf) & 1U) != 0U)) {
    return 0U;
  }

  {
    const uint8_t *s = (const uint8_t *)cfg;
    uint8_t *d = (uint8_t *)&buf;
    for (uint32_t i = 0UL; i < (uint32_t)sizeof(buf); i++) {
      d[i] = s[i];
    }
  }
  buf.magic   = OPENFW_SETTINGS_MAGIC;
  buf.version = OPENFW_SETTINGS_VER;
  buf.crc32   = crc32_calc((const uint8_t *)&buf, (uint32_t)sizeof(buf) - 4UL);

  __asm__ volatile ("cpsid i" ::: "memory");

  /* Unlock main Flash */
  FLASH->unlock = FLASH_KEY1;
  FLASH->unlock = FLASH_KEY2;
  FLASH->sts = FLASH_STS_CLR_MASK;

  if (flash_wait_busy() == 0U) {
    ok = 0U;
  } else {
    /* Erase single 2 KB page at 0x0803E000 */
    FLASH->ctrl = FLASH_CTRL_SECERS;
    FLASH->addr = OPENFW_SETTINGS_ADDR;
    FLASH->ctrl = FLASH_CTRL_SECERS | FLASH_CTRL_ERSTR;
    ok = flash_wait_busy();
    FLASH->sts = FLASH_STS_CLR_MASK;
    FLASH->ctrl = 0UL;
  }

  if (ok != 0U) {
    src16 = (const uint16_t *)&buf;
    dst16 = (volatile uint16_t *)OPENFW_SETTINGS_ADDR;
    halfwords = (uint32_t)(sizeof(buf) / 2U);

    FLASH->ctrl = FLASH_CTRL_FPRGM;
    for (uint32_t i = 0UL; i < halfwords; i++) {
      dst16[i] = src16[i];
      if (flash_wait_busy() == 0U) {
        ok = 0U;
        break;
      }
    }
    FLASH->sts = FLASH_STS_CLR_MASK;
    FLASH->ctrl = 0UL;
  }

  /* Re-lock Flash */
  FLASH->ctrl |= FLASH_CTRL_OPLK;
  __asm__ volatile ("cpsie i" ::: "memory");

  if (ok != 0U) {
    openfw_settings_t verify;
    if (flash_store_load(&verify) == 0U) {
      return 0U;
    }
    if (verify.crc32 != buf.crc32) {
      return 0U;
    }
  }

  return ok;
}
