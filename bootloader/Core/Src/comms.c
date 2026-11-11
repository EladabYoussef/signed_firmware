#include "comms.h"
#include <string.h>

#define CRC8_POLYNOMIAL (0x07U)
#define SOF_VALUE (0xa5U)
#define RESPONSE_FRAME_SIZE (4U)
#define TX_QUEUE_LENGTH (4U)
#define TIMEOUT_MS (50U)

typedef enum parser_state_e {
    REC_SOF,
    REC_TYPE,
    REC_LENGTH,
    REC_SEQUENCE,
    REC_DATA,
    REC_CRC
} parser_state_e;

typedef struct parser_t {
    parser_state_e current_state;
    uint8_t length;
    uint8_t data_bytes_read;
    uint8_t crc;
} parser_t;

UART_HandleTypeDef *uart_handle2;

static volatile uint8_t packet_buffer[PACKET_BUFFER_LENGTH];
static parser_t parser_state;
static packet_t received_packet;
static uint32_t last_byte_time_stamp;
static volatile uint32_t rx_dma_completions;
static uint32_t rx_bytes_consumed;
static uint8_t current_sequence;
static bool has_last_byte_time_stamp;
static bool rx_dma_started;
static bool uart_error_pending;
static bool tx_start_error_pending;
static uint32_t pending_uart_error_code;
static uint8_t tx_queue[TX_QUEUE_LENGTH][RESPONSE_FRAME_SIZE];
static volatile uint8_t tx_queue_head;
static volatile uint8_t tx_queue_tail;
static bool tx_active;

static void comms_parser_reset(void) {
    parser_state.current_state = REC_SOF;
    parser_state.length = 0U;
    parser_state.data_bytes_read = 0U;
    parser_state.crc = 0U;
}

void comms_setup(void) {
    comms_parser_reset();
    memset(&received_packet, 0, sizeof(received_packet));
    received_packet.sof = SOF_VALUE;
    received_packet.type = DATA_PACKET;
    last_byte_time_stamp = 0U;
    rx_dma_completions = 0U;
    rx_bytes_consumed = 0U;
    current_sequence = 0U;
    has_last_byte_time_stamp = false;
    rx_dma_started = false;
    uart_error_pending = false;
    tx_start_error_pending = false;
    pending_uart_error_code = 0U;
    tx_queue_head = 0U;
    tx_queue_tail = 0U;
    tx_active = false;
}

comms_status_e comms_start(void) {
    if (uart_handle2 == NULL || uart_handle2->hdmarx == NULL) {
        return COMMS_STATUS_INVALID_UART;
    }
    if (rx_dma_started) {
        return COMMS_STATUS_ALREADY_STARTED;
    }

    comms_setup();
    if (HAL_UART_Receive_DMA(
            uart_handle2,
            (uint8_t *)(void *)packet_buffer,
            PACKET_BUFFER_LENGTH) != HAL_OK) {
        return COMMS_STATUS_DMA_START_FAILED;
    }

    rx_dma_started = true;
    return COMMS_STATUS_OK;
}

static uint8_t running_crc(uint8_t byte, uint8_t current_crc) {
    uint8_t crc = (uint8_t)(current_crc ^ byte);

    for (uint8_t bit = 0U; bit < 8U; bit++) {
        if ((crc & 0x80U) != 0U) {
            crc = (uint8_t)((crc << 1) ^ CRC8_POLYNOMIAL);
        } else {
            crc = (uint8_t)(crc << 1);
        }
    }
    return crc;
}

static uint8_t compute_response_crc(packet_type_e type, uint8_t sequence) {
    uint8_t crc = running_crc((uint8_t)type, 0U);
    return running_crc(sequence, crc);
}

static void comms_start_next_tx(void) {
    if (uart_handle2 == NULL || tx_active || tx_queue_tail == tx_queue_head ||
        uart_handle2->gState != HAL_UART_STATE_READY) {
        return;
    }

    if (HAL_UART_Transmit_IT(
            uart_handle2,
            tx_queue[tx_queue_tail],
            RESPONSE_FRAME_SIZE) == HAL_OK) {
        tx_active = true;
    } else {
        tx_start_error_pending = true;
    }
}

