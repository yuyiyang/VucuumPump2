#include "adc.h"
#include "GZP6858A.h"

/* 传感器输出电压范围 (V) —— 数据手册0.2V~2.7V 对应 0~100kPa */
#define GZP6858A_V_MIN       0.2f
#define GZP6858A_V_MAX       2.7f

/* 压力对应范围 (kPa) */
#define GZP6858A_P_MIN       0.0f
#define GZP6858A_P_MAX       100.0f

/* ADC相关常量：转换超时、12位量化级、参考电压 */
#define GZP6858A_ADC_TIMEOUT 100U
#define GZP6858A_ADC_COUNTS  4095.0f
#define GZP6858A_ADC_VREF    3.3f

/* 内部状态标志 */
static uint8_t gzp6858a_initialized = 0;

/**********************************************************************
 * 函数名称： GZP6858A_Init
 * 功能描述： 传感器初始化，执行一次ADC自校准
 * 返 回 值： 0-成功，1-失败
 ***********************************************************************/
uint8_t GZP6858A_Init(void)
{
    HAL_StatusTypeDef status;

    // 防止重复初始化
    if (gzp6858a_initialized) {
        return 0;  // 已经初始化过了，直接返回成功
    }

    // 确保ADC处于停止状态，避免冲突
    HAL_ADC_Stop(&hadc1);

    // 执行ADC校准，提高转换精度
    status = HAL_ADCEx_Calibration_Start(&hadc1, ADC_SINGLE_ENDED);
    if (status != HAL_OK) {
        return 1;  // 校准失败
    }

    // 等待校准完成并稳定
    HAL_Delay(5);

    // 标记初始化完成
    gzp6858a_initialized = 1;

    return 0;  // 初始化成功
}

/**********************************************************************
 * 函数名称： GZP6858A_ReadVoltage
 * 功能描述： 单次读取传感器输出电压
 * 设计说明：
 *   - 依赖较长的 ADC 通道采样时间(当前配置 47.5 cycles) 来提高稳定性
 *   - 去掉了软件多次平均，降低延迟与CPU占用
 *   - 若后期需要进一步降噪，可在更高层做滑动平均/中值滤波
 * 返 回 值： 电压值(单位：V)，失败返回 -1
 ***********************************************************************/
float GZP6858A_ReadVoltage(void)
{
    HAL_StatusTypeDef ret;

    // 启动一次 ADC 转换
    HAL_ADC_Start(&hadc1);
    ret = HAL_ADC_PollForConversion(&hadc1, GZP6858A_ADC_TIMEOUT);
    if (ret != HAL_OK) {
        HAL_ADC_Stop(&hadc1);
        return -1.0f;
    }

    // 读取原始值并停止转换
    uint32_t raw = HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);

    // 转换为电压值： (raw / 4095) * Vref
    return (float)raw * GZP6858A_ADC_VREF / GZP6858A_ADC_COUNTS;
}

/**********************************************************************
 * 函数名称： GZP6858A_ReadPressure
 * 功能描述： 读取压力值，线性转换电压
 * 返 回 值： 压力值(单位：kPa)，失败返回 -1
 ***********************************************************************/
float GZP6858A_ReadPressure(void)
{
    // 第一步：读取传感器输出电压
    float voltage = GZP6858A_ReadVoltage();
    // 检查电压读取是否成功
    if (voltage < 0.0f) {
        // 电压读取失败，直接返回错误
        return -1.0f;
    }

    // 第二步：将电压线性映射到压力值
    // 公式：压力 = ((电压 - 0.2V) / (2.7V - 0.2V)) * (100kPa - 0kPa) + 0kPa
    // 化简后：压力 = ((电压 - 0.2) / 2.5) * 100
    return (voltage - GZP6858A_V_MIN) * (GZP6858A_P_MAX - GZP6858A_P_MIN)
           / (GZP6858A_V_MAX - GZP6858A_V_MIN) + GZP6858A_P_MIN;
}

/**********************************************************************
 * 函数名称： GZP6858A_ReadPressureAvg
 * 功能描述： 多次读取并求平均，简单滤波
 * 输入参数： samples - 采样次数(1-10)
 * 返 回 值： 平均压力值(kPa)，失败返回 -1
 ***********************************************************************/
float GZP6858A_ReadPressureAvg(uint8_t samples)
{
    // 第一步：参数有效性检查
    if (samples == 0 || samples > 10) {
        // 采样次数无效（必须在1-10之间），返回错误
        return -1.0f;
    }

    // 初始化累加变量
    float sum = 0.0f;        // 压力值累加和
    uint8_t count = 0;       // 有效采样次数计数

    // 第二步：进行多次采样并累加有效值
    for (uint8_t i = 0; i < samples; i++) {
        // 读取单次压力值
        float pressure = GZP6858A_ReadPressure();
        // 只累加有效的压力读数（过滤掉错误值）
        if (pressure >= 0.0f) {
            sum += pressure;     // 累加压力值
            count++;            // 有效采样计数+1
        }
        // 采样间隔延时，避免ADC过于频繁操作
        HAL_Delay(2);
    }

    // 第三步：检查是否有有效的采样数据
    if (count == 0) {
        // 所有采样都失败了，返回错误
        return -1.0f;
    }

    // 第四步：计算平均值并返回
    // 平均值 = 累加和 / 有效采样次数
    return sum / (float)count;
}

/**********************************************************************
 * 函数名称： GZP6858A_SelfTest
 * 功能描述： 快速自检(电压和ADC状态)
 * 返 回 值： 0 正常；1 电压异常；2 ADC异常
 ***********************************************************************/
uint8_t GZP6858A_SelfTest(void)
{
    // 第一步：启动ADC进行测试转换
    HAL_ADC_Start(&hadc1);
    // 等待ADC转换完成，检查硬件是否正常工作
    if (HAL_ADC_PollForConversion(&hadc1, GZP6858A_ADC_TIMEOUT) != HAL_OK) {
        // ADC转换超时或失败，说明ADC硬件可能有问题
        HAL_ADC_Stop(&hadc1);
        return 2U;  // 返回ADC异常状态码
    }

    // 第二步：获取ADC原始读数
    uint32_t raw = HAL_ADC_GetValue(&hadc1);
    // 停止ADC转换
    HAL_ADC_Stop(&hadc1);

    // 第三步：将ADC值转换为电压值进行合理性检查
    float voltage = (float)raw * GZP6858A_ADC_VREF / GZP6858A_ADC_COUNTS;

    // 检查电压是否在合理范围内（0.1V ~ 3.0V）
    // 这个范围比传感器正常工作范围更宽，用于检测接线问题
    if (voltage < 0.1f || voltage > 3.0f) {
        // 电压超出合理范围，可能的原因为：
        // 1. 传感器未连接或连接松动
        // 2. 电源电压异常
        // 3. ADC参考电压问题
        return 1U;  // 返回电压异常状态码
    }

    // 所有检查都通过，返回正常状态
    return 0U;
}