/* Copyright (C) 2025 *****************************************************************************
                                    氢航科技-杭州质子动力有限公司
===================================================================================================
项目名称：FCCU标准电堆控制程序
项目简介:

======================================== 文   件   信   息 =========================================
文件名称：bsp_flash.h
文件说明：

作    者：
编写时间：2025.6.26
======================================== 修   改   历   史 =========================================
修 改 人：
修改日期：
修改说明：

修 改 人：
修改日期：
修改说明：
======================================== 其   他   说   明 =========================================

****************************************************************************************************/
#ifndef _HWAPP_BSP_FLASH_H_
#define _HWAPP_BSP_FLASH_H_

#include <stdint.h>
#include "hc32l07x_flash_layout.h"

/* 分区地址（布局定义见 hc32l07x_flash_layout.h） */
#define FLASH_BOOT_ADDR      HC32_FLASH_BOOT_ADDR
#define FLASH_APP1_ADDR      HC32_FLASH_APP1_ADDR
#define FLASH_IAP_MARK_ADDR  HC32_FLASH_MARK_ADDR
#define FLASH_APP2_ADDR      HC32_FLASH_APP2_ADDR
#define FLASH_USER_DATA_ADDR HC32_FLASH_PARAM_ADDR

#define FLASH_APP_SIZE HC32_FLASH_APP_SIZE

typedef enum
{
    FLASH_OK,
    FLASH_ERROR_ADDR,
    FLASH_ERROR_STATUS,
    FLASH_ERROR_TOHER = 0XFF,
} FLASH_ERROR_E;

/* 基于 HC32L07x DDL(Flash_*) 封装的板级 Flash 接口，地址为芯片绝对地址 */
uint32_t BspFlashReadWord(uint32_t address);                                            /* 读出字 */
uint8_t  BspFlashWrite(uint32_t address, const uint32_t *data, uint32_t word_count);    /* 擦除覆盖扇区后写入 */
void     BspFlashRead(uint32_t address, uint32_t *data, uint32_t word_count);           /* 读出指定长度的数据(字) */

uint8_t  BspFlashEraseSector(uint32_t address, uint32_t word_count);                    /* 擦除范围覆盖的全部512B扇区，返回真实结果 */

typedef struct {
    uint32_t operation; /* 1=init, 4=erase, 6=write（HC32L07x DDL 无操作模式，2/3/5 不再使用） */
    uint32_t address;
    uint32_t ddl_result;
} bsp_flash_diag_t;
extern volatile bsp_flash_diag_t g_boot_flash_diag;
uint8_t  BspFlashWriteNoErase(uint32_t address, const uint32_t *data, uint32_t word_count); /* 仅编程，不擦除 */

#endif
