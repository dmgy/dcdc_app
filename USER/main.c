#include "ddl.h"
#include "sysctrl.h"
#include "wdt.h"
#include "gpio.h"
#include "../HWAPP/bsp_peripheral_clock.h"
#include "../HWAPP/bsp_systemtick.h"
#include "../HWAPP/bsp_adc.h"
#include "../HWAPP/bsp_dac.h"
#include "../HWAPP/bsp_uart.h"
#include "../SWAPP/dcdc_param.h"
#include "../SWAPP/modbus.h"
#include "../SWAPP/dcdc_upgrade.h"

#define APP_MEASURE_PERIOD_MS   (100u)

/****************************************************************************************************
函数名称：main
函数说明：DCDC APP 主程序：参数加载、DAC 给定输出、Modbus RTU 从机通信与采集上报
输入参数：
返 回 值：
其    他：
****************************************************************************************************/
int main(void)
{
    const dcdc_param_t *param;
    uint32_t measure_tick;

    BspPeripheralClockInit();

    /* 必须在 WDT 时钟开启后立即初始化并启动，避免未配置状态下意外超时 */
    Wdt_Init(WdtResetEn, WdtT500ms);
    Wdt_Start();

    /* 上电读取配置参数（无效或低于启动阈值时使用默认 80V / 50V） */
    DcdcParamInit();

    BspAdcInit();
    BspDacInit();
    BspUart0Init(9600u);
    ModbusInit();

    /* 硬件滴答定时器与全局定时器初始化（必须放在最后，DDL 库的 delay10us 会重写 SysTick->CTRL） */
    SystemTickInit(48);

    /* 开全局中断（Reset 后 PRIMASK=1 全局屏蔽，SysTick_Config 只开了 TICKINT 没开全局） */
    __enable_irq();

    /* 按配置参数建立初始输出电压与输入跟随电压给定 */
    param = DcdcParamGet();
    BspDacSetOutput(param->vo_x10, param->vin_x10);

    measure_tick = TimerSystemTime();
    while (1)
    {
        Wdt_Feed();
        ModbusPoll();
        DcdcUpgradePoll();

        /* 周期采集输出电压/电流，供 0x0003/0x0004 寄存器读取 */
        if ((TimerSystemTime() - measure_tick) >= APP_MEASURE_PERIOD_MS)
        {
            measure_tick = TimerSystemTime();
            ModbusSetMeasurements(BspAdcGetOutputVoltageX10(),
                                  BspAdcGetOutputCurrentX10());
        }
    }
}
