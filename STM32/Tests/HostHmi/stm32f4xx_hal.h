#ifndef __STM32F4XX_HAL_H
#define __STM32F4XX_HAL_H

#include <stdint.h>

typedef enum
{
    HAL_OK = 0x00U,
    HAL_ERROR = 0x01U
} HAL_StatusTypeDef;

typedef struct
{
    void *Instance;
} UART_HandleTypeDef;

HAL_StatusTypeDef HAL_UART_Transmit(
    UART_HandleTypeDef *huart,
    uint8_t *data,
    uint16_t size,
    uint32_t timeout);
HAL_StatusTypeDef HAL_UART_Receive_IT(
    UART_HandleTypeDef *huart,
    uint8_t *data,
    uint16_t size);
uint32_t HAL_GetTick(void);

uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __set_PRIMASK(uint32_t primask);

#define __HAL_UART_CLEAR_OREFLAG(huart) ((void)(huart))
#define __HAL_UART_CLEAR_FEFLAG(huart)   ((void)(huart))
#define __HAL_UART_CLEAR_NEFLAG(huart)   ((void)(huart))

#endif /* __STM32F4XX_HAL_H */
