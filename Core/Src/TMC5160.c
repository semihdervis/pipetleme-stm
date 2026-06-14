// TMC5160 driver (STM32 HAL)
#include "TMC5160.h"
#include <string.h>

#define TMC5160_SPI_FRAME_LEN 5U

TMC5160_Config TMC5160_ConfigDefault =
{
    // -------------------------------------------------------------------------
    // GCONF: Global Konfigürasyon
    // -------------------------------------------------------------------------
    .gconf = { .b = {
        .recalibrate = 1,         // Sürücü aktifleşince sıfır noktasını kalibre et
        .faststandstill = 0,      // Normal bekleme süresi
        .en_pwm_mode = 0,         // 0 = SpreadCycle (Low Inductance için ZORUNLU)
        .multistep_filt = 1,      // 1 = Microstep filtresi AÇIK (Mekanik titreşimi azaltır)
        .shaft = 0,               // Motor yönü (0: Normal, 1: Ters)
        .diag0_error = 1,         // Hata durumunda DIAG0 pini HIGH olsun
        .diag0_otpw = 0,          // Sıcaklık uyarısı DIAG0'a gitmesin
        .diag0_stall = 0,         // StallGuard DIAG0'a gitmesin (Sensorsüz homing kapalı)
        .diag1_stall = 0,         // StallGuard DIAG1'e gitmesin
        .diag1_index = 0,         // Index pulse kapalı
        .diag1_onstate = 0,
        .diag1_steps_skipped = 0,
        .diag0_int_pushpull = 0,  // Push-Pull değil, Open Drain (Genelde)
        .diag1_poscomp_pushpull = 0,
        .small_hysteresis = 0,
        .stop_enable = 0,         // Acil durdurma pini kapalı
        .direct_mode = 0,         // SPI üzerinden doğrudan akım kontrolü kapalı
        .test_mode = 0
    } },

    // -------------------------------------------------------------------------
    // CHOPCONF: Chopper (Kıyıcı) Ayarları - KRİTİK BÖLÜM
    // Donanım: 11mR Sense Resistor, FİLTRE KAPASİTÖRÜ YOK
    // -------------------------------------------------------------------------
    .chopconf = { .b = {
        .toff = 3,                // Off Time (daha yumuşak)
        .hstrt = 4,               // Hysteresis Start (yumuşak)
        .hend =2 ,                // Hysteresis End (yumuşak)
        .fd3 = 0,                 // Fast Decay MSB (Gerek yok)
        .disfdcc = 0,             // Fast Decay Current Comparator açık
        .chm = 0,                 // 0 = SpreadCycle (Standart Mod)
        .tbl = 2,                 // Blank Time = 3 (Sense kapasitörü olmadığı için gürültüyü YUTAR)
        .vhighfs = 0,             // Yüksek hızda Full Step'e geçmesin
        .vhighchm = 0,            // Yüksek hızda mod değiştirmesin
        .tpfd = 0,                // Passive Fast Decay (Gerek yok)
        .mres = 4,                // Native Microstep: 4 = 16 Adım (Interpolation ile 256 olur)
        .intpol = 1,              // Interpolation AÇIK (Sessiz sürüş)
        .dedge = 0,               // Double Edge kapalı
        .diss2g = 0,              // Toprağa kısa devre koruması KAPALI (gecici)
        .diss2vs = 0              // Voltaja kısa devre koruması KAPALI (gecici)
    } },

    // -------------------------------------------------------------------------
    // IHOLD_IRUN: Akım Ayarları
    // Rsense = 0.022 Ohm, Motor = 4.2A Peak
    // -------------------------------------------------------------------------
    .ihold_irun = { .b = {
        .ihold = 4,               // Tutma Akımı (biraz yuksek)
        .irun = 6,                // Sürüş Akımı (orta seviye)
        .iholddelay = 6           // Akım düşürme gecikmesi (daha yavas)
    } },

    // -------------------------------------------------------------------------
    // PWMCONF: StealthChop Ayarları
    // (SpreadCycle'da devre dışıdır ama PWM_OFS önemlidir)
    // -------------------------------------------------------------------------
    .pwmconf = { .b = {
        .pwm_ofs = 30,            // PWM Ofset (Motor sesine göre artırılabilir)
        .pwm_grad = 0,            // PWM Gradyan
        .pwm_freq = 0,            // Frekans (0=Normal)
        .pwm_autoscale = 1,       // Otomatik akım ölçekleme AÇIK
        .pwm_autograd = 1,        // Otomatik gradyan AÇIK
        .freewheel = 1,           // Freewheeling: Hold akımı 0 ise motoru salar
        .pwm_reg = 4,             // Regülasyon hızı
        .pwm_lim = 12             // PWM Limiti
    } },

    // -------------------------------------------------------------------------
    // Zamanlama ve Eşik Değerleri
    // -------------------------------------------------------------------------
    .tpowerdown = { .b = { .tpowerdown = 20 } }, // Durduktan ne kadar sonra güç kessin
    .tpwmthrs = { .b = { .tpwmthrs = 0 } },      // 0 = Hep SpreadCycle (Güçlü mod)
    .global_scaler = 128,                         // 0 => full scale (256)
    .sw_mode = { .b = {
        .stop_l_enable = 0,
        .stop_r_enable = 0,
        .latch_l_active = 0,
        .latch_r_active = 0,
        .pol_stop_l = 0,
        .pol_stop_r = 0
    } },

    // -------------------------------------------------------------------------
    // Motion Controller (Rampa) Ayarları
    // -------------------------------------------------------------------------
    .vstart = 100,              // Başlangıç hızı
    .a1 = 1000,               // İlk ivmelenme
    .v1 = 0,              // İlk hedef hız
    .amax = 2000,              // Ana ivmelenme (ultra yumusak)
    .vmax = 50000,            // Maksimum hız (yavas)
    .dmax = 500,              // Yavaşlama ivmesi
    .d1 = 5000,               // Son yavaşlama
    .vstop = 110,              // Duruş hızı
    .tzerowait = 5000            // Yön değiştirmeden önce bekleme süresi
};

