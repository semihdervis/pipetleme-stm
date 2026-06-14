// TMC5160 bitfield unions
#ifndef TMC5160_BITS_H
#define TMC5160_BITS_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

// -----------------------------------------------------------------------------
// Bitfield unions (uint32_t value + bit access)
// -----------------------------------------------------------------------------

typedef union {
    uint8_t val;
    struct {
        uint8_t reset_flag       : 1; // Bit 0
        uint8_t driver_error     : 1; // Bit 1
        uint8_t sg2              : 1; // Bit 2
        uint8_t standstill       : 1; // Bit 3
        uint8_t velocity_reached : 1; // Bit 4
        uint8_t position_reached : 1; // Bit 5
        uint8_t status_stop_l    : 1; // Bit 6
        uint8_t status_stop_r    : 1; // Bit 7
    } b;
} TMC5160_SPIStatus_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t recalibrate            : 1;  // 0
        uint32_t faststandstill         : 1;  // 1
        uint32_t en_pwm_mode            : 1;  // 2
        uint32_t multistep_filt         : 1;  // 3
        uint32_t shaft                  : 1;  // 4
        uint32_t diag0_error            : 1;  // 5
        uint32_t diag0_otpw             : 1;  // 6
        uint32_t diag0_stall            : 1;  // 7
        uint32_t diag1_stall            : 1;  // 8
        uint32_t diag1_index            : 1;  // 9
        uint32_t diag1_onstate          : 1;  // 10
        uint32_t diag1_steps_skipped    : 1;  // 11
        uint32_t diag0_int_pushpull     : 1;  // 12
        uint32_t diag1_poscomp_pushpull : 1;  // 13
        uint32_t small_hysteresis       : 1;  // 14
        uint32_t stop_enable            : 1;  // 15
        uint32_t direct_mode            : 1;  // 16
        uint32_t test_mode              : 1;  // 17
        uint32_t reserved               : 14;
    } b;
} TMC5160_GCONF_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t reset     : 1;  // 0
        uint32_t drv_err   : 1;  // 1
        uint32_t uv_cp     : 1;  // 2
        uint32_t reserved  : 29;
    } b;
} TMC5160_GSTAT_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t refl_step        : 1;  // 0
        uint32_t refr_dir         : 1;  // 1
        uint32_t encb_dcen_cfg4   : 1;  // 2
        uint32_t enca_dcin_cfg5   : 1;  // 3
        uint32_t drv_enn          : 1;  // 4
        uint32_t enc_n_dco_cfg6   : 1;  // 5
        uint32_t sd_mode          : 1;  // 6
        uint32_t swcomp_in        : 1;  // 7
        uint32_t reserved0        : 16; // 8..23
        uint32_t version          : 8;  // 24..31
    } b;
} TMC5160_IOIN_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t ihold        : 5;  // 0..4
        uint32_t reserved0    : 3;  // 5..7
        uint32_t irun         : 5;  // 8..12
        uint32_t reserved1    : 3;  // 13..15
        uint32_t iholddelay   : 4;  // 16..19
        uint32_t reserved2    : 12; // 20..31
    } b;
} TMC5160_IHOLD_IRUN_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t tpowerdown : 8;   // 0..7
        uint32_t reserved   : 24;
    } b;
} TMC5160_TPOWERDOWN_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t tstep     : 20;  // 0..19
        uint32_t reserved  : 12;
    } b;
} TMC5160_TSTEP_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t tpwmthrs : 20;   // 0..19
        uint32_t reserved : 12;
    } b;
} TMC5160_TPWMTHRS_t;

typedef union
{
    uint32_t val;
    struct
    {
        int32_t vactual   : 24;   // 0..23 (signed)
        uint32_t reserved : 8;
    } b;
} TMC5160_VACTUAL_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t rampmode : 2;    // 0..1
        uint32_t reserved : 30;
    } b;
} TMC5160_RAMPMODE_t;

