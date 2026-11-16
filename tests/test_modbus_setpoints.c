#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
uint32_t TimerSystemTime(void);
#include "modbus_under_test.h"
static dcdc_param_t saved = {520,270};
static uint16_t vo=520, vin=270;
static int writes, fail_save;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
const dcdc_param_t *DcdcParamGet(void) { return &saved; }
dcdc_param_result_t DcdcParamSet(uint16_t a,uint16_t b) { writes++; if(fail_save) return DCDC_PARAM_ERR_STORAGE; saved.vo_x10=a; saved.vin_x10=b; return DCDC_PARAM_OK; }
void BspDacSetOutput(uint16_t a,uint16_t b) { vo=a; vin=b; }
void BspUart0Write(const uint8_t *p,uint16_t n) { (void)p; (void)n; }
uint16_t BspUart0Read(uint8_t *p,uint16_t n) { (void)p; (void)n; return 0; }
uint32_t TimerSystemTime(void) { return 0; }
void DcdcUpgradeInit(void) {}
uint16_t DcdcUpgradeHandle(const uint8_t *p,uint16_t n,uint8_t *r) { (void)p; (void)n; (void)r; return 0; }
static void single(uint16_t reg,uint16_t value) { put_be16(s_rx_frame+2,reg); put_be16(s_rx_frame+4,value); modbus_handle_write_single(0xDC,1,8); }
static void pair(uint16_t reg,uint16_t a,uint16_t b) { put_be16(s_rx_frame+2,reg); put_be16(s_rx_frame+4,2); s_rx_frame[6]=4; put_be16(s_rx_frame+7,a); put_be16(s_rx_frame+9,b); modbus_handle_write_multiple(0xDC,1,13); }
int main(void) {
 uint16_t value;
 ModbusInit();
 single(0x10,530); CHECK(vo==530 && vin==270 && writes==0 && saved.vo_x10==520);
 single(0x11,280); CHECK(vo==530 && vin==280 && writes==0);
 CHECK(!modbus_reg_read(0x10,&value) && !modbus_reg_read(0x11,&value));
 single(0x20,540); CHECK(vo==540 && vin==280 && saved.vo_x10==540 && saved.vin_x10==270 && writes==1);
 single(0x21,290); CHECK(vo==540 && vin==290 && saved.vin_x10==290 && writes==2);
 pair(0x10,550,300); CHECK(vo==550 && vin==300 && writes==2);
 pair(0x20,560,310); CHECK(vo==560 && vin==310 && saved.vo_x10==560 && saved.vin_x10==310 && writes==3);
 single(0x10,DCDC_PARAM_MAX_X10 + 1u); CHECK(vo==560 && writes==3);
 pair(0x10,570,DCDC_PARAM_MAX_X10 + 1u); CHECK(vo==560 && vin==310 && writes==3);
 fail_save=1; single(0x20,580); CHECK(vo==560 && saved.vo_x10==560 && s_tx_frame[2]==4);
 fail_save=0; single(0x10,590); ModbusInit(); single(0x11,320); CHECK(vo==560 && vin==320 && saved.vin_x10==310);
 CHECK(modbus_reg_read(0x20,&value) && value==560);
 puts("PASS: volatile/persistent setpoints, isolation, pairs, range, storage failure and restart"); return 0;
}
