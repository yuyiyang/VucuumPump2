#ifndef _DRIVER_GZP6858A_H
#define _DRIVER_GZP6858A_H

#include <stdint.h>
#include "adc.h"

uint8_t GZP6858A_Init(void);             // 初始化传感器（含ADC自校准），返回0成功
float GZP6858A_ReadVoltage(void);        // 读取传感器电压值(V)
float GZP6858A_ReadPressure(void);       // 读取换算后的压力(kPa)
float GZP6858A_ReadPressureAvg(uint8_t samples); // 多次采样求平均压力
uint8_t GZP6858A_SelfTest(void);         // 运行自检，返回状态码

#endif /* _DRIVER_GZP6858A_H */

