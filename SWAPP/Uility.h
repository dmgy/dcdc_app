/* Copyright (C) 2025 *****************************************************************************
									氢航科技-杭州质子动力有限公司
===================================================================================================
项目名称：FCCU标准电堆控制程序
项目简介:

======================================== 文   件   信   息 =========================================
文件名称：Uility.h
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
#ifndef _SWAPP_UILITY_H_
#define _SWAPP_UILITY_H_

#include <stdint.h>

// #define MAX_H2_BOTTLE_NUM        4

typedef struct
{
    uint32_t time;
    uint32_t lastTime;
} UserTimer_t;

extern uint32_t CalcDeltTime(uint32_t ulLastTime,uint32_t ulNowTime);
extern void UserTimeStart(UserTimer_t *time);
extern void UserTimeClear(UserTimer_t *time);
// extern void UserTimeUpdate(UserTimer_t *time);
extern uint8_t UserTimeOver(UserTimer_t *time, uint32_t time_max);

#endif
