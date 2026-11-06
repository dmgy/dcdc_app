#include "modbus.h"
#include "../HWAPP/bsp_uart.h"
#include "../HWAPP/bsp_dac.h"
#include "../HWAPP/bsp_systemtick.h"
#include "dcdc_param.h"
#include "dcdc_upgrade.h"
#include "ModbusCRC.h"

/* 功能码 */
#define MODBUS_FC_READ_HOLDING     (0x03u)
#define MODBUS_FC_WRITE_SINGLE     (0x06u)
#define MODBUS_FC_WRITE_MULTIPLE   (0x10u)
#define MODBUS_FC_UPGRADE          (DCDC_UPGRADE_FC)

/* 异常码 */
#define MODBUS_EX_ILLEGAL_FUNCTION (0x01u)
#define MODBUS_EX_ILLEGAL_ADDRESS  (0x02u)
#define MODBUS_EX_ILLEGAL_VALUE    (0x03u)
#define MODBUS_EX_SLAVE_FAILURE    (0x04u)

/* 寄存器地址 */
#define MODBUS_REG_PROTOCOL_VER    (0x0000u)
#define MODBUS_REG_SOFTWARE_VER    (0x0001u)
#define MODBUS_REG_HARDWARE_VER    (0x0002u)
#define MODBUS_REG_OUTPUT_VOLTAGE  (0x0003u)
#define MODBUS_REG_OUTPUT_CURRENT  (0x0004u)
#define MODBUS_REG_VO_RUNTIME      (0x0010u) /* Write only, no Flash save */
#define MODBUS_REG_VIN_RUNTIME     (0x0011u)
#define MODBUS_REG_VO_SET          (0x0020u)
#define MODBUS_REG_VIN_SET         (0x0021u)

#define MODBUS_FRAME_MAX           (260u)  /* 1 地址 + 1 功能码 + 1 字节数 + 255 数据 + 2 CRC */
#define MODBUS_TX_MAX              (260u)
#define MODBUS_FRAME_GAP_MS        (4u)   /* 3.5 字符时间（9600bps 约 4ms） */
#define MODBUS_READ_QTY_MAX        (125u)
#define MODBUS_WRITE_QTY_MAX       (123u)

static uint8_t  s_rx_frame[MODBUS_FRAME_MAX];
static uint8_t  s_tx_frame[MODBUS_TX_MAX];
static uint16_t s_rx_len;
static uint32_t s_rx_last_tick;
static uint8_t  s_rx_discard;

static dcdc_param_t s_runtime_param;

static uint16_t s_vo_meas_x10;
static uint16_t s_io_meas_x10;

static uint16_t get_be16(const uint8_t *buf)
{
    return (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]);
}

static void put_be16(uint8_t *buf, uint16_t value)
{
    buf[0] = (uint8_t)(value >> 8);
    buf[1] = (uint8_t)(value & 0xFFu);
}

/* The legacy CRC helper packs the wire's first byte into bits 15:8.
 * Normalize it here; keep its contract for existing Flash records. */
static uint16_t modbus_crc16(uint8_t *buf, uint16_t len)
{
    uint16_t crc = CRC16_Modbus(buf, len);
    return (uint16_t)((crc >> 8) | (crc << 8));
}

/****************************************************************************************************
函数名称：modbus_send
函数说明：追加 CRC16 并发送应答帧
输入参数：frame--应答内容  len--不含 CRC 的长度
返 回 值：
其    他：Modbus 规定 CRC 低字节先发
****************************************************************************************************/
static void modbus_send(uint8_t *frame, uint16_t len)
{
    uint16_t crc = modbus_crc16(frame, len);

    frame[len++] = (uint8_t)(crc & 0xFFu);
    frame[len++] = (uint8_t)(crc >> 8);
    BspUart0Write(frame, len);
}

static void modbus_send_exception(uint8_t addr, uint8_t fc, uint8_t code)
{
    s_tx_frame[0] = addr;
    s_tx_frame[1] = (uint8_t)(fc | 0x80u);
    s_tx_frame[2] = code;
    modbus_send(s_tx_frame, 3u);
}

