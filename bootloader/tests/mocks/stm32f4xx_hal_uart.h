#ifndef TEST_STM32F4XX_HAL_UART_H
#define TEST_STM32F4XX_HAL_UART_H

#include <stdint.h>

typedef enum {
    HAL_OK,
    HAL_ERROR,
    HAL_BUSY
} HAL_StatusTypeDef;

typedef enum {
    HAL_UART_STATE_READY,
    HAL_UART_STATE_BUSY_TX,
    HAL_UART_STATE_BUSY_RX
} HAL_UART_StateTypeDef;

typedef struct {
    uint32_t Counter;
} DMA_HandleTypeDef;

typedef struct {
    HAL_UART_StateTypeDef gState;
    DMA_HandleTypeDef *hdmarx;
    uint32_t ErrorCode;
} UART_HandleTypeDef;

#define __HAL_DMA_GET_COUNTER(handle) ((handle)->Counter)

HAL_StatusTypeDef HAL_UART_Receive_DMA(
    UART_HandleTypeDef *huart,
    uint8_t *data,
    uint16_t size);
HAL_StatusTypeDef HAL_UART_Transmit_IT(
    UART_HandleTypeDef *huart,
    const uint8_t *data,
    uint16_t size);

#endif
