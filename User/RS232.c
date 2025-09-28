#include "RS232.h"
#include "timer.h"
#include "usart.h"

#include <stdio.h>

#define DEBUG_RS232_TIMEOUT 1000

extern UART_HandleTypeDef huart2;
static UART_HandleTypeDef *g_HDebugRS232 = &huart2;

/**********************************************************************
 * 函数名称： RS232_Init
 * 功能描述： RS232初始化函数
 * 输入参数： 无
 * 输出参数： 无
 * 返 回 值： 无
 ***********************************************************************/
void RS232_Init(void)
{
	
}

/**********************************************************************
 * 函数名称： RS232_SendString
 * 功能描述： RS232发送字符串数据
 * 输入参数： 要发送的字符串，要发送的字符串长度
 * 输出参数： 无
 * 返 回 值： 无
 ***********************************************************************/
void RS232_SendString(const uint8_t *String, uint16_t size)
{
	HAL_UART_Transmit(g_HDebugRS232, (uint8_t*)String, size, DEBUG_RS232_TIMEOUT);
}