static void TMC5160_Select(TMC5160_Handle *dev)
{
    HAL_GPIO_WritePin(dev->link.cs_port, dev->link.cs_pin, GPIO_PIN_RESET);
    // Small tCC guard time before first SCK edge
    __NOP();
    __NOP();
    __NOP();
    __NOP();
}

static void TMC5160_Deselect(TMC5160_Handle *dev)
{
    HAL_GPIO_WritePin(dev->link.cs_port, dev->link.cs_pin, GPIO_PIN_SET);
}

// -----------------------------------------------------------------------------
// Device lifecycle
// -----------------------------------------------------------------------------
// Read-only init: link SPI/CS/ENN, keep driver disabled.
TMC5160_InitStatus TMC5160_DeviceInit(TMC5160_Handle *dev,
                                      const TMC5160_LinkConfig *link)
{
    if (dev == NULL || link == NULL || link->spi == NULL || link->cs_port == NULL) {
        if (dev != NULL) {
            dev->is_linked = 0U;
        }
        return TMC5160_INIT_INVALID;
    }
    dev->link = *link;
    dev->link.spi_timeout_ms = (link->spi_timeout_ms > 0U) ? link->spi_timeout_ms
                                                           : TMC5160_SPI_TIMEOUT_MS;
    if (link->enn_port == NULL) {
        dev->link.enn_port = NULL;
        dev->link.enn_pin = 0;
        dev->link.enn_active_low = 1U;
    } else {
        dev->link.enn_active_low = link->enn_active_low ? 1U : 0U;
    }
    // Ensure CS is high and driver disabled when linking
    TMC5160_Deselect(dev);
    TMC5160_DriverDisable(dev);
    TMC5160_ConfigResetDefaults(dev);
    TMC5160_HomingReset(dev);
    dev->is_linked = 1U;
    return TMC5160_INIT_OK;
}

