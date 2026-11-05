#include "dcdc_upgrade.h"
#include "../HWAPP/bsp_flash.h"
#include "../HWAPP/bsp_systemtick.h"
#include "ModbusCRC.h"
#include "modbus.h"
#include "iap.h"
#include "ddl.h"

/* 升级帧类型（数据域首字节） */
#define UPG_FRAME_REQUEST       (0x01u)  /* 升级请求 */
#define UPG_FRAME_PACKET_INFO   (0x02u)  /* 升级数据包序号与大小 */
#define UPG_FRAME_DATA          (0x03u)  /* 升级数据传输 */
#define UPG_FRAME_PACKET_CHECK  (0x04u)  /* 升级数据包校验 */
#define UPG_FRAME_FINISH        (0x05u)  /* 升级结束 */

/* 升级类型：仅支持“自身 app 升级” */
#define UPG_TYPE_SELF_APP       (0x02u)

#define UPG_FILE_MAGIC          (0xF5u)  /* 16 字节文件头首字节 */
#define UPG_FILE_SIZE_MIN       (DCDC_UPGRADE_FILE_HDR_LEN + 8u)
#define UPG_REBOOT_DELAY_MS     (100u)   /* 应答发出后延时复位 */

static uint8_t  s_active;           /* 已收到有效的升级请求 */
static uint8_t  s_latched_fault;    /* 无应答帧产生的故障，在下一应答帧上报 */
static uint8_t  s_hw_type;          /* 升级请求中的硬件类型 */
static uint16_t s_version;          /* 升级请求中的软件版本 */
static uint32_t s_file_size;        /* 升级请求中的文件大小 */
static uint32_t s_hdr_file_crc;     /* 文件头中的整文件 CRC32 */

static uint32_t s_packet_index;     /* 期望的数据包序号，从 1 开始 */
static uint32_t s_file_rx;          /* 已接收文件字节数（含 16 字节文件头） */
static uint32_t s_file_crc;         /* 整文件 CRC32（含文件头） */
static uint32_t s_app_len;          /* 应用数据字节数（不含文件头） */
static uint32_t s_app_crc;          /* 应用数据 CRC32（不含文件头） */
static uint32_t s_flash_addr;       /* APP2 下一个写入地址 */
static uint32_t s_erase_addr;       /* APP2 下一个待擦除扇区 */

static uint8_t  s_pkt_buf[DCDC_UPGRADE_PACKET_MAX];
static uint16_t s_pkt_len;

static uint8_t  s_pending[4];       /* 未满一个字的剩余数据，跨包保持对齐 */
static uint8_t  s_pending_len;

static uint8_t  s_reset_pending;
static uint32_t s_reset_tick;

static uint16_t upg_get_be16(const uint8_t *buf)
{
    return (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]);
}

