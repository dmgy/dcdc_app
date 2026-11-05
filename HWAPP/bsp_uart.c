#include "bsp_uart.h"
#include "ddl.h"
#include "sysctrl.h"
#include "uart.h"
#include "gpio.h"

#define BSP_UART_RX_RING_SIZE   (256u)
#define BSP_UART_RX_RING_MASK   (BSP_UART_RX_RING_SIZE - 1u)

static volatile uint8_t  s_rx_buf[BSP_UART_RX_RING_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;

void BspUart0Init(uint32_t baud)
{
    stc_gpio_cfg_t gpio_cfg;
    stc_uart_cfg_t uart_cfg;

    DDL_ZERO_STRUCT(gpio_cfg);
    DDL_ZERO_STRUCT(uart_cfg);

    s_rx_head = 0u;
    s_rx_tail = 0u;

    /* 串口引脚按硬件文档：PA08 = UART_TX，PA09 = UART_RX */
    gpio_cfg.enDir = GpioDirOut;
    gpio_cfg.enPu  = GpioPuDisable;
    gpio_cfg.enPd  = GpioPdDisable;
    (void)Gpio_Init(GpioPortA, GpioPin8, &gpio_cfg);
    (void)Gpio_SetAfMode(GpioPortA, GpioPin8, GpioAf1);

    gpio_cfg.enDir = GpioDirIn;
    gpio_cfg.enPu  = GpioPuEnable;
    (void)Gpio_Init(GpioPortA, GpioPin9, &gpio_cfg);
    (void)Gpio_SetAfMode(GpioPortA, GpioPin9, GpioAf1);

    uart_cfg.enRunMode  = UartMskMode1;       /* 8 位数据 */
    uart_cfg.enMmdorCk  = UartMskDataOrAddr;  /* 无奇偶校验 */
    uart_cfg.enStopBit  = UartMsk1bit;
    uart_cfg.stcBaud.enClkDiv = UartMsk8Or16Div;
    uart_cfg.stcBaud.u32Pclk  = Sysctrl_GetPClkFreq();
    uart_cfg.stcBaud.u32Baud  = baud;
    (void)Uart_Init(M0P_UART0, &uart_cfg);

    Uart_ClrStatus(M0P_UART0, UartRC);
    Uart_ClrStatus(M0P_UART0, UartTC);
    (void)Uart_EnableIrq(M0P_UART0, UartRxIrq);
    NVIC_ClearPendingIRQ(UART0_2_IRQn);
    NVIC_SetPriority(UART0_2_IRQn, 3u);
    NVIC_EnableIRQ(UART0_2_IRQn);
}

uint16_t BspUart0Read(uint8_t *buf, uint16_t max_len)
{
    uint16_t count = 0u;

    if (buf == NULL)
    {
        return 0u;
    }

    while ((count < max_len) && (s_rx_tail != s_rx_head))
    {
        buf[count] = s_rx_buf[s_rx_tail];
        s_rx_tail = (uint16_t)((s_rx_tail + 1u) & BSP_UART_RX_RING_MASK);
        count++;
    }
    return count;
}

void BspUart0Write(const uint8_t *buf, uint16_t len)
{
    uint16_t index;

    if (buf == NULL)
    {
        return;
    }

    for (index = 0u; index < len; index++)
    {
        (void)Uart_SendDataPoll(M0P_UART0, buf[index]);
    }
}

/****************************************************************************************************
函数名称：UART0_2_IRQHandler
函数说明：UART0 接收中断，仅做数据搬运
输入参数：
返 回 值：
其    他：
****************************************************************************************************/
void UART0_2_IRQHandler(void)
{
    uint16_t next;

    if (Uart_GetStatus(M0P_UART0, UartRC) == TRUE)
    {
        uint8_t data = Uart_ReceiveData(M0P_UART0);
        Uart_ClrStatus(M0P_UART0, UartRC);

        next = (uint16_t)((s_rx_head + 1u) & BSP_UART_RX_RING_MASK);
        if (next != s_rx_tail)
        {
            s_rx_buf[s_rx_head] = data;
            s_rx_head = next;
        }
    }

    if (Uart_GetStatus(M0P_UART0, UartFE) == TRUE)
    {
        Uart_ClrStatus(M0P_UART0, UartFE);
    }
    if (Uart_GetStatus(M0P_UART0, UartPE) == TRUE)
    {
        Uart_ClrStatus(M0P_UART0, UartPE);
    }
}