// Apply config to chip and enable driver (requires successful init).
void TMC5160_DeviceActivate(TMC5160_Handle *dev,
                            TMC5160_Config *config)
{
    if (dev == NULL || dev->is_linked == 0U) {
        return;
    }
    if (config != NULL) {
        dev->config = *config;
    } else {
        TMC5160_ConfigResetDefaults(dev);
    }
    TMC5160_ConfigApply(dev);
    TMC5160_DriverEnable(dev);
}

// -----------------------------------------------------------------------------
// Configuration
// -----------------------------------------------------------------------------
// Reset device config in RAM to library defaults.
void TMC5160_ConfigResetDefaults(TMC5160_Handle *dev)
{
    memcpy(&dev->config, &TMC5160_ConfigDefault, sizeof(TMC5160_Config));
}

// Push all config values to chip registers (sync).
void TMC5160_ConfigApply(TMC5160_Handle *dev)
{
    // 1. Global Config
    TMC5160_RegWrite(dev, TMC5160_REG_GCONF, dev->config.gconf.val);
    TMC5160_RegWrite(dev, TMC5160_REG_GLOBAL_SCALER, (uint32_t)(dev->config.global_scaler & 0xFFU));
    TMC5160_RegWrite(dev, TMC5160_REG_SW_MODE, dev->config.sw_mode.val);

    // 2. Akım ve Zamanlama
    TMC5160_RegWrite(dev, TMC5160_REG_IHOLD_IRUN, dev->config.ihold_irun.val);
    TMC5160_RegWrite(dev, TMC5160_REG_TPOWERDOWN, dev->config.tpowerdown.b.tpowerdown);
    TMC5160_RegWrite(dev, TMC5160_REG_TPWMTHRS, dev->config.tpwmthrs.val);

    // 3. Chopper (Sürüş Tekniği)
    TMC5160_RegWrite(dev, TMC5160_REG_CHOPCONF, dev->config.chopconf.val);
    TMC5160_RegWrite(dev, TMC5160_REG_PWMCONF, dev->config.pwmconf.val); // StealthChop kullanıyorsan

    // 4. Motion Controller (Ramp Generator)
    // Bunları yazmazsan motor saçma sapan hareket edebilir
    TMC5160_RegWrite(dev, TMC5160_REG_VSTART, dev->config.vstart);
    TMC5160_RegWrite(dev, TMC5160_REG_A1, dev->config.a1);
    TMC5160_RegWrite(dev, TMC5160_REG_V1, dev->config.v1);
    TMC5160_RegWrite(dev, TMC5160_REG_AMAX, dev->config.amax);
    TMC5160_RegWrite(dev, TMC5160_REG_VMAX, dev->config.vmax);
    TMC5160_RegWrite(dev, TMC5160_REG_DMAX, dev->config.dmax);
    TMC5160_RegWrite(dev, TMC5160_REG_D1, dev->config.d1);
    TMC5160_RegWrite(dev, TMC5160_REG_VSTOP, dev->config.vstop);
    TMC5160_RegWrite(dev, TMC5160_REG_TZEROWAIT, dev->config.tzerowait);
}

// Reset to defaults and immediately apply to chip.
void TMC5160_ConfigResetAndApply(TMC5160_Handle *dev)
{
    TMC5160_ConfigResetDefaults(dev);
    TMC5160_ConfigApply(dev);
}

// -----------------------------------------------------------------------------
// Register access
// -----------------------------------------------------------------------------
// Write a 32-bit register (40-bit SPI frame, MSB=1).
void TMC5160_RegWrite(TMC5160_Handle *dev, uint8_t reg, uint32_t value)
{
    if (dev == NULL || dev->link.spi == NULL || dev->link.cs_port == NULL) {
        return;
    }
    uint8_t tx[TMC5160_SPI_FRAME_LEN];

    // Write: MSB = 1, big-endian data
    tx[0] = reg | 0x80U;
    tx[1] = (uint8_t)((value >> 24) & 0xFFU);
    tx[2] = (uint8_t)((value >> 16) & 0xFFU);
    tx[3] = (uint8_t)((value >> 8) & 0xFFU);
    tx[4] = (uint8_t)(value & 0xFFU);

    TMC5160_Select(dev);
    HAL_SPI_Transmit(dev->link.spi, tx, TMC5160_SPI_FRAME_LEN, dev->link.spi_timeout_ms);
    TMC5160_Deselect(dev);
}

