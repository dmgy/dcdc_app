#include "bsp_adc.h"
#include "ddl.h"
#include "sysctrl.h"
#include "adc.h"
#include "bgr.h"
#include "gpio.h"
#include "../HWAPP/bsp_systemtick.h"

#define BSP_ADC_VREF_MV          (2500u)  /* PB01 外部基准 2.5V */
#define BSP_ADC_FULL_SCALE       (4095u)  /* 12 位 ADC */
#define BSP_ADC_SAMPLE_COUNT     (4u)     /* 每次测量取 4 次平均 */
#define BSP_ADC_TIMEOUT_MS       (2u)

static uint16_t s_last_vo_x10;
static uint16_t s_last_io_x10;

/****************************************************************************************************
函数名称：adc_sample_raw
函数说明：单通道单次转换，返回原始码值
输入参数：ch--采样通道  raw--原始码值
返 回 值：1--成功  0--超时
其    他：
****************************************************************************************************/
static uint8_t adc_sample_raw(en_adc_samp_ch_sel_t ch, uint16_t *raw)
{
    uint32_t start;
    if (raw == NULL)
    {
        return 0u;
    }

    Adc_ClrIrqStatus(AdcMskIrqSgl);
    (void)Adc_CfgSglChannel(ch);
    Adc_SGL_Start();

    start = TimerSystemTime();
    while (Adc_GetIrqStatus(AdcMskIrqSgl) == FALSE)
    {
        if ((TimerSystemTime() - start) > BSP_ADC_TIMEOUT_MS)
        {
            Adc_SGL_Stop();
            return 0u;
        }
    }

    *raw = (uint16_t)Adc_GetSglResult();
    Adc_ClrIrqStatus(AdcMskIrqSgl);
    Adc_SGL_Stop();
    return 1u;
}

/****************************************************************************************************
函数名称：adc_read_average
函数说明：多次采样求平均，抑制通信读数跳变
输入参数：ch--采样通道  avg--平均码值
返 回 值：1--成功  0--转换超时
其    他：
****************************************************************************************************/
static uint8_t adc_read_average(en_adc_samp_ch_sel_t ch, uint16_t *avg)
{
    uint32_t sum = 0u;
    uint16_t raw;
    uint8_t ok_count = 0u;
    uint8_t index;

    for (index = 0u; index < BSP_ADC_SAMPLE_COUNT; index++)
    {
        if (adc_sample_raw(ch, &raw) != 0u)
        {
            sum += raw;
            ok_count++;
        }
    }
    if (ok_count == 0u)
    {
        return 0u;
    }

    *avg = (uint16_t)(sum / ok_count);
    return 1u;
}

void BspAdcInit(void)
{
    stc_adc_cfg_t cfg;

    DDL_ZERO_STRUCT(cfg);

    /* PA01/PA02 为模拟输入，PB01 为 ADC/DAC 共用的外部 2.5V 基准输入 */
    Gpio_SetAnalogMode(GpioPortA, GpioPin1);
    Gpio_SetAnalogMode(GpioPortA, GpioPin2);
    Gpio_SetAnalogMode(GpioPortB, GpioPin1);

    /* RM 31.4/36.1: ADC requires BGR even with an external reference.
     * The DDL enable function includes the required 20 us startup delay.
     * Run before SystemTickInit because delay10us reconfigures SysTick. */
    Bgr_BgrEnable();

    cfg.enAdcMode         = AdcSglMode;
    cfg.enAdcClkDiv       = AdcMskClkDiv1;
    cfg.enAdcSampCycleSel = AdcMskSampCycle12Clk;
    cfg.enAdcRefVolSel    = AdcMskRefVolSelExtern1;  /* 外部基准 PB01 */
    cfg.enAdcOpBuf        = AdcMskBufDisable;
    cfg.enInRef           = AdcMskInRefDisable;
    cfg.enAdcAlign        = AdcAlignRight;
    (void)Adc_Init(&cfg);
}

uint16_t BspAdcGetOutputVoltageX10(void)
{
    uint16_t raw;
    uint32_t vadc_mv;
    uint32_t vo_mv;

    if (adc_read_average(AdcExInputCH2, &raw) == 0u)
    {
        return s_last_vo_x10;
    }

    vadc_mv = ((uint32_t)raw * BSP_ADC_VREF_MV) / BSP_ADC_FULL_SCALE;
    vo_mv = (vadc_mv * 77u) / 2u;  /* VO = Vadc * 77 / 2 */
    s_last_vo_x10 = (uint16_t)(vo_mv / 100u);
    return s_last_vo_x10;
}

uint16_t BspAdcGetOutputCurrentX10(void)
{
    uint16_t raw;
    uint32_t vadc_mv;
    uint32_t io_ma;

    if (adc_read_average(AdcExInputCH1, &raw) == 0u)
    {
        return s_last_io_x10;
    }

    vadc_mv = ((uint32_t)raw * BSP_ADC_VREF_MV) / BSP_ADC_FULL_SCALE;
    io_ma = vadc_mv * 20u;  /* I = Vadc / 0.05 */
    s_last_io_x10 = (uint16_t)(io_ma / 100u);
    return s_last_io_x10;
}
