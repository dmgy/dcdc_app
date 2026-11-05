#ifndef _SWAPP_DCDC_UPGRADE_H_
#define _SWAPP_DCDC_UPGRADE_H_

#include <stdint.h>

/* 串口 Modbus 自定义功能码（FCCU 升级协议 3.2 节） */
#define DCDC_UPGRADE_FC             (0x15u)

/* 本机硬件类型：0xFF 表示不区分（与升级请求/文件头中的硬件类型比较） */
#define DCDC_UPGRADE_HW_TYPE        (0xFFu)

#define DCDC_UPGRADE_FILE_HDR_LEN   (16u)    /* 升级文件头长度 */
#define DCDC_UPGRADE_PACKET_MAX     (1024u)  /* 每包文件数据 1KB */

/* 故障码（与协议故障码表一致） */
#define DCDC_UPG_FAULT_NONE         (0u)
#define DCDC_UPG_FAULT_FRAME_LEN    (1u)     /* 帧长度错误 */
#define DCDC_UPG_FAULT_FRAME_CRC    (2u)     /* 帧 CRC 错误 */
#define DCDC_UPG_FAULT_VERSION      (3u)     /* 版本错误 */
#define DCDC_UPG_FAULT_FILE_SIZE    (4u)     /* 文件长度错误 */
#define DCDC_UPG_FAULT_FILE_CRC     (5u)     /* 文件/数据包 CRC32 错误 */
#define DCDC_UPG_FAULT_HW_TYPE      (6u)     /* 硬件类型错误 */
#define DCDC_UPG_FAULT_PACKET_LEN   (7u)     /* 数据包长度错误 */
#define DCDC_UPG_FAULT_FLASH_WRITE  (8u)     /* FLASH 写入错误 */
#define DCDC_UPG_FAULT_FLASH_VERIFY (9u)     /* FLASH 验证错误 */
#define DCDC_UPG_FAULT_FLASH_READ   (10u)    /* FLASH 读取错误 */
#define DCDC_UPG_FAULT_TIMEOUT      (11u)    /* 超时错误 */
#define DCDC_UPG_FAULT_PACKET_INDEX (12u)    /* 数据包序号错误 */

/****************************************************************************************************
函数名称：DcdcUpgradeInit
函数说明：升级状态机初始化
输入参数：
返 回 值：
其    他：由 ModbusInit 调用
****************************************************************************************************/
void DcdcUpgradeInit(void);

/****************************************************************************************************
函数名称：DcdcUpgradeHandle
函数说明：处理功能码 0x15 的一帧数据
输入参数：data--数据域（字节数之后的内容）  len--数据域长度  resp--应答数据缓冲(>=5)
返 回 值：需要应答时返回应答数据长度（5），无需应答返回 0
其    他：应答数据为 [数据包序号 4][结果 1]，由 modbus 层补地址/功能码/字节数/CRC
****************************************************************************************************/
uint16_t DcdcUpgradeHandle(const uint8_t *data, uint16_t len, uint8_t *resp);

/****************************************************************************************************
函数名称：DcdcUpgradePoll
函数说明：升级收尾轮询：升级完成后延时复位进入 bootloader
输入参数：
返 回 值：
其    他：需在主循环中周期调用
****************************************************************************************************/
void DcdcUpgradePoll(void);

#endif