// Read a 32-bit register (two-frame read sequence).
uint32_t TMC5160_RegRead(TMC5160_Handle *dev, uint8_t reg)
{
    if (dev == NULL || dev->link.spi == NULL || dev->link.cs_port == NULL) {
        return 0U;
    }
    uint8_t tx[TMC5160_SPI_FRAME_LEN] = {0};
    uint8_t rx[TMC5160_SPI_FRAME_LEN] = {0};

    // Read: MSB = 0
    tx[0] = reg & 0x7FU;

    // First frame primes the read pipeline
    TMC5160_Select(dev);
    HAL_SPI_TransmitReceive(dev->link.spi, tx, rx, TMC5160_SPI_FRAME_LEN, dev->link.spi_timeout_ms);
    TMC5160_Deselect(dev);

    // Second frame returns requested data
    TMC5160_Select(dev);
    HAL_SPI_TransmitReceive(dev->link.spi, tx, rx, TMC5160_SPI_FRAME_LEN, dev->link.spi_timeout_ms);
    TMC5160_Deselect(dev);

    return ((uint32_t)rx[1] << 24) |
           ((uint32_t)rx[2] << 16) |
           ((uint32_t)rx[3] << 8) |
           (uint32_t)rx[4];
}

// -----------------------------------------------------------------------------
// Motion (positioning)
// -----------------------------------------------------------------------------
// Positioning mode: set RAMPMODE=0 and XTARGET.
void TMC5160_PositionCommand(TMC5160_Handle *dev, int32_t target)
{
    // Positioning mode
    TMC5160_RegWrite(dev, TMC5160_REG_RAMPMODE, 0);
    TMC5160_RegWrite(dev, TMC5160_REG_XTARGET, (uint32_t)target);
}

// Read XACTUAL.
int32_t TMC5160_PositionRead(TMC5160_Handle *dev)
{
    return (int32_t)TMC5160_RegRead(dev, TMC5160_REG_XACTUAL);
}

// -----------------------------------------------------------------------------
// Fault reporting
// -----------------------------------------------------------------------------
// Quick fault check (returns 1 if any critical fault bits are set).
uint8_t TMC5160_FaultCheck(TMC5160_Handle *dev,
                           TMC5160_GSTAT_t *gstat,
                           TMC5160_DRV_STATUS_t *drv_status)
{
    TMC5160_FaultReport report = TMC5160_FaultReportRead(dev, gstat, drv_status);
    return (report.gstat_drv_err || report.gstat_uv_cp ||
            report.drv_ot || report.drv_otpw ||
            report.drv_s2ga || report.drv_s2gb ||
            report.drv_s2vsa || report.drv_s2vsb) ? 1U : 0U;
}

// Read and decode GSTAT + DRV_STATUS into a detailed report.
TMC5160_FaultReport TMC5160_FaultReportRead(TMC5160_Handle *dev,
                                            TMC5160_GSTAT_t *gstat,
                                            TMC5160_DRV_STATUS_t *drv_status)
{
    TMC5160_FaultReport report = {0};
    TMC5160_GSTAT_t gstat_reg = { .val = TMC5160_RegRead(dev, TMC5160_REG_GSTAT) };
    TMC5160_DRV_STATUS_t drv_reg = { .val = TMC5160_RegRead(dev, TMC5160_REG_DRV_STATUS) };

    if (gstat) {
        *gstat = gstat_reg;
    }
    if (drv_status) {
        *drv_status = drv_reg;
    }

    report.gstat_reset = gstat_reg.b.reset ? 1U : 0U;
    report.gstat_drv_err = gstat_reg.b.drv_err ? 1U : 0U;
    report.gstat_uv_cp = gstat_reg.b.uv_cp ? 1U : 0U;
    report.drv_ot = drv_reg.b.ot ? 1U : 0U;
    report.drv_otpw = drv_reg.b.otpw ? 1U : 0U;
    report.drv_s2ga = drv_reg.b.s2ga ? 1U : 0U;
    report.drv_s2gb = drv_reg.b.s2gb ? 1U : 0U;
    report.drv_s2vsa = drv_reg.b.s2vsa ? 1U : 0U;
    report.drv_s2vsb = drv_reg.b.s2vsb ? 1U : 0U;
    report.drv_ola = drv_reg.b.ola ? 1U : 0U;
    report.drv_olb = drv_reg.b.olb ? 1U : 0U;

    return report;
}

