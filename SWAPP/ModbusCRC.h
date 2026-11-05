#ifndef _SWAPP_MODBUSCRC_H_
#define _SWAPP_MODBUSCRC_H_

#include <stdint.h>

extern uint16_t CRC16_Modbus(uint8_t *_pBuf, uint16_t _usLen);
extern uint32_t CheckCRC_32(uint32_t crc, void *data, uint32_t size);

#endif
