#ifndef HC32L07X_FLASH_LAYOUT_H
#define HC32L07X_FLASH_LAYOUT_H

#include <stdint.h>

/* HC32L07x 内存映射：Flash 只映射在 0x00000000 起（无 STM32 的 0x08000000 别名），
 * 访问不存在的地址会触发 HardFault */
#define HC32_FLASH_BASE_ADDR       (0x00000000u)
#define HC32_FLASH_END_ADDR        (0x00010000u) /* 沿用 64KB 分区布局（HC32L072 实为 128KB，上半区暂不使用） */
#define HC32_FLASH_PAGE_SIZE       (0x00000400u)
#define HC32_FLASH_SECTOR_SIZE     (0x00000200u) /* 擦除扇区大小：512B（128扇区 x 512B = 64KB） */
#define HC32_FLASH_BOOT_ADDR       (HC32_FLASH_BASE_ADDR)
#define HC32_FLASH_BOOT_SIZE       (0x00002000u)
#define HC32_FLASH_MARK_ADDR       (0x00002000u)
#define HC32_FLASH_PARAM_ADDR      (0x00002400u)
#define HC32_FLASH_APP1_ADDR       (0x00002800u)
#define HC32_FLASH_APP2_ADDR       (0x00009400u)
#define HC32_FLASH_APP_SIZE        (0x00006C00u)
#define HC32_FLASH_ADDR_TO_OFFSET(addr) ((uint32_t)(addr) - HC32_FLASH_BASE_ADDR)

/* 片内 SRAM：16KB（HC32L072/HC32L073），0x20000000 ~ 0x20003FFF */
#define HC32_RAM_BASE_ADDR         (0x20000000u)
#define HC32_RAM_END_ADDR          (0x20004000u)

static inline int HC32_FlashRangeIsWritable(uint32_t address, uint32_t length)
{
    if ((length == 0u) || (address < HC32_FLASH_MARK_ADDR) ||
        (address >= HC32_FLASH_END_ADDR))
    {
        return 0;
    }
    return (length <= (HC32_FLASH_END_ADDR - address)) ? 1 : 0;
}

#endif
