// TMC5160 register address definitions
#ifndef TMC5160_REGS_H
#define TMC5160_REGS_H

#ifdef __cplusplus
extern "C" {
#endif

// -----------------------------------------------------------------------------
// Register addresses (TMC5160/TMC5160A, Rev. 1.18)
// -----------------------------------------------------------------------------

// General Configuration Registers (0x00..0x0F)
#define TMC5160_REG_GCONF            0x00
#define TMC5160_REG_GSTAT            0x01
#define TMC5160_REG_IFCNT            0x02
#define TMC5160_REG_NODECONF         0x03
#define TMC5160_REG_IOIN             0x04
#define TMC5160_REG_X_COMPARE        0x05
#define TMC5160_REG_OTP_PROG         0x06
#define TMC5160_REG_OTP_READ         0x07
#define TMC5160_REG_FACTORY_CONF     0x08
#define TMC5160_REG_SHORT_CONF       0x09
#define TMC5160_REG_DRV_CONF         0x0A
#define TMC5160_REG_GLOBAL_SCALER    0x0B
#define TMC5160_REG_OFFSET_READ      0x0C

// Velocity Dependent Driver Feature Control (0x10..0x1F)
#define TMC5160_REG_IHOLD_IRUN       0x10
#define TMC5160_REG_TPOWERDOWN       0x11
#define TMC5160_REG_TSTEP            0x12
#define TMC5160_REG_TPWMTHRS         0x13
#define TMC5160_REG_TCOOLTHRS        0x14
#define TMC5160_REG_THIGH            0x15

// Ramp Generator Motion Control (0x20..0x2D)
#define TMC5160_REG_RAMPMODE         0x20
#define TMC5160_REG_XACTUAL          0x21
#define TMC5160_REG_VACTUAL          0x22
#define TMC5160_REG_VSTART           0x23
#define TMC5160_REG_A1               0x24
#define TMC5160_REG_V1               0x25
#define TMC5160_REG_AMAX             0x26
#define TMC5160_REG_VMAX             0x27
#define TMC5160_REG_DMAX             0x28
#define TMC5160_REG_D1               0x2A
#define TMC5160_REG_VSTOP            0x2B
#define TMC5160_REG_TZEROWAIT        0x2C
#define TMC5160_REG_XTARGET          0x2D

// Ramp Generator Driver Feature Control (0x30..0x36)
#define TMC5160_REG_VDCMIN           0x33
#define TMC5160_REG_SW_MODE          0x34
#define TMC5160_REG_RAMP_STAT        0x35
#define TMC5160_REG_XLATCH           0x36

// Encoder Registers (0x38..0x3D)
#define TMC5160_REG_ENCMODE          0x38
#define TMC5160_REG_X_ENC            0x39
#define TMC5160_REG_ENC_CONST        0x3A
#define TMC5160_REG_ENC_STATUS       0x3B
#define TMC5160_REG_ENC_LATCH        0x3C
#define TMC5160_REG_ENC_DEVIATION    0x3D

// Microstepping Control Registers (0x60..0x6B)
#define TMC5160_REG_MSLUT0           0x60
#define TMC5160_REG_MSLUT1           0x61
#define TMC5160_REG_MSLUT2           0x62
#define TMC5160_REG_MSLUT3           0x63
#define TMC5160_REG_MSLUT4           0x64
#define TMC5160_REG_MSLUT5           0x65
#define TMC5160_REG_MSLUT6           0x66
#define TMC5160_REG_MSLUT7           0x67
#define TMC5160_REG_MSLUTSEL         0x68
#define TMC5160_REG_MSLUTSTART       0x69
#define TMC5160_REG_MSCNT            0x6A
#define TMC5160_REG_MSCURACT         0x6B

// Driver Registers (0x6C..0x73)
#define TMC5160_REG_CHOPCONF         0x6C
#define TMC5160_REG_COOLCONF         0x6D
#define TMC5160_REG_DCCTRL           0x6E
#define TMC5160_REG_DRV_STATUS       0x6F
#define TMC5160_REG_PWMCONF          0x70
#define TMC5160_REG_PWM_SCALE        0x71
#define TMC5160_REG_PWM_AUTO         0x72
#define TMC5160_REG_LOST_STEPS       0x73

#ifdef __cplusplus
}
#endif

#endif // TMC5160_REGS_H
