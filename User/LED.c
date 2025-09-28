/*
 * Cleaned User/LED.c
 * 中文注释版：
 *  - 绿色 LED 使用 TIM3 CH3，通过 PWM + DMA 输出位于 CCR 的波形数组实现呼吸/闪烁效果。
 *  - 黄色 (PA7) 与 红色 (PA6) 通过 GPIO 控制，电路为低电平点亮（active-low），因此写 RESET 点亮、SET 熄灭。
 *  - DMA 缓冲使用 uint32_t 数组以匹配 HAL DMA / CCR 传输宽度；在使用前必须初始化数据。
 */

#include "LED.h"
#include "main.h"
#include "tim.h"
#include "gpio.h"
#include <stdint.h>
#include <string.h>

/* TIM 句柄由 CubeMX 生成并命名为 htim3（在 main.c 中定义） */
extern TIM_HandleTypeDef htim3;

/* 绿色 LED 使用 TIM3 的 CH3 通道 */
#define GREEN_TIM_HANDLE htim3
#define GREEN_TIM_CHANNEL TIM_CHANNEL_3

/* 黄/红 LED 的 GPIO（电路为低电平点亮） */
#define YELLOW_LED_Pin         GPIO_PIN_7
#define YELLOW_LED_GPIO_Port   GPIOA
#define RED_LED_Pin            GPIO_PIN_6
#define RED_LED_GPIO_Port      GPIOA

/* 波形数组大小：仅保留呼吸波形 */
#define BREATH_SIZE 160

/* DMA 波形缓冲（单位为 CCR 值百分比范围 0..100） */
static uint32_t breath_data[BREATH_SIZE];

/* LED 状态枚举 */
typedef enum {
    LED_STATE_OFF = 0,
    LED_STATE_ON,
    LED_STATE_BREATH
} LED_State_t;

/* 各灯当前状态（volatile 因为状态可能在中断/回调中被访问） */
static volatile LED_State_t GREEN_LED_Status = LED_STATE_OFF;
static volatile LED_State_t YELLOW_LED_Status = LED_STATE_OFF;
static volatile LED_State_t RED_LED_Status = LED_STATE_OFF;

/* 便捷宏：获取定时器自动重装载寄存器（ARR）数值 */
#define GREEN_TIM_ARR() (__HAL_TIM_GET_AUTORELOAD(&GREEN_TIM_HANDLE))

/*
 * 填充呼吸波形数组：生成对称的三角形 / 线性渐变 0..100..0
 * 说明：breath_data 的元素表示占空比的百分比（0..100）。
 */
static void fill_breath_array(void)
{
    const uint32_t arr = GREEN_TIM_ARR();

    if (BREATH_SIZE < 2U || arr == 0U) {
        memset(breath_data, 0, sizeof(breath_data));
        return;
    }

    const int half = BREATH_SIZE / 2;
    const int denom = (half > 1) ? (half - 1) : 1;

    for (int i = 0; i < half; ++i) {
        const uint32_t percent = (uint32_t)((100U * i) / denom);
        const uint32_t ccr = (arr * percent) / 100U;

        breath_data[i] = ccr;
        breath_data[BREATH_SIZE - i - 1] = ccr;
    }
}

/*
 * 函数：LED_Init
 * 功能：LED 模块初始化
 * 步骤：
 *  1) 初始化 DMA 波形缓冲，避免未初始化数据被 DMA 读取。
 *  2) 启动 TIM PWM，并使用 DMA 启动呼吸波形（默认行为）。
 *  3) 将黄/红灯设置为熄灭（写 SET，因为硬件为低电平点亮）。
 */
