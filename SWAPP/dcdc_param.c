#include "dcdc_param.h"
#include "../HWAPP/bsp_flash.h"
#include "ModbusCRC.h"

#define DCDC_PARAM_MAGIC   (0x44434443u)  /* "DCDC" */
#define DCDC_PARAM_WORDS   (3u)

/* Flash 配置区记录：magic + 设定值 + CRC16（前 8 字节） */
typedef struct
{
    uint32_t magic;
    uint32_t value;     /* bit15:0 = vo_x10，bit31:16 = vin_x10 */
    uint32_t crc;
} dcdc_param_record_t;

static dcdc_param_t s_param;

static uint16_t record_crc(const dcdc_param_record_t *record)
{
    return CRC16_Modbus((uint8_t *)record, 8u);
}

static uint8_t param_valid(uint16_t value)
{
    return (uint8_t)(value <= DCDC_PARAM_MAX_X10);
}

void DcdcParamInit(void)
{
    dcdc_param_record_t record;
    uint16_t vo_x10;
    uint16_t vin_x10;

    BspFlashRead(FLASH_USER_DATA_ADDR, (uint32_t *)&record, DCDC_PARAM_WORDS);

    if ((record.magic == DCDC_PARAM_MAGIC) && (record.crc == (uint32_t)record_crc(&record)))
    {
        vo_x10  = (uint16_t)(record.value & 0xFFFFu);
        vin_x10 = (uint16_t)(record.value >> 16);
        if ((param_valid(vo_x10) != 0u) && (param_valid(vin_x10) != 0u))
        {
            /* 兼容旧配置：低于启动阈值时，各通道分别恢复默认值。 */
            s_param.vo_x10  = (vo_x10 < 540u) ? DCDC_PARAM_DEFAULT_VO_X10 : vo_x10;
            s_param.vin_x10 = (vin_x10 < 300u) ? DCDC_PARAM_DEFAULT_VIN_X10 : vin_x10;
            return;
        }
    }

    s_param.vo_x10  = DCDC_PARAM_DEFAULT_VO_X10;
    s_param.vin_x10 = DCDC_PARAM_DEFAULT_VIN_X10;
}

const dcdc_param_t *DcdcParamGet(void)
{
    return &s_param;
}

dcdc_param_result_t DcdcParamSet(uint16_t vo_x10, uint16_t vin_x10)
{
    dcdc_param_record_t record;
    dcdc_param_record_t verify;
    uint8_t result;

    if ((param_valid(vo_x10) == 0u) || (param_valid(vin_x10) == 0u))
    {
        return DCDC_PARAM_ERR_RANGE;
    }

    record.magic = DCDC_PARAM_MAGIC;
    record.value = (uint32_t)vo_x10 | ((uint32_t)vin_x10 << 16);
    record.crc   = (uint32_t)record_crc(&record);

    result = BspFlashWrite(FLASH_USER_DATA_ADDR, (const uint32_t *)&record, DCDC_PARAM_WORDS);
    if (result != FLASH_OK)
    {
        return DCDC_PARAM_ERR_STORAGE;
    }

    /* 回读校验，确认参数已可靠落盘 */
    BspFlashRead(FLASH_USER_DATA_ADDR, (uint32_t *)&verify, DCDC_PARAM_WORDS);
    if ((verify.magic != record.magic) || (verify.value != record.value) ||
        (verify.crc != record.crc))
    {
        return DCDC_PARAM_ERR_STORAGE;
    }

    s_param.vo_x10  = vo_x10;
    s_param.vin_x10 = vin_x10;
    return DCDC_PARAM_OK;
}
