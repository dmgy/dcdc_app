#include "../HWAPP/bsp_peripheral_clock.h"
#include "sysctrl.h"

void BspPeripheralClockInit(void)
{
    /* 显式设置 PCLK_DIV=1，保证 UART/ADC 等外设时钟 = HCLK = 4MHz
     * Reset 后 PCLK_PRS 默认值不确定，若为 HCLK/8 则 UART 9600 波特率误差达 -7% */
    (void)Sysctrl_SetPCLKDiv(SysctrlPclkDiv1);

    (void)Sysctrl_SetPeripheralGate(SysctrlPeripheralGpio, TRUE);
    (void)Sysctrl_SetPeripheralGate(SysctrlPeripheralWdt, TRUE);
    (void)Sysctrl_SetPeripheralGate(SysctrlPeripheralAdcBgr, TRUE);
    (void)Sysctrl_SetPeripheralGate(SysctrlPeripheralDac, TRUE);
    (void)Sysctrl_SetPeripheralGate(SysctrlPeripheralUart0, TRUE);
}
