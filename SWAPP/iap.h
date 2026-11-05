#ifndef __IAP_H__
#define __IAP_H__

#include <stdint.h>
#include "../HWAPP/bsp_flash.h"

/* 升级标记（位于 FLASH_IAP_MARK_ADDR，1KB 区域内 word0） */
#define IAP_MARK_APP_running  0xaa112233u /* 应用运行标记 */
#define IAP_MARK_APP_upgrade  0xbb445566u /* 应用升级标记（从APP备份区升级到APP区） */
#define IAP_MARK_BOOT_upgrade 0xcc778899u /* bootloader升级标记（本项目暂不实现） */

/* 标记区布局（word）：
 * word0: mark
 * word1: app_len_bytes
 * word2: app_crc32（对APP备份区的有效数据计算，初始crc=0xFFFFFFFF，结果与CheckCRC_32一致；若为0则跳过校验）
 * word3: reserved（可写版本/计数）
 */
typedef struct {
    uint32_t mark;
    uint32_t app_len_bytes;
    uint32_t app_crc32;
    uint32_t reserved;
} iap_mark_t;

typedef void (*iapfun)(void);

/* Watch g_iap_diag after attaching without downloading/resetting the target.
 * stage: 1=metadata, 2=source CRC, 3=erase, 4=copy, 5=destination CRC,
 *        6=running-mark commit, 7=complete. No Flash writes for diagnostics. */
typedef struct {
    uint32_t stage;
    uint32_t result;
    uint32_t attempts;
    uint32_t address;
    uint32_t length;
    uint32_t expected_crc;
    uint32_t actual_crc;
    uint32_t hclk_hz;
    uint32_t reset_flags;
    uint32_t first_failure_stage;
    uint32_t first_failure_result;
    uint32_t first_failure_address;
    uint32_t first_failure_crc;
    uint32_t first_flash_operation;
    uint32_t first_ddl_result;
} iap_diag_t;
extern volatile iap_diag_t g_iap_diag;

uint32_t get_iap_mark(void);
void set_iap_mark(uint32_t mark);

/* 读取完整标记区 */
void iap_get_mark(iap_mark_t* out);
/* 写入完整标记区（会擦除其所在扇区） */
uint8_t iap_set_mark(const iap_mark_t* in);

/* Boot侧：如检测到 APP_upgrade，则从 APP2 备份区拷贝到 APP1 区并设置 running 标记 */
uint8_t iap_try_upgrade_app(void);

/* 跳转到应用程序段；校验失败返回 FLASH_ERROR_ADDR，成功则不返回 */
uint8_t iap_load_app(uint32_t appxaddr);

#endif