static bool queue_response(packet_type_e type, uint8_t sequence) {
    uint8_t next_head = (uint8_t)((tx_queue_head + 1U) % TX_QUEUE_LENGTH);
    if (next_head == tx_queue_tail) {
        return false;
    }

    tx_queue[tx_queue_head][0] = SOF_VALUE;
    tx_queue[tx_queue_head][1] = (uint8_t)type;
    tx_queue[tx_queue_head][2] = sequence;
    tx_queue[tx_queue_head][3] = compute_response_crc(type, sequence);
    tx_queue_head = next_head;
    comms_start_next_tx();
    return true;
}

static parser_event_e comms_parse_byte(uint8_t byte) {
    switch (parser_state.current_state) {
        case REC_SOF:
            if (byte == SOF_VALUE) {
                parser_state.current_state = REC_TYPE;
                return BYTE_OK;
            }
            return BYTE_DISCARDED;

        case REC_TYPE:
            if (byte != DATA_PACKET) {
                comms_parser_reset();
                return INVALID_TYPE;
            }
            received_packet.type = DATA_PACKET;
            parser_state.crc = running_crc(byte, parser_state.crc);
            parser_state.current_state = REC_LENGTH;
            return BYTE_OK;

        case REC_LENGTH:
            if (byte > MAX_DATA_LENGTH) {
                comms_parser_reset();
                return INVALID_LENGTH;
            }
            received_packet.length = byte;
            parser_state.length = byte;
            parser_state.crc = running_crc(byte, parser_state.crc);
            parser_state.current_state = REC_SEQUENCE;
            return BYTE_OK;

        case REC_SEQUENCE:
            received_packet.sequence = byte;
            parser_state.crc = running_crc(byte, parser_state.crc);
            parser_state.current_state = REC_DATA;
            return BYTE_OK;

        case REC_DATA:
            if (parser_state.data_bytes_read >= MAX_DATA_LENGTH) {
                comms_parser_reset();
                return INVALID_LENGTH;
            }
            if (parser_state.data_bytes_read >= parser_state.length &&
                byte != 0xffU) {
                comms_parser_reset();
                return INVALID_DATA_BYTE;
            }
            received_packet.data[parser_state.data_bytes_read] = byte;
            parser_state.crc = running_crc(byte, parser_state.crc);
            parser_state.data_bytes_read++;
            if (parser_state.data_bytes_read == MAX_DATA_LENGTH) {
                parser_state.current_state = REC_CRC;
            }
            return BYTE_OK;

        case REC_CRC:
            if (parser_state.crc != byte) {
                comms_parser_reset();
                return INCORRECT_CRC;
            }
            received_packet.crc = byte;
            comms_parser_reset();
            return VALID_PACKET;

        default:
            comms_parser_reset();
            return BYTE_DISCARDED;
    }
}

static comms_update_result_t make_result(void) {
    comms_update_result_t result = {
        .event_available = false,
        .parser_output = BYTE_DISCARDED,
        .transport_output = SENT_NOTHING,
        .error = COMMS_ERROR_NONE,
        .uart_error_code = 0U,
        .packet_available = false
    };
    return result;
}

static void send_nack(
    comms_update_result_t *result,
    transport_event_e queued_event) {
    uint8_t expected_sequence = (uint8_t)(current_sequence + 1U);
    if (queue_response(NACK_PACKET, expected_sequence)) {
        result->transport_output = queued_event;
    } else {
        result->transport_output = RESPONSE_QUEUE_FULL;
        result->error = COMMS_ERROR_TX_QUEUE_FULL;
    }
}

static void handle_parser_event(
    parser_event_e parser_event,
    comms_update_result_t *result) {
    result->event_available = true;
    result->parser_output = parser_event;

    if (parser_event != VALID_PACKET) {
        send_nack(result, NACK_INVALID_PACKET_QUEUED);
        return;
    }

    uint8_t expected_sequence = (uint8_t)(current_sequence + 1U);
    if (received_packet.sequence == expected_sequence) {
        if (!queue_response(ACK_PACKET, expected_sequence)) {
            result->transport_output = RESPONSE_QUEUE_FULL;
            result->error = COMMS_ERROR_TX_QUEUE_FULL;
            return;
        }
        current_sequence = expected_sequence;
        result->transport_output = ACK_QUEUED;
        result->packet_available = true;
        result->packet = received_packet;
        return;
    }

    if (received_packet.sequence == current_sequence) {
        if (queue_response(ACK_PACKET, current_sequence)) {
            result->transport_output = ACK_QUEUED;
        } else {
            result->transport_output = RESPONSE_QUEUE_FULL;
            result->error = COMMS_ERROR_TX_QUEUE_FULL;
        }
        return;
    }

    send_nack(result, NACK_INCORRECT_SEQUENCE_QUEUED);
}

