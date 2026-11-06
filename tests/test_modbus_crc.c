#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "../SWAPP/ModbusCRC.h"
static uint8_t s_rx_frame[260], sent[260];
static uint16_t sent_len;
static unsigned s_valid;
static void BspUart0Write(const uint8_t *buf, uint16_t len)
{
    memcpy(sent, buf, len);
    sent_len = len;
}
#include "modbus_under_test.h"
int main(void)
{
    /* CRC numerical value 0xCDC5; wire bytes C5 CD. */
    const uint8_t request[] = {1,3,0,0,0,10,0xc5,0xcd};
    uint8_t frame[8] = {1,3,0,0,0,10};
    /* Preserve the legacy CRC contract used for stored parameter records. */
    assert(CRC16_Modbus(frame,6)==0xc5cd);
    modbus_send(frame,6);
    assert(sent_len==8 && memcmp(sent,request,8)==0);
    memcpy(s_rx_frame,request,8);
    modbus_process_frame(8); assert(s_valid==1);
    s_rx_frame[6]=0xcd; s_rx_frame[7]=0xc5;
    modbus_process_frame(8); assert(s_valid==1);
    memcpy(s_rx_frame,request,8); s_rx_frame[3]^=1;
    modbus_process_frame(8); assert(s_valid==1);
    modbus_process_frame(3); assert(s_valid==1);
    puts("PASS: CRC wire order, RX valid/swapped/corrupt/short frames, legacy CRC preserved");
    return 0;
}