static uint8_t modbus_reg_writable(uint16_t reg)
{
    return (uint8_t)((reg == MODBUS_REG_VO_RUNTIME) || (reg == MODBUS_REG_VIN_RUNTIME) ||
                     (reg == MODBUS_REG_VO_SET) || (reg == MODBUS_REG_VIN_SET));
}

static uint8_t modbus_reg_value_valid(uint16_t value)
{
    return (uint8_t)(value <= DCDC_PARAM_MAX_X10);
}

static uint8_t modbus_reg_read(uint16_t reg, uint16_t *value)
{
    const dcdc_param_t *param = DcdcParamGet();

    switch (reg)
    {
        case MODBUS_REG_PROTOCOL_VER:
            *value = DCDC_PROTOCOL_VERSION;
            return 1u;

        case MODBUS_REG_SOFTWARE_VER:
            *value = DCDC_SOFTWARE_VERSION;
            return 1u;

        case MODBUS_REG_HARDWARE_VER:
            *value = DCDC_HARDWARE_VERSION;
            return 1u;

        case MODBUS_REG_OUTPUT_VOLTAGE:
            *value = s_vo_meas_x10;
            return 1u;

        case MODBUS_REG_OUTPUT_CURRENT:
            *value = s_io_meas_x10;
            return 1u;

        case MODBUS_REG_VO_SET:
            *value = param->vo_x10;
            return 1u;

        case MODBUS_REG_VIN_SET:
            *value = param->vin_x10;
            return 1u;

        default:
            return 0u;
    }
}

/****************************************************************************************************
函数名称：modbus_apply_setpoints
函数说明：更新运行设定值和 DAC，仅 0x0020/0x0021 写入 Flash
输入参数：start--起始地址 qty--寄存器数量 next--待应用的运行设定值
返 回 值：0--成功  非0--对应异常码
其    他：
****************************************************************************************************/
static uint8_t modbus_apply_setpoints(uint16_t start, uint16_t qty, const dcdc_param_t *next)
{
    dcdc_param_t saved = *DcdcParamGet();

    /* Persist only explicitly addressed channels; never save the other
     * channel's temporary runtime setting as a side effect. */
    if ((start == MODBUS_REG_VO_SET) || (start == MODBUS_REG_VIN_SET))
    {
        if (start == MODBUS_REG_VO_SET)
        {
            saved.vo_x10 = next->vo_x10;
        }
        if ((start == MODBUS_REG_VIN_SET) || (qty == 2u))
        {
            saved.vin_x10 = next->vin_x10;
        }
        if (DcdcParamSet(saved.vo_x10, saved.vin_x10) != DCDC_PARAM_OK)
        {
            return MODBUS_EX_SLAVE_FAILURE;
        }
    }
    s_runtime_param = *next;
    BspDacSetOutput(next->vo_x10, next->vin_x10);
    return 0u;
}

static void modbus_handle_read(uint8_t addr, uint16_t len)
{
    uint16_t start;
    uint16_t qty;
    uint16_t index;
    uint16_t value;

    if (len != 8u)
    {
        return;
    }

    start = get_be16(&s_rx_frame[2]);
    qty   = get_be16(&s_rx_frame[4]);

    if ((qty < 1u) || (qty > MODBUS_READ_QTY_MAX))
    {
        modbus_send_exception(addr, MODBUS_FC_READ_HOLDING, MODBUS_EX_ILLEGAL_VALUE);
        return;
    }

    for (index = 0u; index < qty; index++)
    {
        if (modbus_reg_read((uint16_t)(start + index), &value) == 0u)
        {
            modbus_send_exception(addr, MODBUS_FC_READ_HOLDING, MODBUS_EX_ILLEGAL_ADDRESS);
            return;
        }
    }

    s_tx_frame[0] = addr;
    s_tx_frame[1] = MODBUS_FC_READ_HOLDING;
    s_tx_frame[2] = (uint8_t)(qty * 2u);
    for (index = 0u; index < qty; index++)
    {
        (void)modbus_reg_read((uint16_t)(start + index), &value);
        put_be16(&s_tx_frame[3u + (index * 2u)], value);
    }
    modbus_send(s_tx_frame, (uint16_t)(3u + (qty * 2u)));
}

