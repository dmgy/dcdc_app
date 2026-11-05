
#ifndef _USER_TYPE_H_
#define _USER_TYPE_H_

#include <stdint.h>
#include <stdio.h>
#include <string.h>

//#ifdef __cplusplus
//extern "C"
//{
//#endif

// 大小端 高低位互换
#define EndianSwap16bit(A) ((((uint16_t)(A) & 0xff00) >> 8) | (((uint16_t)(A) & 0x00ff) << 8))
#define EndianSwap32bit(A) ((((uint32_t)(A) & 0xff000000) >> 24) | (((uint32_t)(A) & 0x00ff0000) >> 8) | (((uint32_t)(A) & 0x0000ff00) << 8) | (((uint32_t)(A) & 0x000000ff) << 24))

#define U8_TO_U32(A, B, C, D) ((((uint32_t)(A) & 0x000000ff) << 24) | (((uint32_t)(B) & 0x000000ff) << 16) | (((uint32_t)(C) & 0x000000ff) << 8) | ((D) & 0x000000ff))
#define U8_TO_U16(A, B) ((((uint16_t)(A) & 0x00ff) << 8) | ((B) & 0x00ff))

#define MAXValue(A, B) ((A > B) ? A : B)

    typedef enum
    {
        ENDIAN_LITTLE,
        ENDIAN_BIG,
    } endian_type_e;

    uint16_t EndianSwap16bitIsNow(uint16_t data, endian_type_e endian);
    uint32_t EndianSwap32bitIsNow(uint32_t data, endian_type_e endian);
    uint16_t BuffToUint16(uint8_t *buff, endian_type_e endian);
    uint16_t Uint8ToUint16(uint8_t h, uint8_t l, endian_type_e endian);
    uint32_t BuffToUint32(uint8_t *buff, endian_type_e endian);
    uint32_t Uint8ToUint32(uint8_t hh, uint8_t h, uint8_t l, uint8_t ll, endian_type_e endian);
    void Uint16ToBuff(uint16_t data, uint8_t *buff, endian_type_e endian);
    void Uint32ToBuff(uint32_t data, uint8_t *buff, endian_type_e endian);

    uint8_t substring(char *src, char *dest, int start, int length);

    int16_t TempertureTransformed(float temp);
    float TempertureTransformedReal(int16_t temp);

//#ifdef __cplusplus
//}
//#endif

#endif