void LED_Init(void)
{
    /* 清零并填充波形数据 */
    memset(breath_data, 0, sizeof(breath_data));

    fill_breath_array();

    /* 默认进入呼吸状态：停止任何可能残留的 DMA，然后启动新的 DMA 传输 */
    GREEN_LED_Status = LED_STATE_BREATH;
    HAL_TIM_PWM_Stop_DMA(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL);
    HAL_TIM_PWM_Stop(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL);
    HAL_TIM_PWM_Start_DMA(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL, breath_data, BREATH_SIZE);

    /* 确保黄/红为熄灭（active-low：SET -> 熄灭） */
    HAL_GPIO_WritePin(YELLOW_LED_GPIO_Port, YELLOW_LED_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(RED_LED_GPIO_Port, RED_LED_Pin, GPIO_PIN_SET);
}

/*
 * 绿色 LED 常亮
 * 说明：停止 DMA 波形，启动 PWM 并设置固定占空比。
 */
void GREEN_LED_ON(void)
{
    GREEN_LED_Status = LED_STATE_ON;
    /* 停止 DMA，防止 DMA 覆盖 CCR */
    HAL_TIM_PWM_Stop_DMA(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL);
    HAL_TIM_PWM_Stop(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL);
    /* 设置可见占空比 80% 并启动 PWM */
    const uint32_t arr = GREEN_TIM_ARR();
    const uint32_t compare = (arr * 80U) / 100U;
    __HAL_TIM_SET_COMPARE(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL, compare);
    HAL_TIM_PWM_Start(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL);
}

/*
 * 绿色 LED 熄灭
 * 说明：停止 DMA/PWM，并将占空比置 0（因硬件反接，若需要改为 100 请自行调整）。
 */
void GREEN_LED_OFF(void)
{
    GREEN_LED_Status = LED_STATE_OFF;
    HAL_TIM_PWM_Stop_DMA(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL);
    HAL_TIM_PWM_Stop(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL);
    __HAL_TIM_SET_COMPARE(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL, 0);
}

/*
 * 绿色 LED 呼吸效果
 * 说明：通过 DMA 周期性传输 breath_data 数组来改变 CCR，实现平滑呼吸。
 */
void GREEN_LED_BREATHING(void)
{
    GREEN_LED_Status = LED_STATE_BREATH;
    HAL_TIM_PWM_Stop_DMA(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL);
    HAL_TIM_PWM_Stop(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL);
    fill_breath_array();
    HAL_TIM_PWM_Start_DMA(&GREEN_TIM_HANDLE, GREEN_TIM_CHANNEL, breath_data, BREATH_SIZE);
}


/* 黄色 LED 常亮（active-low） */
void YELLOW_LED_ON(void)
{
    YELLOW_LED_Status = LED_STATE_ON;
    HAL_GPIO_WritePin(YELLOW_LED_GPIO_Port, YELLOW_LED_Pin, GPIO_PIN_RESET);
}

/* 黄色 LED 熄灭 */
void YELLOW_LED_OFF(void)
{
    YELLOW_LED_Status = LED_STATE_OFF;
    HAL_GPIO_WritePin(YELLOW_LED_GPIO_Port, YELLOW_LED_Pin, GPIO_PIN_SET);
}

/* 红色 LED 常亮（active-low） */
void RED_LED_ON(void)
{
    RED_LED_Status = LED_STATE_ON;
    HAL_GPIO_WritePin(RED_LED_GPIO_Port, RED_LED_Pin, GPIO_PIN_RESET);
}

/* 红色 LED 熄灭 */
void RED_LED_OFF(void)
{
    RED_LED_Status = LED_STATE_OFF;
    HAL_GPIO_WritePin(RED_LED_GPIO_Port, RED_LED_Pin, GPIO_PIN_SET);
}

/*
 * HAL 回调：当 PWM 的 DMA 传输完成一个周期（Pulse finished）时被 HAL 调用。
 * 我们在此处根据当前状态重新启动对应的 DMA 波形，从而实现连续循环。
 */
void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *htim)
{
    if (htim == &GREEN_TIM_HANDLE) {
        if (GREEN_LED_Status == LED_STATE_BREATH) {
            HAL_TIM_PWM_Start_DMA(htim, GREEN_TIM_CHANNEL, breath_data, BREATH_SIZE);
        }
    }
}