static uint32_t upg_get_be32(const uint8_t *buf)
{
    return ((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16) |
           ((uint32_t)buf[2] << 8) | (uint32_t)buf[3];
}

static void upg_put_be32(uint8_t *buf, uint32_t value)
{
    buf[0] = (uint8_t)(value >> 24);
    buf[1] = (uint8_t)(value >> 16);
    buf[2] = (uint8_t)(value >> 8);
    buf[3] = (uint8_t)(value);
}

/****************************************************************************************************
函数名称：upg_reset
函数说明：清空一次升级的全部上下文（不影响待复位标志）
输入参数：
返 回 值：
其    他：
****************************************************************************************************/
static void upg_reset(void)
{
    s_active       = 0u;
    s_latched_fault = 0u;
    s_hw_type      = 0u;
    s_version      = 0u;
    s_file_size    = 0u;
    s_hdr_file_crc = 0u;
    s_packet_index = 1u;
    s_file_rx      = 0u;
    s_file_crc     = 0u;
    s_app_len      = 0u;
    s_app_crc      = 0u;
    s_flash_addr   = FLASH_APP2_ADDR;
    s_erase_addr   = FLASH_APP2_ADDR;
    s_pkt_len      = 0u;
    s_pending_len  = 0u;
}

/****************************************************************************************************
函数名称：upg_version_ok
函数说明：版本检查：主版本号、次版本号相同且阶段版本号高于当前版本才允许升级
输入参数：new_ver--升级文件软件版本（高字节高 4 位主版本，低 4 位次版本；低字节阶段版本）
返 回 值：1--允许升级  0--不允许
其    他：
****************************************************************************************************/
static uint8_t upg_version_ok(uint16_t new_ver)
{
    uint16_t cur_ver = DCDC_SOFTWARE_VERSION;

    if (((new_ver >> 12) & 0x0Fu) != ((cur_ver >> 12) & 0x0Fu))
    {
        return 0u;
    }
    if (((new_ver >> 8) & 0x0Fu) != ((cur_ver >> 8) & 0x0Fu))
    {
        return 0u;
    }
    return (uint8_t)((new_ver & 0xFFu) > (cur_ver & 0xFFu));
}

/****************************************************************************************************
函数名称：upg_check_header
函数说明：校验 16 字节升级文件头
输入参数：hdr--文件头
返 回 值：故障码（0 表示通过）
其    他：文件头格式：0xF5 | 硬件类型 | 软件版本(2) | 文件大小(4) | 文件CRC32(4) | 包头CRC32(4)
****************************************************************************************************/
static uint8_t upg_check_header(const uint8_t *hdr)
{
    if (hdr[0] != UPG_FILE_MAGIC)
    {
        return DCDC_UPG_FAULT_FRAME_CRC;
    }
    if (upg_get_be32(&hdr[12]) != CheckCRC_32(0u, (void *)hdr, 12u))
    {
        return DCDC_UPG_FAULT_FRAME_CRC;
    }
    if ((s_hw_type != 0xFFu) && (hdr[1] != s_hw_type))
    {
        return DCDC_UPG_FAULT_HW_TYPE;
    }
    if (upg_get_be16(&hdr[2]) != s_version)
    {
        return DCDC_UPG_FAULT_VERSION;
    }
    if (upg_get_be32(&hdr[4]) != s_file_size)
    {
        return DCDC_UPG_FAULT_FILE_SIZE;
    }
    s_hdr_file_crc = upg_get_be32(&hdr[8]);
    return DCDC_UPG_FAULT_NONE;
}

/****************************************************************************************************
函数名称：upg_flash_word
函数说明：按需擦除扇区后写入一个 32 位字
输入参数：address--目标地址  value--数据
返 回 值：0--成功  非 0--失败
其    他：APP2 区顺序写入，擦除边界随写入推进，避免擦掉已写入的包数据
****************************************************************************************************/
static uint8_t upg_flash_word(uint32_t address, uint32_t value)
{
    if ((address < FLASH_APP2_ADDR) ||
        (address > (FLASH_APP2_ADDR + FLASH_APP_SIZE - sizeof(uint32_t))))
    {
        return 1u;
    }
    while ((address + sizeof(uint32_t)) > s_erase_addr)
    {
        if (s_erase_addr >= (FLASH_APP2_ADDR + FLASH_APP_SIZE))
        {
            return 1u;
        }
        if (BspFlashEraseSector(s_erase_addr, 1u) != FLASH_OK)
        {
            return 1u;
        }
        s_erase_addr += HC32_FLASH_SECTOR_SIZE;
    }
    if (BspFlashWriteNoErase(address, &value, 1u) != FLASH_OK)
    {
        return 1u;
    }
    return 0u;
}

/****************************************************************************************************
函数名称：upg_flash_write
函数说明：把应用数据写入 APP2（不足一个字的数据暂存，保持后续写入对齐）
输入参数：data--数据  len--长度
返 回 值：0--成功  非 0--失败
其    他：
****************************************************************************************************/
static uint8_t upg_flash_write(const uint8_t *data, uint16_t len)
{
    uint32_t word;

    while (len > 0u)
    {
        s_pending[s_pending_len++] = *data++;
        len--;
        if (s_pending_len == 4u)
        {
            word = (uint32_t)s_pending[0] | ((uint32_t)s_pending[1] << 8) |
                   ((uint32_t)s_pending[2] << 16) | ((uint32_t)s_pending[3] << 24);
            if (upg_flash_word(s_flash_addr, word) != 0u)
            {
                return 1u;
            }
            s_flash_addr += sizeof(uint32_t);
            s_pending_len = 0u;
        }
    }
    return 0u;
}

/****************************************************************************************************
函数名称：upg_flash_flush
函数说明：把最后一个不满字的剩余数据补齐 0xFF 后写入
输入参数：
返 回 值：0--成功  非 0--失败
其    他：补齐只发生在文件末尾，boot 按实际长度计算 CRC 不受影响
****************************************************************************************************/
static uint8_t upg_flash_flush(void)
{
    uint8_t tmp[4] = {0xFFu, 0xFFu, 0xFFu, 0xFFu};
    uint32_t word;
    uint8_t index;

    if (s_pending_len == 0u)
    {
        return 0u;
    }
    for (index = 0u; index < s_pending_len; index++)
    {
        tmp[index] = s_pending[index];
    }
    word = (uint32_t)tmp[0] | ((uint32_t)tmp[1] << 8) |
           ((uint32_t)tmp[2] << 16) | ((uint32_t)tmp[3] << 24);
    if (upg_flash_word(s_flash_addr, word) != 0u)
    {
        return 1u;
    }
    s_flash_addr += sizeof(uint32_t);
    s_pending_len = 0u;
    return 0u;
}

/****************************************************************************************************
函数名称：upg_flash_crc32
函数说明：回读 APP2 内容计算 CRC32，用于写入校验
输入参数：address--起始地址  len--长度
返 回 值：CRC32
其    他：
****************************************************************************************************/
static uint32_t upg_flash_crc32(uint32_t address, uint32_t len)
{
    uint8_t buf[64];
    uint32_t crc = 0u;
    uint32_t chunk;
    uint32_t index;

    while (len > 0u)
    {
        chunk = (len > (uint32_t)sizeof(buf)) ? (uint32_t)sizeof(buf) : len;
        for (index = 0u; index < chunk; index++)
        {
            buf[index] = *(volatile const uint8_t *)(address + index);
        }
        crc = CheckCRC_32(crc, buf, chunk);
        address += chunk;
        len -= chunk;
    }
    return crc;
}

/****************************************************************************************************
函数名称：upg_verify_packet
函数说明：校验一个数据包：序号、长度、CRC32，校验通过后写入 APP2
输入参数：index--数据包序号  crc--数据包 CRC32  len--数据包长度
返 回 值：故障码（0 表示通过）
其    他：第 1 包前 16 字节为文件头，不写入 APP2，但参与整文件 CRC
****************************************************************************************************/
static uint8_t upg_verify_packet(uint32_t index, uint32_t crc, uint16_t len)
{
    uint8_t fault;
    uint16_t skip = 0u;
    uint16_t payload_len;

    if (index != s_packet_index)
    {
        return DCDC_UPG_FAULT_PACKET_INDEX;
    }
    if ((len == 0u) || (len > DCDC_UPGRADE_PACKET_MAX))
    {
        return DCDC_UPG_FAULT_PACKET_LEN;
    }
    if (CheckCRC_32(0u, s_pkt_buf, len) != crc)
    {
        return DCDC_UPG_FAULT_FILE_CRC;
    }

    if (index == 1u)
    {
        if (len < DCDC_UPGRADE_FILE_HDR_LEN)
        {
            return DCDC_UPG_FAULT_PACKET_LEN;
        }
        fault = upg_check_header(s_pkt_buf);
        if (fault != DCDC_UPG_FAULT_NONE)
        {
            return fault;
        }
        skip = DCDC_UPGRADE_FILE_HDR_LEN;
    }

    payload_len = (uint16_t)(len - skip);
    if ((s_app_len + (uint32_t)payload_len) > FLASH_APP_SIZE)
    {
        return DCDC_UPG_FAULT_FILE_SIZE;
    }

    s_file_crc = CheckCRC_32(s_file_crc, s_pkt_buf, len);
    s_app_crc  = CheckCRC_32(s_app_crc, &s_pkt_buf[skip], payload_len);
    if (upg_flash_write(&s_pkt_buf[skip], payload_len) != 0u)
    {
        return DCDC_UPG_FAULT_FLASH_WRITE;
    }

    s_app_len += (uint32_t)payload_len;
    s_file_rx += (uint32_t)len;
    s_packet_index++;
    return DCDC_UPG_FAULT_NONE;
}

/****************************************************************************************************
函数名称：upg_finish
函数说明：升级结束处理：长度/整文件 CRC 校验、写入校验、写升级标记并请求复位
输入参数：file_crc--升级文件 CRC32
返 回 值：故障码（0 表示通过）
其    他：标记写为“应用升级”，复位后由 bootloader 把 APP2 拷贝到 APP1
****************************************************************************************************/
static uint8_t upg_finish(uint32_t file_crc)
{
    uint32_t words[4];
    uint32_t sp;
    uint32_t entry;

    if (s_active == 0u)
    {
        return DCDC_UPG_FAULT_TIMEOUT;
    }
    if ((s_file_rx < DCDC_UPGRADE_FILE_HDR_LEN) ||
        (s_app_len != (s_file_rx - DCDC_UPGRADE_FILE_HDR_LEN)))
    {
        return DCDC_UPG_FAULT_PACKET_LEN;
    }
    /* 文件大小允许“含文件头”或“仅应用数据”两种统计方式 */
    if ((s_file_rx != s_file_size) &&
        (s_file_rx != (s_file_size + DCDC_UPGRADE_FILE_HDR_LEN)))
    {
        return DCDC_UPG_FAULT_FILE_SIZE;
    }
    if ((file_crc != s_file_crc) || (file_crc != s_hdr_file_crc))
    {
        return DCDC_UPG_FAULT_FILE_CRC;
    }

    if (upg_flash_flush() != 0u)
    {
        return DCDC_UPG_FAULT_FLASH_WRITE;
    }
    if (upg_flash_crc32(FLASH_APP2_ADDR, s_app_len) != s_app_crc)
    {
        return DCDC_UPG_FAULT_FLASH_VERIFY;
    }

    /* 向量表合理性检查：栈顶位于 RAM，复位向量位于 APP1，避免写入非法镜像 */
    sp    = BspFlashReadWord(FLASH_APP2_ADDR);
    entry = BspFlashReadWord(FLASH_APP2_ADDR + 4u);
    if ((sp < HC32_RAM_BASE_ADDR) || (sp > HC32_RAM_END_ADDR) ||
        ((entry & 1u) == 0u) || ((entry & ~1u) < FLASH_APP1_ADDR) ||
        ((entry & ~1u) >= (FLASH_APP1_ADDR + FLASH_APP_SIZE)))
    {
        return DCDC_UPG_FAULT_FLASH_VERIFY;
    }

    words[0] = IAP_MARK_APP_upgrade;
    words[1] = s_app_len;
    words[2] = s_app_crc;
    words[3] = (uint32_t)s_version;
    if (BspFlashWrite(FLASH_IAP_MARK_ADDR, words, 4u) != FLASH_OK)
    {
        return DCDC_UPG_FAULT_FLASH_WRITE;
    }

    s_active = 0u;
    s_reset_pending = 1u;
    s_reset_tick = TimerSystemTime();
    return DCDC_UPG_FAULT_NONE;
}

/****************************************************************************************************
函数名称：upg_handle_request
函数说明：处理升级请求帧
输入参数：data--数据域  len--数据域长度  resp--应答数据缓冲
返 回 值：应答长度（固定 5）
其    他：
****************************************************************************************************/
static uint16_t upg_handle_request(const uint8_t *data, uint16_t len, uint8_t *resp)
{
    uint8_t fault = DCDC_UPG_FAULT_NONE;
    uint8_t upg_type;
    uint8_t hw_type;
    uint16_t version;
    uint32_t file_size;

    upg_put_be32(resp, 0u);

    if (len != 9u)
    {
        resp[4] = DCDC_UPG_FAULT_FRAME_LEN;
        return 5u;
    }

    upg_type  = data[1];
    hw_type   = data[2];
    version   = upg_get_be16(&data[3]);
    file_size = upg_get_be32(&data[5]);

    if (upg_type != UPG_TYPE_SELF_APP)
    {
        /* 协议无专用故障码，按类型不匹配处理（仅支持自身 app 升级） */
        fault = DCDC_UPG_FAULT_HW_TYPE;
    }
    else if ((hw_type != 0xFFu) && (hw_type != DCDC_UPGRADE_HW_TYPE))
    {
        fault = DCDC_UPG_FAULT_HW_TYPE;
    }
    else if (upg_version_ok(version) == 0u)
    {
        fault = DCDC_UPG_FAULT_VERSION;
    }
    else if ((file_size < UPG_FILE_SIZE_MIN) ||
             (file_size > (FLASH_APP_SIZE + DCDC_UPGRADE_FILE_HDR_LEN)))
    {
        fault = DCDC_UPG_FAULT_FILE_SIZE;
    }
    else
    {
        upg_reset();
        s_active   = 1u;
        s_hw_type  = hw_type;
        s_version  = version;
        s_file_size = file_size;
    }

    resp[4] = fault;
    return 5u;
}

/****************************************************************************************************
函数名称：upg_handle_packet_check
函数说明：处理升级数据包校验帧并应答
输入参数：data--数据域  len--数据域长度  resp--应答数据缓冲
返 回 值：应答长度（固定 5）
其    他：
****************************************************************************************************/
static uint16_t upg_handle_packet_check(const uint8_t *data, uint16_t len, uint8_t *resp)
{
    uint8_t fault;
    uint32_t index;

    index = (len >= 5u) ? upg_get_be32(&data[1]) : 0u;
    upg_put_be32(resp, index);

    if (len != 9u)
    {
        resp[4] = DCDC_UPG_FAULT_FRAME_LEN;
        return 5u;
    }

    if (s_latched_fault != DCDC_UPG_FAULT_NONE)
    {
        fault = s_latched_fault;
        s_latched_fault = DCDC_UPG_FAULT_NONE;
    }
    else if (s_active == 0u)
    {
        fault = DCDC_UPG_FAULT_TIMEOUT;
    }
    else if ((index + 1u) == s_packet_index)
    {
        /* 上一包已校验并写入，主机因未收到应答而重发：直接应答成功，避免重复写入 */
        fault = DCDC_UPG_FAULT_NONE;
        s_pkt_len = 0u;
    }
    else
    {
        fault = upg_verify_packet(index, upg_get_be32(&data[5]), s_pkt_len);
        if (fault == DCDC_UPG_FAULT_NONE)
        {
            s_pkt_len = 0u;
        }
    }

    /* 文件头/长度/FLASH 类错误无法通过重发包恢复，终止本次升级 */
    if ((fault == DCDC_UPG_FAULT_FRAME_CRC) || (fault == DCDC_UPG_FAULT_VERSION) ||
        (fault == DCDC_UPG_FAULT_HW_TYPE) || (fault == DCDC_UPG_FAULT_FILE_SIZE) ||
        (fault == DCDC_UPG_FAULT_FLASH_WRITE))
    {
        s_active = 0u;
    }

    resp[4] = fault;
    return 5u;
}

/****************************************************************************************************
函数名称：upg_handle_finish
函数说明：处理升级结束帧并应答
输入参数：data--数据域  len--数据域长度  resp--应答数据缓冲
返 回 值：应答长度（固定 5）
其    他：
****************************************************************************************************/
static uint16_t upg_handle_finish(const uint8_t *data, uint16_t len, uint8_t *resp)
{
    uint8_t fault;
    uint32_t index;
    uint32_t file_crc;

    index = (s_packet_index > 1u) ? (s_packet_index - 1u) : 0u;
    upg_put_be32(resp, index);

    if (len != 5u)
    {
        resp[4] = DCDC_UPG_FAULT_FRAME_LEN;
        return 5u;
    }

    file_crc = upg_get_be32(&data[1]);
    if (s_latched_fault != DCDC_UPG_FAULT_NONE)
    {
        fault = s_latched_fault;
        s_latched_fault = DCDC_UPG_FAULT_NONE;
        s_active = 0u;
    }
    else
    {
        fault = upg_finish(file_crc);
        if (fault != DCDC_UPG_FAULT_NONE)
        {
            s_active = 0u;
        }
    }

    resp[4] = fault;
    return 5u;
}

void DcdcUpgradeInit(void)
{
    upg_reset();
    s_reset_pending = 0u;
    s_reset_tick = 0u;
}

uint16_t DcdcUpgradeHandle(const uint8_t *data, uint16_t len, uint8_t *resp)
{
    uint8_t type;
    uint16_t data_len;
    uint16_t index;

    if ((data == 0) || (resp == 0) || (len == 0u))
    {
        if (resp != 0)
        {
            upg_put_be32(resp, 0u);
            resp[4] = DCDC_UPG_FAULT_FRAME_LEN;
            return 5u;
        }
        return 0u;
    }

    type = data[0];
    switch (type)
    {
        case UPG_FRAME_REQUEST:
            return upg_handle_request(data, len, resp);

        case UPG_FRAME_PACKET_INFO:
            /* 无应答：标记新数据包开始，同时上报的 CRC 在 0x04 帧中复核 */
            if (len != 9u)
            {
                s_latched_fault = DCDC_UPG_FAULT_FRAME_LEN;
                return 0u;
            }
            if (s_active != 0u)
            {
                s_pkt_len = 0u;
            }
            return 0u;

        case UPG_FRAME_DATA:
            if (len < 2u)
            {
                s_latched_fault = DCDC_UPG_FAULT_FRAME_LEN;
                return 0u;
            }
            if (s_active == 0u)
            {
                return 0u;
            }
            data_len = (uint16_t)(len - 2u);
            if (((uint32_t)s_pkt_len + (uint32_t)data_len) > DCDC_UPGRADE_PACKET_MAX)
            {
                s_latched_fault = DCDC_UPG_FAULT_PACKET_LEN;
                return 0u;
            }
            for (index = 0u; index < data_len; index++)
            {
                s_pkt_buf[s_pkt_len++] = data[2u + index];
            }
            return 0u;

        case UPG_FRAME_PACKET_CHECK:
            return upg_handle_packet_check(data, len, resp);

        case UPG_FRAME_FINISH:
            return upg_handle_finish(data, len, resp);

        default:
            break;
    }

    upg_put_be32(resp, 0u);
    resp[4] = DCDC_UPG_FAULT_FRAME_LEN;
    return 5u;
}

void DcdcUpgradePoll(void)
{
    if (s_reset_pending == 0u)
    {
        return;
    }
    if ((TimerSystemTime() - s_reset_tick) >= UPG_REBOOT_DELAY_MS)
    {
        NVIC_SystemReset();
    }
}
