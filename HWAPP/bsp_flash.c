#include "bsp_flash.h"
#include "hc32l07x_flash_layout.h"

#include "ddl.h"
#include "flash.h"
#include "wdt.h"

#include <stddef.h>

static uint8_t s_flash_initialized;
volatile bsp_flash_diag_t g_boot_flash_diag;

static en_result_t flash_trace(uint32_t operation, en_result_t result)
{
    g_boot_flash_diag.operation = operation;
    g_boot_flash_diag.ddl_result = (uint32_t)result;
    return result;
}

static uint8_t flash_ready(void)
{
    if (s_flash_initialized != 0u) return FLASH_OK;
    if (flash_trace(1u, Flash_Init(1u, TRUE)) != Ok) return FLASH_ERROR_STATUS;
    s_flash_initialized = 1u;
    return FLASH_OK;
}

static uint8_t flash_program_words(uint32_t address, const uint32_t *data,
                                   uint32_t word_count)
{
    uint32_t bytes = word_count * sizeof(uint32_t);
    uint32_t index;

    if ((data == NULL) || (word_count == 0u) || ((address & 3u) != 0u) ||
        (HC32_FlashRangeIsWritable(address, bytes) == 0))
    {
        return FLASH_ERROR_ADDR;
    }
    g_boot_flash_diag.address = address;
    if (flash_ready() != FLASH_OK)
    {
        return FLASH_ERROR_STATUS;
    }

    /* HC32L07x DDL 无操作模式接口，Flash_WriteWord 内部自行解锁/加锁 */
    for (index = 0u; index < word_count; index++)
    {
        Wdt_Feed();
        g_boot_flash_diag.address = address + (index * sizeof(uint32_t));
        if (flash_trace(6u, Flash_WriteWord(HC32_FLASH_ADDR_TO_OFFSET(address + (index * sizeof(uint32_t))),
                                            data[index])) != Ok)
        {
            return FLASH_ERROR_STATUS;
        }
    }
    return FLASH_OK;
}

static uint8_t flash_erase_sectors(uint32_t address, uint32_t byte_count)
{
    /* HC32L07x 硬件擦除单位为 512B 扇区，起始地址向下对齐到扇区边界 */
    uint32_t sector_address = address & ~(HC32_FLASH_SECTOR_SIZE - 1u);
    uint32_t end_address = address + byte_count;

    g_boot_flash_diag.address = address;
    if (flash_ready() != FLASH_OK)
    {
        return FLASH_ERROR_STATUS;
    }
    while (sector_address < end_address)
    {
        Wdt_Feed();
        g_boot_flash_diag.address = sector_address;
        /* Flash_SectorErase 内部自行解锁/加锁，入参为绝对地址（基址为 0，偏移与之等价） */
        if (flash_trace(4u, Flash_SectorErase(HC32_FLASH_ADDR_TO_OFFSET(sector_address))) != Ok)
        {
            return FLASH_ERROR_STATUS;
        }
        sector_address += HC32_FLASH_SECTOR_SIZE;
    }
    return FLASH_OK;
}

uint32_t BspFlashReadWord(uint32_t address)
{
    if ((address < HC32_FLASH_BASE_ADDR) ||
        (address > (HC32_FLASH_END_ADDR - sizeof(uint32_t))) ||
        ((address & 3u) != 0u))
    {
        return 0xFFFFFFFFu;
    }
    return *(volatile const uint32_t *)address;
}

uint8_t BspFlashWrite(uint32_t address, const uint32_t *data, uint32_t word_count)
{
    uint32_t bytes = word_count * sizeof(uint32_t);
    if ((data == NULL) || (word_count == 0u) || ((address & 3u) != 0u) ||
        (HC32_FlashRangeIsWritable(address, bytes) == 0))
    {
        return FLASH_ERROR_ADDR;
    }
    if (flash_erase_sectors(address, bytes) != FLASH_OK) return FLASH_ERROR_STATUS;
    return flash_program_words(address, data, word_count);
}

uint8_t BspFlashEraseSector(uint32_t address, uint32_t word_count)
{
    uint32_t bytes = word_count * sizeof(uint32_t);
    if ((word_count == 0u) || (HC32_FlashRangeIsWritable(address, bytes) == 0)) return FLASH_ERROR_ADDR;
    return flash_erase_sectors(address, bytes);
}

uint8_t BspFlashWriteNoErase(uint32_t address, const uint32_t *data,
                             uint32_t word_count)
{
    return flash_program_words(address, data, word_count);
}

void BspFlashRead(uint32_t address, uint32_t *data, uint32_t word_count)
{
    uint32_t index;
    if (data == NULL) return;
    for (index = 0u; index < word_count; index++)
    {
        data[index] = BspFlashReadWord(address + (index * sizeof(uint32_t)));
    }
}
