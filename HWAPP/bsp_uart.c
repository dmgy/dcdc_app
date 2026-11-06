#include "bsp_uart.h"
#include "ddl.h"
#include "sysctrl.h"
#if BSP_UART0_HW_ENABLE
#include "uart.h"
#endif
#include "bsp_systemtick.h"
#include "gpio.h"

#define BSP_UART_RX_RING_SIZE   (256u)
#define BSP_UART_RX_RING_MASK   (BSP_UART_RX_RING_SIZE - 1u)

static volatile uint8_t  s_rx_buf[BSP_UART_RX_RING_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;



#if BSP_UART0_HW_ENABLE
void BspUart0Init(uint32_t baud)
{
    stc_gpio_cfg_t gpio_cfg;
    stc_uart_cfg_t uart_cfg;

    DDL_ZERO_STRUCT(gpio_cfg);
    DDL_ZERO_STRUCT(uart_cfg);

    s_rx_head = 0u;
    s_rx_tail = 0u;

    /* UART0 引脚（依据 DDL 官方例程复用定义）：
       PA08 = UART0_TX，PA10 = UART0_RX
       注意：PA09 的 AF1 同样是 UART0_TX，不能作为 RX 使用 */
    gpio_cfg.enDir = GpioDirOut;
    gpio_cfg.enPu  = GpioPuDisable;
    gpio_cfg.enPd  = GpioPdDisable;
    (void)Gpio_Init(GpioPortA, GpioPin8, &gpio_cfg);
    (void)Gpio_SetAfMode(GpioPortA, GpioPin8, GpioAf1);

    gpio_cfg.enDir = GpioDirIn;
    gpio_cfg.enPu  = GpioPuEnable;
    (void)Gpio_Init(GpioPortA, GpioPin10, &gpio_cfg);
    (void)Gpio_SetAfMode(GpioPortA, GpioPin10, GpioAf1);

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

#else
/* TIM0: RX sampling; TIM1: TX bits. Both use PCLK / 1, mode 0. */
static uint16_t s_bit_reload;
static uint16_t s_half_reload;
static uint8_t s_rx_state;
static uint8_t s_rx_data;
static volatile uint8_t s_tx_busy;
static volatile uint16_t s_tx_shift;
static volatile uint8_t s_tx_left;

static void SoftRxRearm(void)
{
    M0P_TIM0_MODE0->M0CR_f.CTEN = 0u;
    s_rx_state = 0u;
    M0P_GPIO->PA_ICLR = ~(1u << 9);
    M0P_GPIO->PAFIE |= (1u << 9);
}

void BspUart0Init(uint32_t baud)
{
    stc_gpio_cfg_t cfg;
    uint32_t ticks;

    NVIC_DisableIRQ(UART0_2_IRQn);
    (void)Sysctrl_SetPeripheralGate(SysctrlPeripheralBaseTim, TRUE);
    M0P_TIM0_MODE0->M0CR = 0u;
    M0P_TIM1_MODE0->M0CR = 0u;
    NVIC_DisableIRQ(TIM0_IRQn);
    NVIC_DisableIRQ(TIM1_IRQn);
    M0P_GPIO->PAFIE &= ~(1u << 9);
    s_rx_head = 0u;
    s_rx_tail = 0u;
    s_tx_busy = 0u;
    s_bit_reload = 0u;
    s_rx_state = 0u;
    /* This driver is sized for the existing 9600 baud protocol. */
    if (baud != 9600u)
    {
        return;
    }
    ticks = (Sysctrl_GetPClkFreq() + baud / 2u) / baud;
    if ((ticks < 16u) || (ticks > 65535u))
    {
        return;
    }
    s_bit_reload = (uint16_t)(65536u - ticks);
    s_half_reload = (uint16_t)(65536u - ticks / 2u);
    DDL_ZERO_STRUCT(cfg);
    cfg.enDir = GpioDirOut;
    cfg.enPu = GpioPuDisable;
    cfg.enPd = GpioPdDisable;
    cfg.bOutputVal = TRUE;
    M0P_GPIO->PAOUT |= (1u << 8);
    (void)Gpio_SetAfMode(GpioPortA, GpioPin8, GpioAf0);
    (void)Gpio_Init(GpioPortA, GpioPin8, &cfg);
    cfg.enDir = GpioDirIn;
    cfg.enPu = GpioPuEnable;
    (void)Gpio_SetAfMode(GpioPortA, GpioPin9, GpioAf0);
    (void)Gpio_Init(GpioPortA, GpioPin9, &cfg);
    M0P_TIM0_MODE0->M0CR_f.MD = 1u;
    M0P_TIM1_MODE0->M0CR_f.MD = 1u;
    M0P_TIM0_MODE0->M0CR_f.UIE = 1u;
    M0P_TIM1_MODE0->M0CR_f.UIE = 1u;
    M0P_TIM0_MODE0->ARR = s_bit_reload;
    M0P_TIM1_MODE0->ARR = s_bit_reload;
    M0P_TIM0_MODE0->ICLR = 0u;
    M0P_TIM1_MODE0->ICLR = 0u;
    NVIC_ClearPendingIRQ(TIM0_IRQn);
    NVIC_ClearPendingIRQ(TIM1_IRQn);
    NVIC_ClearPendingIRQ(PORTA_IRQn);
    NVIC_SetPriority(PORTA_IRQn, 0u);
    NVIC_SetPriority(TIM0_IRQn, 0u);
    NVIC_SetPriority(TIM1_IRQn, 1u);
    NVIC_EnableIRQ(TIM0_IRQn);
    NVIC_EnableIRQ(TIM1_IRQn);
    SoftRxRearm();
    NVIC_EnableIRQ(PORTA_IRQn);
}

void PORTA_IRQHandler(void)
{
    if ((M0P_GPIO->PA_STAT & (1u << 9)) != 0u)
    {
        M0P_GPIO->PAFIE &= ~(1u << 9);
        M0P_GPIO->PA_ICLR = ~(1u << 9);
        M0P_TIM0_MODE0->CNT = s_half_reload;
        M0P_TIM0_MODE0->ICLR = 0u;
        s_rx_data = 0u;
        s_rx_state = 1u;
        M0P_TIM0_MODE0->M0CR_f.CTEN = 1u;
    }
}

void TIM0_IRQHandler(void)
{
    uint16_t next;
    uint32_t high = M0P_GPIO->PAIN & (1u << 9);
    M0P_TIM0_MODE0->ICLR = 0u;
    if (s_rx_state == 1u)
    {
        if (high != 0u)
        {
            SoftRxRearm(); /* False start. */
            return;
        }
    }
    else if ((s_rx_state >= 2u) && (s_rx_state <= 9u))
    {
        if (high != 0u)
        {
            s_rx_data |= (uint8_t)(1u << (s_rx_state - 2u));
        }
    }
    else
    {
        if ((s_rx_state == 10u) && (high != 0u))
        {
            next = (uint16_t)((s_rx_head + 1u) & BSP_UART_RX_RING_MASK);
            if (next != s_rx_tail)
            {
                s_rx_buf[s_rx_head] = s_rx_data;
                s_rx_head = next;
            }
        }
        SoftRxRearm(); /* Drop framing errors, wait for a fresh edge. */
        return;
    }
    s_rx_state++;
}

void TIM1_IRQHandler(void)
{
    M0P_TIM1_MODE0->ICLR = 0u;
    if (s_tx_left != 0u)
    {
        if ((s_tx_shift & 1u) != 0u)
        {
            M0P_GPIO->PAOUT |= (1u << 8);
        }
        else
        {
            M0P_GPIO->PAOUT &= ~(1u << 8);
        }
        s_tx_shift >>= 1;
        s_tx_left--;
    }
    else
    {
        M0P_TIM1_MODE0->M0CR_f.CTEN = 0u;
        s_tx_busy = 0u; /* Only after a complete stop bit. */
    }
}
#endif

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

#if !BSP_UART0_HW_ENABLE
    /* Blocking API: main context, with interrupts enabled. */
    if ((__get_PRIMASK() != 0u) || (s_bit_reload == 0u))
    {
        return;
    }
#endif
    for (index = 0u; index < len; index++)
    {
#if BSP_UART0_HW_ENABLE
        (void)Uart_SendDataPoll(M0P_UART0, buf[index]);
#else
        uint32_t start = TimerSystemTime();
        s_tx_shift = (uint16_t)(buf[index] | 0x100u);
        s_tx_left = 9u;
        s_tx_busy = 1u;
        M0P_TIM1_MODE0->CNT = s_bit_reload;
        M0P_TIM1_MODE0->ICLR = 0u;
        M0P_GPIO->PAOUT &= ~(1u << 8);
        M0P_TIM1_MODE0->M0CR_f.CTEN = 1u;
        while (s_tx_busy != 0u)
        {
            if ((TimerSystemTime() - start) >= 20u)
            {
                M0P_TIM1_MODE0->M0CR_f.CTEN = 0u;
                M0P_GPIO->PAOUT |= (1u << 8);
                s_tx_busy = 0u;
                return;
            }
            __NOP();
        }
#endif
    }
}

/****************************************************************************************************
函数名称：UART0_2_IRQHandler
函数说明：UART0 接收中断，仅做数据搬运
输入参数：
返 回 值：
其    他：
****************************************************************************************************/
#if BSP_UART0_HW_ENABLE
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

#endif