// -----------------------------------------------------------------------------
// Homing
// -----------------------------------------------------------------------------
// Reset homing state machine variables.
void TMC5160_HomingReset(TMC5160_Handle *dev)
{
    dev->homing_state = TMC_HOMING_IDLE;
    dev->homing_start_ms = 0;
    dev->homing_dir_is_left = 0;
    dev->homing_invert_polarity = 0;
    dev->homing_backoff_steps = 0;
    dev->homing_speed = 0;
    dev->homing_backoff_speed = 0;
    dev->homing_timeout_ms = 0;
}

// Start non-blocking homing sequence (state machine).
void TMC5160_HomingStartSequence(TMC5160_Handle *dev,
                                 uint8_t home_left,
                                 uint8_t invert_polarity,
                                 uint32_t speed,
                                 int32_t backoff_steps,
                                 uint32_t backoff_speed,
                                 uint32_t timeout_ms)
{
    if (dev->homing_state != TMC_HOMING_IDLE &&
        dev->homing_state != TMC_HOMING_DONE &&
        dev->homing_state != TMC_HOMING_ERROR) {
        return;
    }

    dev->homing_dir_is_left = home_left ? 1U : 0U;
    dev->homing_invert_polarity = invert_polarity ? 1U : 0U;
    dev->homing_backoff_steps = backoff_steps;
    dev->homing_speed = speed;
    dev->homing_backoff_speed = backoff_speed;
    dev->homing_timeout_ms = timeout_ms;
    dev->homing_start_ms = HAL_GetTick();
    dev->homing_state = TMC_HOMING_FAST_APPROACH;

    TMC5160_SW_MODE_t sw = { .val = 0 };
    if (dev->homing_dir_is_left) {
        sw.b.stop_l_enable = 1;
        sw.b.pol_stop_l = dev->homing_invert_polarity;
    } else {
        sw.b.stop_r_enable = 1;
        sw.b.pol_stop_r = dev->homing_invert_polarity;
    }

    TMC5160_RegWrite(dev, TMC5160_REG_SW_MODE, sw.val);
    TMC5160_RegWrite(dev, TMC5160_REG_VMAX, dev->homing_speed);
    TMC5160_RegWrite(dev, TMC5160_REG_RAMPMODE, dev->homing_dir_is_left ? 2U : 1U);
}

