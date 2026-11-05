#include <assert.h>
#include <stdio.h>
#include "../SWAPP/iap.h"

static iap_mark_t mark;
static uint8_t mark_result;
static unsigned copies;
static uint8_t erase_result;
volatile bsp_flash_diag_t g_boot_flash_diag;
static void Wdt_Feed(void) {}
static uint32_t CheckCRC_32(uint32_t crc, void *data, uint32_t size)
{ (void)data; (void)size; return crc; }
uint32_t BspFlashReadWord(uint32_t address)
{ (void)address; return mark.mark; }
void BspFlashRead(uint32_t address, uint32_t *data, uint32_t count)
{ (void)address; assert(count == 4u); data[0] = mark.mark;
  data[1] = mark.app_len_bytes; data[2] = mark.app_crc32; data[3] = mark.reserved; }
uint8_t BspFlashWrite(uint32_t address, const uint32_t *data, uint32_t count)
{ (void)address; (void)count; if (mark_result == FLASH_OK) mark.mark = data[0];
  return mark_result; }
uint8_t BspFlashEraseSector(uint32_t address, uint32_t count)
{ (void)address; (void)count; return erase_result; }
uint8_t BspFlashWriteNoErase(uint32_t address, const uint32_t *data, uint32_t count)
{ (void)address; (void)data; (void)count; copies++; return FLASH_OK; }
#include "iap_under_test.h"

int main(void)
{
    mark.mark = IAP_MARK_APP_upgrade;
    mark.app_len_bytes = 256u;
    mark.app_crc32 = 0u;
    mark_result = FLASH_ERROR_STATUS;
    assert(iap_try_upgrade_app() == FLASH_ERROR_STATUS);
    assert(mark.mark == IAP_MARK_APP_upgrade);
    assert(copies == 1u);
    assert(g_iap_diag.stage == 6u && g_iap_diag.result == FLASH_ERROR_STATUS);
    erase_result = FLASH_ERROR_STATUS;
    assert(iap_try_upgrade_app() == FLASH_ERROR_STATUS);
    assert(copies == 1u);
    assert(g_iap_diag.stage == 3u);
    assert(g_iap_diag.first_failure_stage == 6u);
    assert(g_iap_diag.first_failure_address == FLASH_IAP_MARK_ADDR);
    erase_result = FLASH_OK;
    mark_result = FLASH_OK;
    assert(iap_try_upgrade_app() == FLASH_OK);
    assert(mark.mark == IAP_MARK_APP_running);
    assert(g_iap_diag.stage == 7u && g_iap_diag.result == FLASH_OK);
    puts("PASS: failed running-mark write is propagated; successful upgrade commits mark");
    return 0;
}
