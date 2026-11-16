#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dcdc_param.h"
#include "ModbusCRC.h"

#define FLASH_USER_DATA_ADDR 0u
#define FLASH_OK 0u
static uint32_t flash_record[3];
static void BspFlashRead(uint32_t addr, uint32_t *data, uint32_t count)
{ (void)addr; memcpy(data, flash_record, count * sizeof(uint32_t)); }
static uint8_t BspFlashWrite(uint32_t addr, const uint32_t *data, uint32_t count)
{ (void)addr; memcpy(flash_record, data, count * sizeof(uint32_t)); return FLASH_OK; }
#include "param_under_test.h"
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static void check_load(uint16_t vo, uint16_t vin, uint16_t expected_vo, uint16_t expected_vin)
{
    flash_record[0] = 0x44434443u;
    flash_record[1] = (uint32_t)vo | ((uint32_t)vin << 16);
    flash_record[2] = CRC16_Modbus((uint8_t *)flash_record, 8u);
    DcdcParamInit();
    CHECK(DcdcParamGet()->vo_x10 == expected_vo);
    CHECK(DcdcParamGet()->vin_x10 == expected_vin);
}
int main(void)
{
    check_load(539u, 299u, 800u, 500u);
    check_load(540u, 300u, 540u, 300u);
    check_load(0u, 450u, 800u, 450u);
    check_load(750u, 0u, 750u, 500u);
    check_load(850u, 850u, 850u, 850u);
    flash_record[2] ^= 1u;
    DcdcParamInit();
    CHECK(DcdcParamGet()->vo_x10 == 800u && DcdcParamGet()->vin_x10 == 500u);
    puts("PASS: parameter load thresholds, independent fallback, boundaries and invalid CRC");
    return 0;
}
