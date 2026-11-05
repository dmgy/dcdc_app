/* Copyright (C) 2025 *****************************************************************************
									氢航科技-杭州质子动力有限公司
===================================================================================================
项目名称：FCCU标准电堆控制程序
项目简介:

======================================== 文   件   信   息 =========================================
文件名称：Uility.c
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
#include "../SWAPP/Uility.h"
#include "../HWAPP/bsp_systemtick.h"

uint32_t CalcDeltTime(uint32_t ulLastTime,uint32_t ulNowTime)
{
	uint32_t ulIntervalTime;
	
	if(ulNowTime < ulLastTime)
	{
		ulIntervalTime = (0xFFFFFFFF - ulLastTime + ulNowTime);
	}
	else
	{
		ulIntervalTime = ulNowTime - ulLastTime;
	}
	return ulIntervalTime;
}


void UserTimeStart(UserTimer_t *time)
{
    // taskENTER_CRITICAL();
    time->time = 0;
    time->lastTime = TimerSystemTime();
    // taskEXIT_CRITICAL();
}

void UserTimeClear(UserTimer_t *time)
{
    // taskENTER_CRITICAL();
    time->time = 0;
    // taskEXIT_CRITICAL();
}

static void UserTimeUpdate(UserTimer_t *time)
{
    uint32_t temp;
    // taskENTER_CRITICAL();
    temp = TimerSystemTime();
    time->time += CalcDeltTime(time->lastTime, temp);
    time->lastTime = temp;
    // taskEXIT_CRITICAL();
}

uint8_t UserTimeOver(UserTimer_t *time, uint32_t time_max)
{
    uint8_t res = 0;
    // taskENTER_CRITICAL();
    if (time_max)
    {
        UserTimeUpdate(time);
        if (time->time > time_max)
        {
            time->time = 0;
            res = 1;
        }
    }
    // taskEXIT_CRITICAL();
    return res;
}

