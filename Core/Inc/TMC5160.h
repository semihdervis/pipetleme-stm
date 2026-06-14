// TMC5160 driver (STM32 HAL)
#ifndef TMC5160_H
#define TMC5160_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f1xx_hal.h"
#include <stdint.h>
#include "TMC5160_Defs.h"

typedef struct
{
    TMC5160_GCONF_t      gconf;
    TMC5160_CHOPCONF_t   chopconf;
    TMC5160_IHOLD_IRUN_t ihold_irun;
    TMC5160_PWMCONF_t    pwmconf;
    TMC5160_TPOWERDOWN_t tpowerdown;
    TMC5160_TPWMTHRS_t   tpwmthrs;
    TMC5160_SW_MODE_t    sw_mode;
    uint8_t              global_scaler;

    uint32_t vstart;
    uint32_t a1;
    uint32_t v1;
    uint32_t amax;
    uint32_t vmax;
    uint32_t dmax;
    uint32_t d1;
    uint32_t vstop;
    uint32_t tzerowait;
} TMC5160_Config;

// Globals
extern TMC5160_Config TMC5160_ConfigDefault;

typedef enum
{
    TMC_HOMING_IDLE = 0,
    TMC_HOMING_FAST_APPROACH,
    TMC_HOMING_BACKOFF_WAIT,
    TMC_HOMING_SLOW_RETREAT,
    TMC_HOMING_DONE,
    TMC_HOMING_ERROR
} TMC5160_HomingState;

typedef enum
{
    TMC5160_INIT_OK = 0,
    TMC5160_INIT_INVALID
} TMC5160_InitStatus;

typedef struct
{
    SPI_HandleTypeDef *spi;
    GPIO_TypeDef *cs_port;
    uint16_t cs_pin;
    GPIO_TypeDef *enn_port;  // NULL if ENN not used
    uint16_t enn_pin;
    uint8_t enn_active_low;
    uint32_t spi_timeout_ms; // 0 = use default
} TMC5160_LinkConfig;

typedef struct
{
    TMC5160_LinkConfig link;
    TMC5160_Config config;
    uint8_t is_linked;
    TMC5160_HomingState homing_state;
    uint32_t homing_start_ms;
    uint8_t homing_dir_is_left;
    uint8_t homing_invert_polarity;
    int32_t homing_backoff_steps;
    uint32_t homing_speed;
    uint32_t homing_backoff_speed;
    uint32_t homing_timeout_ms;
} TMC5160_Handle;

#define TMC5160_SPI_TIMEOUT_MS   10U

// Device lifecycle (read-only init, then activate)
TMC5160_InitStatus TMC5160_DeviceInit(TMC5160_Handle *dev,
                                      const TMC5160_LinkConfig *link);
void TMC5160_DeviceActivate(TMC5160_Handle *dev,
                            TMC5160_Config *config); // NULL = use default config

// Configuration
void TMC5160_ConfigResetDefaults(TMC5160_Handle *dev);
void TMC5160_ConfigApply(TMC5160_Handle *dev);
void TMC5160_ConfigResetAndApply(TMC5160_Handle *dev);

// Register access
void TMC5160_RegWrite(TMC5160_Handle *dev, uint8_t reg, uint32_t value);
uint32_t TMC5160_RegRead(TMC5160_Handle *dev, uint8_t reg);

// Motion (positioning)
void TMC5160_PositionCommand(TMC5160_Handle *dev, int32_t target);
int32_t TMC5160_PositionRead(TMC5160_Handle *dev);

// Fault reporting
typedef struct
{
    uint8_t gstat_reset;
    uint8_t gstat_drv_err;
    uint8_t gstat_uv_cp;
    uint8_t drv_ot;
    uint8_t drv_otpw;
    uint8_t drv_s2ga;
    uint8_t drv_s2gb;
    uint8_t drv_s2vsa;
    uint8_t drv_s2vsb;
    uint8_t drv_ola;
    uint8_t drv_olb;
} TMC5160_FaultReport;

uint8_t TMC5160_FaultCheck(TMC5160_Handle *dev,
                           TMC5160_GSTAT_t *gstat,
                           TMC5160_DRV_STATUS_t *drv_status);
TMC5160_FaultReport TMC5160_FaultReportRead(TMC5160_Handle *dev,
                                            TMC5160_GSTAT_t *gstat,
                                            TMC5160_DRV_STATUS_t *drv_status);

// Homing
void TMC5160_HomingReset(TMC5160_Handle *dev);
void TMC5160_HomingStartSequence(TMC5160_Handle *dev,
                                 uint8_t home_left,
                                 uint8_t invert_polarity,
                                 uint32_t speed,
                                 int32_t backoff_steps,
                                 uint32_t backoff_speed,
                                 uint32_t timeout_ms);
TMC5160_HomingState TMC5160_HomingSequenceProcess(TMC5160_Handle *dev);
TMC5160_HomingState TMC5160_HomingStateRead(TMC5160_Handle *dev);

// Driver enable/disable
void TMC5160_DriverEnable(TMC5160_Handle *dev);
void TMC5160_DriverDisable(TMC5160_Handle *dev);

#ifdef __cplusplus
}
#endif

#endif // TMC5160_H
