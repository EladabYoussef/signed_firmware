#ifndef COMMS_H
#define COMMS_H

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_uart.h"

#define MAX_DATA_LENGTH (16U)
#define PACKET_BUFFER_LENGTH (64U)

typedef enum parser_event_e {
    BYTE_DISCARDED,
    INVALID_TYPE,
    INVALID_LENGTH,
    INCORRECT_CRC,
    INVALID_DATA_BYTE,
    BYTE_OK,
    VALID_PACKET,
    PARSER_TIMEOUT
} parser_event_e;

typedef enum transport_event_e {
    ACK_QUEUED,
    NACK_INCORRECT_SEQUENCE_QUEUED,
    NACK_INVALID_PACKET_QUEUED,
    RESPONSE_QUEUE_FULL,
    SENT_NOTHING
} transport_event_e;

typedef enum packet_type_e {
    ACK_PACKET,
    NACK_PACKET,
    DATA_PACKET
} packet_type_e;

typedef struct packet_t {
    uint8_t sof;
    packet_type_e type;
    uint8_t length;
    uint8_t sequence;
    uint8_t data[MAX_DATA_LENGTH];
    uint8_t crc;
} packet_t;

typedef enum comms_status_e {
    COMMS_STATUS_OK,
    COMMS_STATUS_INVALID_UART,
    COMMS_STATUS_ALREADY_STARTED,
    COMMS_STATUS_DMA_START_FAILED
} comms_status_e;

typedef enum comms_error_e {
    COMMS_ERROR_NONE,
    COMMS_ERROR_NOT_STARTED,
    COMMS_ERROR_RX_OVERRUN,
    COMMS_ERROR_UART,
    COMMS_ERROR_TX_QUEUE_FULL,
    COMMS_ERROR_TX_START
} comms_error_e;

typedef struct comms_update_result_t {
    bool event_available;
    parser_event_e parser_output;
    transport_event_e transport_output;
    comms_error_e error;
    uint32_t uart_error_code;
    bool packet_available;
    packet_t packet;
} comms_update_result_t;

extern UART_HandleTypeDef *uart_handle2;

// Reset session state; called when RX DMA and queued TX are stopped.
void comms_setup(void);

//Starts circular RX DMA using the UART's linked RX DMA handle. 
comms_status_e comms_start(void);

comms_update_result_t comms_update(uint32_t current_time_ms);

void comms_on_uart_rx_complete(UART_HandleTypeDef *huart);
void comms_on_uart_tx_complete(UART_HandleTypeDef *huart);
void comms_on_uart_error(UART_HandleTypeDef *huart);

#endif
