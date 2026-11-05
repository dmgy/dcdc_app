
#include "UserType.h"

/*
大端是 高字节 存放在内存的 低地址
小端是 高字节 存放在内存的 高地址   stm32 默认小端
例子：
数组： uint8_t buff[4];
数据： uint32_t val = 0xaabbccdd;
小端模式：buff[0]=0xdd, buff[1]=0xcc, buff[2]=0xbb, buff[3]=0xaa
大端模式：buff[0]=0xaa, buff[1]=0xbb, buff[2]=0xcc, buff[3]=0xdd
*/
// 默认小端
inline uint16_t EndianSwap16bitIsNow(uint16_t data, endian_type_e endian)
{
    uint16_t temp;
    if (endian == ENDIAN_LITTLE)
    {
        temp = EndianSwap16bit(data);
    }
    else
    {
        temp = data;
    }
    return temp;
}
// 默认小端
inline uint32_t EndianSwap32bitIsNow(uint32_t data, endian_type_e endian)
{
    uint32_t temp;
    if (endian == ENDIAN_LITTLE)
    {
        temp = EndianSwap32bit(data);
    }
    else
    {
        temp = data;
    }
    return temp;
}

inline uint16_t BuffToUint16(uint8_t *buff, endian_type_e endian)
{
    uint16_t temp;
    if (endian == ENDIAN_BIG)
    {
        temp = U8_TO_U16(buff[0], buff[1]);
    }
    else
    {
        temp = U8_TO_U16(buff[1], buff[0]);
    }

    return temp;
}

inline uint16_t Uint8ToUint16(uint8_t h, uint8_t l, endian_type_e endian)
{
    uint16_t temp;
    temp = U8_TO_U16(h, l);

    return EndianSwap16bitIsNow(temp, endian);
}

inline uint32_t BuffToUint32(uint8_t *buff, endian_type_e endian)
{
    uint32_t temp;
    if (endian == ENDIAN_BIG)
    {
        temp = U8_TO_U32(buff[0], buff[1], buff[2], buff[3]);
    }
    else
    {
        temp = U8_TO_U32(buff[3], buff[2], buff[1], buff[0]);
    }

    return temp;
}

inline uint32_t Uint8ToUint32(uint8_t hh, uint8_t h, uint8_t l, uint8_t ll, endian_type_e endian)
{
    uint32_t temp;
    temp = U8_TO_U32(hh, h, l, ll);

    return EndianSwap32bitIsNow(temp, endian);
}

inline void Uint16ToBuff(uint16_t data, uint8_t *buff, endian_type_e endian)
{
    if (endian == ENDIAN_BIG)
    {
        buff[0] = data >> 8;
        buff[1] = data;
    }
    else
    {
        buff[0] = data;
        buff[1] = data >> 8;
    }
}

inline void Uint32ToBuff(uint32_t data, uint8_t *buff, endian_type_e endian)
{
    if (endian == ENDIAN_BIG)
    {
        buff[0] = data >> 24;
        buff[1] = data >> 16;
        buff[2] = data >> 8;
        buff[3] = data;
    }
    else
    {
        buff[0] = data;
        buff[1] = data >> 8;
        buff[2] = data >> 16;
        buff[3] = data >> 24;
    }
}

int16_t TempertureTransformed(float temp)
{
	int16_t tempInt = (int16_t)((temp + 40) * 10);
    if(temp < -40)
    {
        tempInt = 0;
    }
	return tempInt;
}

float TempertureTransformedReal(int16_t temp)
{
	float tempFloat = (float)(temp)/10 - 40;
	return tempFloat;
}

uint8_t substring(char *src, char *dest, int start, int length)
{
    if (start < 0 || length <= 0 || start + length > strlen(src))
    {
        return 1;
    }
    // 使用strncpy函数复制子字符串到目标字符串
    strncpy(dest, src + start, length);
    // 在目标字符串的末尾添加空字符
    dest[length] = '\0';
    return 0;
}