static void modbus_handle_write_single(uint8_t addr, uint8_t respond, uint16_t len)
{
    uint16_t reg;
    uint16_t value;
    uint8_t result;
    dcdc_param_t param;

    if (len != 8u)
    {
        return;
    }

    reg   = get_be16(&s_rx_frame[2]);
    value = get_be16(&s_rx_frame[4]);

    if (modbus_reg_writable(reg) == 0u)
    {
        if (respond != 0u)
        {
            modbus_send_exception(addr, MODBUS_FC_WRITE_SINGLE, MODBUS_EX_ILLEGAL_ADDRESS);
        }
        return;
    }
    if (modbus_reg_value_valid(value) == 0u)
    {
        if (respond != 0u)
        {
            modbus_send_exception(addr, MODBUS_FC_WRITE_SINGLE, MODBUS_EX_ILLEGAL_VALUE);
        }
        return;
    }

    param = s_runtime_param;
    if ((reg == MODBUS_REG_VO_SET) || (reg == MODBUS_REG_VO_RUNTIME))
    {
        param.vo_x10 = value;
    }
    else
    {
        param.vin_x10 = value;
    }

    result = modbus_apply_setpoints(reg, 1u, &param);
    if (result != 0u)
    {
        if (respond != 0u)
        {
            modbus_send_exception(addr, MODBUS_FC_WRITE_SINGLE, result);
        }
        return;
    }

    if (respond != 0u)
    {
        s_tx_frame[0] = s_rx_frame[0];
        s_tx_frame[1] = s_rx_frame[1];
        s_tx_frame[2] = s_rx_frame[2];
        s_tx_frame[3] = s_rx_frame[3];
        s_tx_frame[4] = s_rx_frame[4];
        s_tx_frame[5] = s_rx_frame[5];
        modbus_send(s_tx_frame, 6u);
    }
}

static void modbus_handle_write_multiple(uint8_t addr, uint8_t respond, uint16_t len)
{
    uint16_t start;
    uint16_t qty;
    uint16_t byte_count;
    uint16_t index;
    uint16_t reg;
    uint16_t value;
    uint8_t exception = 0u;
    uint8_t changed = 0u;
    dcdc_param_t param;

    if (len < 11u)
    {
        return;
    }

    start      = get_be16(&s_rx_frame[2]);
    qty        = get_be16(&s_rx_frame[4]);
    byte_count = s_rx_frame[6];

    if ((qty < 1u) || (qty > MODBUS_WRITE_QTY_MAX) ||
        (byte_count != (qty * 2u)) || (len != (uint16_t)(9u + byte_count)))
    {
        if (respond != 0u)
        {
            modbus_send_exception(addr, MODBUS_FC_WRITE_MULTIPLE, MODBUS_EX_ILLEGAL_VALUE);
        }
        return;
    }

    param = s_runtime_param;
    for (index = 0u; index < qty; index++)
    {
        reg   = (uint16_t)(start + index);
        value = get_be16(&s_rx_frame[7u + (index * 2u)]);

        if (modbus_reg_writable(reg) == 0u)
        {
            exception = MODBUS_EX_ILLEGAL_ADDRESS;
            break;
        }
        if (modbus_reg_value_valid(value) == 0u)
        {
            exception = MODBUS_EX_ILLEGAL_VALUE;
            break;
        }

        if ((reg == MODBUS_REG_VO_SET) || (reg == MODBUS_REG_VO_RUNTIME))
        {
            param.vo_x10 = value;
        }
        else
        {
            param.vin_x10 = value;
        }
        changed = 1u;
    }

    if (exception == 0u)
    {
        if (changed != 0u)
        {
            exception = modbus_apply_setpoints(start, qty, &param);
        }
    }

    if (exception != 0u)
    {
        if (respond != 0u)
        {
            modbus_send_exception(addr, MODBUS_FC_WRITE_MULTIPLE, exception);
        }
        return;
    }

    if (respond != 0u)
    {
        s_tx_frame[0] = s_rx_frame[0];
        s_tx_frame[1] = s_rx_frame[1];
        s_tx_frame[2] = s_rx_frame[2];
        s_tx_frame[3] = s_rx_frame[3];
        s_tx_frame[4] = s_rx_frame[4];
        s_tx_frame[5] = s_rx_frame[5];
        modbus_send(s_tx_frame, 6u);
    }
}