static uint32_t comms_rx_bytes_produced(void) {
    uint32_t completions_before;
    uint32_t completions_after;
    uint32_t remaining;
    do {
        completions_before = rx_dma_completions;
        remaining = __HAL_DMA_GET_COUNTER(uart_handle2->hdmarx);
        completions_after = rx_dma_completions;
    } while (completions_before != completions_after);

    uint32_t position = (PACKET_BUFFER_LENGTH - remaining) & (PACKET_BUFFER_LENGTH - 1U);
    return (completions_after * PACKET_BUFFER_LENGTH) + position;
}

static void capture_tx_start_error(comms_update_result_t *result) {
    if (tx_start_error_pending) {
        tx_start_error_pending = false;
        if (result->error == COMMS_ERROR_NONE) {
            result->error = COMMS_ERROR_TX_START;
        }
    }
}

comms_update_result_t comms_update(uint32_t current_time_ms) {
    comms_update_result_t result = make_result();

    if (!rx_dma_started || uart_handle2 == NULL || uart_handle2->hdmarx == NULL) {
        result.error = COMMS_ERROR_NOT_STARTED;
        return result;
    }

    if (uart_error_pending) {
        uart_error_pending = false;
        result.error = COMMS_ERROR_UART;
        result.uart_error_code = pending_uart_error_code;
        pending_uart_error_code = 0U;
        return result;
    }
    if (tx_start_error_pending) {
        tx_start_error_pending = false;
        result.error = COMMS_ERROR_TX_START;
    }

    comms_start_next_tx();
    capture_tx_start_error(&result);

    if (parser_state.current_state != REC_SOF && has_last_byte_time_stamp &&
        (uint32_t)(current_time_ms - last_byte_time_stamp) > TIMEOUT_MS) {
        comms_parser_reset();
        has_last_byte_time_stamp = false;
        result.parser_output = PARSER_TIMEOUT;
        send_nack(&result, NACK_INVALID_PACKET_QUEUED);
        result.event_available = true;
        capture_tx_start_error(&result);
        return result;
    }

    uint32_t bytes_produced = comms_rx_bytes_produced();
    uint32_t bytes_pending = bytes_produced - rx_bytes_consumed;
    if (bytes_pending > PACKET_BUFFER_LENGTH) {
        rx_bytes_consumed = bytes_produced;
        comms_parser_reset();
        has_last_byte_time_stamp = false;
        result.error = COMMS_ERROR_RX_OVERRUN;
        return result;
    }

    while (rx_bytes_consumed != bytes_produced) {
        uint8_t buffer_index =
            (uint8_t)(rx_bytes_consumed & (PACKET_BUFFER_LENGTH - 1U));
        parser_event_e parser_event = comms_parse_byte(packet_buffer[buffer_index]);
        rx_bytes_consumed++;
        last_byte_time_stamp = current_time_ms;
        has_last_byte_time_stamp = true;

        if (parser_event != BYTE_OK && parser_event != BYTE_DISCARDED) {
            handle_parser_event(parser_event, &result);
            capture_tx_start_error(&result);
            return result;
        }
    }

    capture_tx_start_error(&result);
    return result;
}

void comms_on_uart_rx_complete(UART_HandleTypeDef *huart) {
    if (huart == uart_handle2 && rx_dma_started) {
        rx_dma_completions++;
    }
}

void comms_on_uart_tx_complete(UART_HandleTypeDef *huart) {
    if (huart != uart_handle2 || !tx_active) {
        return;
    }

    tx_queue_tail = (uint8_t)((tx_queue_tail + 1U) % TX_QUEUE_LENGTH);
    tx_active = false;
    comms_start_next_tx();
}

void comms_on_uart_error(UART_HandleTypeDef *huart) {
    if (huart != uart_handle2) {
        return;
    }

    pending_uart_error_code = huart->ErrorCode;
    uart_error_pending = true;
    tx_active = false;
}