typedef union
{
    uint32_t val;
    struct
    {
        int32_t xactual : 32;     // 0..31 (signed)
    } b;
} TMC5160_XACTUAL_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t toff     : 4;  // 0..3
        uint32_t hstrt    : 3;  // 4..6
        uint32_t hend     : 4;  // 7..10
        uint32_t fd3      : 1;  // 11
        uint32_t disfdcc  : 1;  // 12
        uint32_t reserved0: 1;  // 13
        uint32_t chm      : 1;  // 14
        uint32_t tbl      : 2;  // 15..16 (Blank Time)
        uint32_t reserved1: 1;  // 17
        uint32_t vhighfs  : 1;  // 18
        uint32_t vhighchm : 1;  // 19
        uint32_t tpfd     : 4;  // 20..23
        uint32_t mres     : 4;  // 24..27
        uint32_t intpol   : 1;  // 28
        uint32_t dedge    : 1;  // 29
        uint32_t diss2g   : 1;  // 30
        uint32_t diss2vs  : 1;  // 31
    } b;
} TMC5160_CHOPCONF_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t pwm_ofs      : 8;  // 0..7
        uint32_t pwm_grad     : 8;  // 8..15
        uint32_t pwm_freq     : 2;  // 16..17
        uint32_t pwm_autoscale: 1;  // 18
        uint32_t pwm_autograd : 1;  // 19
        uint32_t freewheel    : 2;  // 20..21
        uint32_t reserved0    : 2;  // 22..23
        uint32_t pwm_reg      : 4;  // 24..27
        uint32_t pwm_lim      : 4;  // 28..31
    } b;
} TMC5160_PWMCONF_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t stop_l_enable   : 1;  // 0
        uint32_t stop_r_enable   : 1;  // 1
        uint32_t pol_stop_l      : 1;  // 2
        uint32_t pol_stop_r      : 1;  // 3
        uint32_t swap_lr         : 1;  // 4
        uint32_t latch_l_active  : 1;  // 5
        uint32_t latch_l_inactive: 1;  // 6
        uint32_t latch_r_active  : 1;  // 7
        uint32_t latch_r_inactive: 1;  // 8
        uint32_t en_latch_encoder: 1;  // 9
        uint32_t sg_stop         : 1;  // 10
        uint32_t en_softstop     : 1;  // 11
        uint32_t reserved        : 20;
    } b;
} TMC5160_SW_MODE_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t status_stop_l    : 1;  // 0
        uint32_t status_stop_r    : 1;  // 1
        uint32_t status_latch_l   : 1;  // 2
        uint32_t status_latch_r   : 1;  // 3
        uint32_t event_stop_l     : 1;  // 4
        uint32_t event_stop_r     : 1;  // 5
        uint32_t event_stop_sg    : 1;  // 6
        uint32_t event_pos_reached: 1;  // 7
        uint32_t velocity_reached : 1;  // 8
        uint32_t position_reached : 1;  // 9
        uint32_t vzero            : 1;  // 10
        uint32_t t_zerowait_active: 1;  // 11
        uint32_t second_move      : 1;  // 12
        uint32_t status_sg        : 1;  // 13
        uint32_t reserved         : 18;
    } b;
} TMC5160_RAMP_STAT_t;

typedef union
{
    uint32_t val;
    struct
    {
        uint32_t sg_result  : 10; // 0..9
        uint32_t reserved0  : 2;  // 10..11
        uint32_t s2vsa      : 1;  // 12
        uint32_t s2vsb      : 1;  // 13
        uint32_t stealth    : 1;  // 14
        uint32_t fsactive   : 1;  // 15
        uint32_t cs_actual  : 5;  // 16..20
        uint32_t reserved1  : 2;  // 21..22
        uint32_t reserved2  : 1;  // 23
        uint32_t stallguard : 1;  // 24
        uint32_t ot         : 1;  // 25
        uint32_t otpw       : 1;  // 26
        uint32_t s2ga       : 1;  // 27
        uint32_t s2gb       : 1;  // 28
        uint32_t ola        : 1;  // 29
        uint32_t olb        : 1;  // 30
        uint32_t stst       : 1;  // 31
    } b;
} TMC5160_DRV_STATUS_t;

#ifdef __cplusplus
}
#endif

#endif // TMC5160_BITS_H