/****************************************************************************************************
函数名称：modbus_process_frame
函数说明：校验 CRC、地址并分发功能码
输入参数：len--整帧长度（含 CRC）
返 回 值：
其    他：
****************************************************************************************************/
static void modbus_process_frame(uint16_t len)
{
    uint8_t addr;
    uint8_t fc;
    uint8_t respond;
    uint16_t rx_crc;
    uint16_t calc_crc;

    if (len < 4u)
    {
        return;
    }

    rx_crc = (uint16_t)((uint16_t)s_rx_frame[len - 2u] |
                        ((uint16_t)s_rx_frame[len - 1u] << 8));
    calc_crc = modbus_crc16(s_rx_frame, (uint16_t)(len - 2u));
    if (rx_crc != calc_crc)
    {
        return;
    }

    addr = s_rx_frame[0];
    if ((addr != DCDC_MODBUS_SLAVE_ADDR) && (addr != DCDC_MODBUS_BCAST_ADDR))
    {
        return;
    }
    respond = (uint8_t)((addr == DCDC_MODBUS_BCAST_ADDR) ? 0u : 1u);

    fc = s_rx_frame[1];
    switch (fc)
    {
        case MODBUS_FC_READ_HOLDING:
            if (respond != 0u)
            {
                modbus_handle_read(addr, len);
            }
            break;

        case MODBUS_FC_WRITE_SINGLE:
            modbus_handle_write_single(addr, respond, len);
            break;

        case MODBUS_FC_WRITE_MULTIPLE:
            modbus_handle_write_multiple(addr, respond, len);
            break;

        case MODBUS_FC_UPGRADE:
            if (respond != 0u)
            {
                uint16_t data_len = (len >= 5u) ? (uint16_t)(len - 5u) : 0u;
                uint16_t resp_len = DcdcUpgradeHandle(&s_rx_frame[3], data_len,
                                                      &s_tx_frame[3]);

                if (resp_len > 0u)
                {
                    s_tx_frame[0] = addr;
                    s_tx_frame[1] = MODBUS_FC_UPGRADE;
                    s_tx_frame[2] = (uint8_t)resp_len;
                    modbus_send(s_tx_frame, (uint16_t)(3u + resp_len));
                }
            }
            break;

        default:
            if (respond != 0u)
            {
                modbus_send_exception(addr, fc, MODBUS_EX_ILLEGAL_FUNCTION);
            }
            break;
    }
}

void ModbusInit(void)
{
    s_runtime_param = *DcdcParamGet();
    s_rx_len = 0u;
    s_rx_discard = 0u;
    s_rx_last_tick = TimerSystemTime();
    s_vo_meas_x10 = 0u;
    s_io_meas_x10 = 0u;
    DcdcUpgradeInit();
}

void ModbusPoll(void)
{
    uint8_t data[32];
    uint16_t count;
    uint16_t index;
    uint32_t now;

    for (;;)
    {
        count = BspUart0Read(data, (uint16_t)sizeof(data));
        if (count == 0u)
        {
            break;
        }

        for (index = 0u; index < count; index++)
        {
            if (s_rx_discard != 0u)
            {
                continue;
            }
            if (s_rx_len >= MODBUS_FRAME_MAX)
            {
                s_rx_len = 0u;
                s_rx_discard = 1u;
                continue;
            }
            s_rx_frame[s_rx_len++] = data[index];
        }
        s_rx_last_tick = TimerSystemTime();
    }

    now = TimerSystemTime();
    if ((now - s_rx_last_tick) < MODBUS_FRAME_GAP_MS)
    {
        return;
    }

    if ((s_rx_discard == 0u) && (s_rx_len > 0u))
    {
        modbus_process_frame(s_rx_len);
    }
    s_rx_len = 0u;
    s_rx_discard = 0u;
}

void ModbusSetMeasurements(uint16_t vo_x10, uint16_t io_x10)
{
    s_vo_meas_x10 = vo_x10;
    s_io_meas_x10 = io_x10;
}
