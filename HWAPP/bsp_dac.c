#include "bsp_dac.h"
#include "ddl.h"
#include "sysctrl.h"
#include "dac.h"
#include "gpio.h"
#include "opa.h"

#define BSP_DAC_FULL_SCALE   (4095u)

/****************************************************************************************************
函数名称：vo_setpoint_to_code
函数说明：输出电压设定值换算为 VoSET 控制电压对应的 DAC 码值
输入参数：vo_x10--输出电压设定值*10
返 回 值：DAC 码值
其    他：VoSET = (97 - VO) / 48
****************************************************************************************************/
static uint16_t vo_setpoint_to_code(uint16_t vo_x10)
{
    int32_t vo_set_mv;
    uint32_t code;

    vo_set_mv = 97000 - ((int32_t)vo_x10 * 100);
    if (vo_set_mv <= 0)
    {
        return 0u;
    }

    /* code = VoSET(mV) * 4095 / 2500，VoSET 已除以 48，这里合并为一次整数运算 */
    code = (((uint32_t)vo_set_mv * BSP_DAC_FULL_SCALE) + 60000u) / 120000u;
    if (code > BSP_DAC_FULL_SCALE)
    {
        code = BSP_DAC_FULL_SCALE;
    }
    return (uint16_t)code;
}

/****************************************************************************************************
函数名称：vin_setpoint_to_code
函数说明：输入跟随电压设定值换算为 VinSET 控制电压对应的 DAC 码值
输入参数：vin_x10--输入跟随电压设定值*10
返 回 值：DAC 码值
其    他：VinSET = Vin / 34
****************************************************************************************************/
static uint16_t vin_setpoint_to_code(uint16_t vin_x10)
{
    uint32_t code;

    /* code = VinSET(mV) * 4095 / 2500 = vin_x10 * 4095 / 850 */
    code = (((uint32_t)vin_x10 * BSP_DAC_FULL_SCALE) + 425u) / 850u;
    if (code > BSP_DAC_FULL_SCALE)
    {
        code = BSP_DAC_FULL_SCALE;
    }
    return (uint16_t)code;
}

void BspDacInit(void)
{
    stc_dac_cfg_t cfg;

    DDL_ZERO_STRUCT(cfg);

    /* PA04/PA05 为 DAC 模拟输出，PB01 为外部 2.5V 基准输入 */
    Gpio_SetAnalogMode(GpioPortA, GpioPin4);
    Gpio_SetAnalogMode(GpioPortA, GpioPin5);
    Gpio_SetAnalogMode(GpioPortB, GpioPin1);

    /* OPA3/OPA4 用作 DAC0/DAC1 输出缓冲，降低后级负载影响。 */
    (void)Sysctrl_SetPeripheralGate(SysctrlPeripheralOpa, TRUE);
    Opa_DacBufCmd(Opa_Dac0Buff, TRUE);
    Opa_DacBufCmd(Opa_Dac1Buff, TRUE);

    cfg.boff_t       = DacBoffEnable;
    cfg.ten_t        = DacTenDisable;
    cfg.tsel_t       = DacSwTriger;
    cfg.wave_t       = DacWaveDisable;
    cfg.mamp_t       = DacMenp4095;
    cfg.sref_t       = DacVoltageExRef;   /* 外部基准 PB01 */
    cfg.port_trig_t  = DacPortTrigPA9;
    cfg.align        = DacRightAlign;
    cfg.dhr12        = 0u;
    cfg.dhr8         = 0u;

    Dac0_Init(&cfg);
    Dac1_Init(&cfg);
    Dac0_Cmd(TRUE);
    Dac1_Cmd(TRUE);
}

void BspDacSetOutput(uint16_t vo_x10, uint16_t vin_x10)
{
    Dac0_SetChannelData(DacRightAlign, DacBit12, vo_setpoint_to_code(vo_x10));
    Dac1_SetChannelData(DacRightAlign, DacBit12, vin_setpoint_to_code(vin_x10));
}
