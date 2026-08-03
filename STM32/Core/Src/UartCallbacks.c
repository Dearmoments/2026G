#include "GSerial.h"
#include "HmiPanel.h"

/*
 * 工程只保留这一组HAL UART全局回调。具体串口所有者在各自模块中
 * 检查句柄后处理，避免USART1调试协议和USART2串口屏互相覆盖回调。
 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    GSerial_OnUartRxComplete(huart);
    HmiPanel_OnUartRxComplete(huart);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    GSerial_OnUartError(huart);
    HmiPanel_OnUartError(huart);
}