// Advance homing state machine; call periodically.
TMC5160_HomingState TMC5160_HomingSequenceProcess(TMC5160_Handle *dev)
{
    if (dev->homing_state == TMC_HOMING_IDLE ||
        dev->homing_state == TMC_HOMING_DONE ||
        dev->homing_state == TMC_HOMING_ERROR) {
        return dev->homing_state;
    }

    if (dev->homing_timeout_ms > 0 &&
        (HAL_GetTick() - dev->homing_start_ms) > dev->homing_timeout_ms) {
        TMC5160_RegWrite(dev, TMC5160_REG_VMAX, 0);
        TMC5160_RegWrite(dev, TMC5160_REG_RAMPMODE, 3);
        dev->homing_state = TMC_HOMING_ERROR;
        return dev->homing_state;
    }

    if (dev->homing_state == TMC_HOMING_FAST_APPROACH) {
        TMC5160_RAMP_STAT_t stat = { .val = TMC5160_RegRead(dev, TMC5160_REG_RAMP_STAT) };
        uint8_t hit = dev->homing_dir_is_left ? stat.b.status_stop_l : stat.b.status_stop_r;
        if (hit) {
            dev->homing_state = TMC_HOMING_BACKOFF_WAIT;
            dev->homing_start_ms = HAL_GetTick();
        }
        return dev->homing_state;
    }

    if (dev->homing_state == TMC_HOMING_BACKOFF_WAIT) {
        if ((HAL_GetTick() - dev->homing_start_ms) > 100U) {
            int32_t backoff = dev->homing_backoff_steps;
            if (backoff == 0) {
                // No backoff requested: zero immediately and finish.
                TMC5160_RegWrite(dev, TMC5160_REG_VMAX, 0);
                TMC5160_RegWrite(dev, TMC5160_REG_RAMPMODE, 3);
                TMC5160_RegWrite(dev, TMC5160_REG_XACTUAL, 0);
                TMC5160_RegWrite(dev, TMC5160_REG_XTARGET, 0);
                TMC5160_RegWrite(dev, TMC5160_REG_RAMPMODE, 0);
                dev->homing_state = TMC_HOMING_DONE;
                return dev->homing_state;
            }
            if (dev->homing_backoff_speed == 0U) {
                // Backoff is required to release the switch; avoid deadlock.
                TMC5160_RegWrite(dev, TMC5160_REG_VMAX, 0);
                TMC5160_RegWrite(dev, TMC5160_REG_RAMPMODE, 3);
                dev->homing_state = TMC_HOMING_ERROR;
                return dev->homing_state;
            }
            if (backoff < 0) {
                backoff = -backoff;
            }
            TMC5160_RegWrite(dev, TMC5160_REG_VMAX, dev->homing_backoff_speed);
            TMC5160_PositionCommand(dev, dev->homing_dir_is_left ? backoff : -backoff);
            dev->homing_state = TMC_HOMING_SLOW_RETREAT;
            dev->homing_start_ms = HAL_GetTick();
        }
        return dev->homing_state;
    }

    if (dev->homing_state == TMC_HOMING_SLOW_RETREAT) {
        TMC5160_RAMP_STAT_t stat = { .val = TMC5160_RegRead(dev, TMC5160_REG_RAMP_STAT) };
        uint8_t pressed = dev->homing_dir_is_left ? stat.b.status_stop_l : stat.b.status_stop_r;
        if (!pressed) {
            TMC5160_RegWrite(dev, TMC5160_REG_RAMPMODE, 3);
            TMC5160_RegWrite(dev, TMC5160_REG_XACTUAL, 0);
            TMC5160_RegWrite(dev, TMC5160_REG_XTARGET, 0);
            TMC5160_RegWrite(dev, TMC5160_REG_RAMPMODE, 0);
            dev->homing_state = TMC_HOMING_DONE;
        }
        return dev->homing_state;
    }

    return dev->homing_state;
}

// Read current homing state.
TMC5160_HomingState TMC5160_HomingStateRead(TMC5160_Handle *dev)
{
    return dev->homing_state;
}

// -----------------------------------------------------------------------------
// Driver enable/disable
// -----------------------------------------------------------------------------
// Enable driver output via ENN pin (if configured).
void TMC5160_DriverEnable(TMC5160_Handle *dev)
{
    if (dev->link.enn_port == NULL) {
        return;
    }
    HAL_GPIO_WritePin(dev->link.enn_port, dev->link.enn_pin,
                      dev->link.enn_active_low ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

// Disable driver output via ENN pin (if configured).
void TMC5160_DriverDisable(TMC5160_Handle *dev)
{
    if (dev->link.enn_port == NULL) {
        return;
    }
    HAL_GPIO_WritePin(dev->link.enn_port, dev->link.enn_pin,
                      dev->link.enn_active_low ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
