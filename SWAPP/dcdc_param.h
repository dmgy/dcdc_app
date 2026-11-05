#ifndef _SWAPP_DCDC_PARAM_H_
#define _SWAPP_DCDC_PARAM_H_

#include <stdint.h>

/* 上电默认配置：输出电压 52.0V，输入跟随电压 27.0V */
#define DCDC_PARAM_DEFAULT_VO_X10   (520u)
#define DCDC_PARAM_DEFAULT_VIN_X10  (270u)

/* 允许设置范围：0.0V ~ 60.0V */
#define DCDC_PARAM_MIN_X10          (0u)
#define DCDC_PARAM_MAX_X10          (600u)

typedef struct
{
    uint16_t vo_x10;    /* 输出电压设定值 * 10，单位 0.1V */
    uint16_t vin_x10;   /* 输入跟随电压设定值 * 10，单位 0.1V */
} dcdc_param_t;

typedef enum
{
    DCDC_PARAM_OK = 0u,
    DCDC_PARAM_ERR_RANGE = 1u,
    DCDC_PARAM_ERR_STORAGE = 2u,
} dcdc_param_result_t;

/****************************************************************************************************
函数名称：DcdcParamInit
函数说明：从 Flash 配置区读取参数，无效时使用默认值
输入参数：
返 回 值：
其    他：
****************************************************************************************************/
void DcdcParamInit(void);

/****************************************************************************************************
函数名称：DcdcParamGet
函数说明：获取当前参数
输入参数：
返 回 值：参数指针
其    他：
****************************************************************************************************/
const dcdc_param_t *DcdcParamGet(void);

/****************************************************************************************************
函数名称：DcdcParamSet
函数说明：校验并保存参数到 Flash 配置区
输入参数：vo_x10--输出电压设定值*10  vin_x10--输入跟随电压设定值*10
返 回 值：0--成功  1--参数越界  2--Flash 存储失败
其    他：保存成功后当前参数同步更新
****************************************************************************************************/
dcdc_param_result_t DcdcParamSet(uint16_t vo_x10, uint16_t vin_x10);

#endif
