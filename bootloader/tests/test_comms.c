#include "comms.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define SOF_VALUE (0xa5U)
#define RESPONSE_FRAME_SIZE (4U)

static UART_HandleTypeDef test_uart;
static DMA_HandleTypeDef test_dma;
static uint8_t *dma_buffer;
static uint16_t dma_buffer_size;
static uint8_t dma_write_position;
static uint8_t last_transmitted[RESPONSE_FRAME_SIZE];
static uint32_t transmit_count;
static HAL_StatusTypeDef receive_status;
static HAL_StatusTypeDef transmit_status;

HAL_StatusTypeDef HAL_UART_Receive_DMA(
    UART_HandleTypeDef *huart,
    uint8_t *data,
    uint16_t size) {
    (void)huart;
    dma_buffer = data;
    dma_buffer_size = size;
    dma_write_position = 0U;
    test_dma.Counter = size;
    return receive_status;
}

HAL_StatusTypeDef HAL_UART_Transmit_IT(
    UART_HandleTypeDef *huart,
    const uint8_t *data,
    uint16_t size) {
    if (transmit_status != HAL_OK) {
        return transmit_status;
    }
    if (huart->gState != HAL_UART_STATE_READY) {
        return HAL_BUSY;
    }

    assert(size == RESPONSE_FRAME_SIZE);
    memcpy(last_transmitted, data, size);
    transmit_count++;
    huart->gState = HAL_UART_STATE_BUSY_TX;
    return HAL_OK;
}

static uint8_t crc_byte(uint8_t byte, uint8_t crc) {
    crc ^= byte;
    for (uint8_t bit = 0U; bit < 8U; bit++) {
        crc = (crc & 0x80U) != 0U
            ? (uint8_t)((crc << 1) ^ 0x07U)
            : (uint8_t)(crc << 1);
    }
    return crc;
}

static uint8_t data_frame_crc(const uint8_t *frame) {
    uint8_t crc = 0U;
    for (uint8_t i = 1U; i < 20U; i++) {
        crc = crc_byte(frame[i], crc);
    }
    return crc;
}

static uint8_t response_crc(uint8_t type, uint8_t sequence) {
    return crc_byte(sequence, crc_byte(type, 0U));
}

static void finish_transmit(void) {
    test_uart.gState = HAL_UART_STATE_READY;
    comms_on_uart_tx_complete(&test_uart);
}

static void feed_bytes(const uint8_t *bytes, uint16_t count) {
    assert(dma_buffer != NULL);
    for (uint16_t i = 0U; i < count; i++) {
        dma_buffer[dma_write_position] = bytes[i];
        dma_write_position++;
        if (dma_write_position == dma_buffer_size) {
            dma_write_position = 0U;
            test_dma.Counter = dma_buffer_size;
            comms_on_uart_rx_complete(&test_uart);
        } else {
            test_dma.Counter = (uint32_t)(dma_buffer_size - dma_write_position);
        }
    }
}

static void make_data_frame(uint8_t frame[21], uint8_t sequence, uint8_t length) {
    frame[0] = SOF_VALUE;
    frame[1] = DATA_PACKET;
    frame[2] = length;
    frame[3] = sequence;
    for (uint8_t i = 0U; i < MAX_DATA_LENGTH; i++) {
        frame[4U + i] = i < length ? (uint8_t)(0x30U + i) : 0xffU;
    }
    frame[20] = data_frame_crc(frame);
}

static void reset_test(void) {
    memset(&test_uart, 0, sizeof(test_uart));
    memset(&test_dma, 0, sizeof(test_dma));
    test_uart.gState = HAL_UART_STATE_READY;
    test_uart.hdmarx = &test_dma;
    uart_handle2 = &test_uart;
    dma_buffer = NULL;
    dma_buffer_size = 0U;
    dma_write_position = 0U;
    transmit_count = 0U;
    receive_status = HAL_OK;
    transmit_status = HAL_OK;
    comms_setup();
    assert(comms_start() == COMMS_STATUS_OK);
    assert(dma_buffer_size == PACKET_BUFFER_LENGTH);
}

static void test_start_and_validation(void) {
    comms_update_result_t result;
    uint8_t frame[21];

    uart_handle2 = NULL;
    assert(comms_start() == COMMS_STATUS_INVALID_UART);
    reset_test();
    assert(comms_start() == COMMS_STATUS_ALREADY_STARTED);

    make_data_frame(frame, 1U, 3U);
    feed_bytes(frame, sizeof(frame));
    result = comms_update(100U);
    assert(result.event_available);
    assert(result.parser_output == VALID_PACKET);
    assert(result.transport_output == ACK_QUEUED);
    assert(result.packet_available);
    assert(result.packet.sequence == 1U);
    assert(result.packet.length == 3U);
    assert(result.packet.data[0] == 0x30U);
    assert(result.packet.data[2] == 0x32U);
    assert(last_transmitted[0] == SOF_VALUE);
    assert(last_transmitted[1] == ACK_PACKET);
    assert(last_transmitted[2] == 1U);
    assert(last_transmitted[3] == response_crc(ACK_PACKET, 1U));

    finish_transmit();
    make_data_frame(frame, 1U, 0U);
    feed_bytes(frame, sizeof(frame));
    result = comms_update(101U);
    assert(result.parser_output == VALID_PACKET);
    assert(result.transport_output == ACK_QUEUED);
    assert(!result.packet_available);
    assert(last_transmitted[2] == 1U);
    finish_transmit();

    make_data_frame(frame, 9U, 0U);
    feed_bytes(frame, sizeof(frame));
    result = comms_update(102U);
    assert(result.parser_output == VALID_PACKET);
    assert(result.transport_output == NACK_INCORRECT_SEQUENCE_QUEUED);
    assert(last_transmitted[1] == NACK_PACKET);
    assert(last_transmitted[2] == 2U);
    assert(last_transmitted[3] == response_crc(NACK_PACKET, 2U));
    finish_transmit();

    make_data_frame(frame, 2U, 0U);
    frame[20] ^= 0x01U;
    feed_bytes(frame, sizeof(frame));
    result = comms_update(103U);
    assert(result.parser_output == INCORRECT_CRC);
    assert(result.transport_output == NACK_INVALID_PACKET_QUEUED);
    assert(last_transmitted[2] == 2U);
    assert(last_transmitted[3] == response_crc(NACK_PACKET, 2U));
}

static void test_invalid_frame_fields(void) {
    comms_update_result_t result;
    uint8_t frame[21];

    reset_test();
    make_data_frame(frame, 1U, 0U);
    frame[1] = ACK_PACKET;
    feed_bytes(frame, sizeof(frame));
    result = comms_update(10U);
    assert(result.parser_output == INVALID_TYPE);
    assert(result.transport_output == NACK_INVALID_PACKET_QUEUED);
    finish_transmit();

    make_data_frame(frame, 1U, 0U);
    frame[2] = MAX_DATA_LENGTH + 1U;
    feed_bytes(frame, sizeof(frame));
    result = comms_update(11U);
    assert(result.parser_output == INVALID_LENGTH);
    assert(result.transport_output == NACK_INVALID_PACKET_QUEUED);
    finish_transmit();

    make_data_frame(frame, 1U, 1U);
    frame[5] = 0x00U;
    feed_bytes(frame, sizeof(frame));
    result = comms_update(12U);
    assert(result.parser_output == INVALID_DATA_BYTE);
    assert(result.transport_output == NACK_INVALID_PACKET_QUEUED);
}

static void test_timeout_and_overrun(void) {
    const uint8_t sof = SOF_VALUE;
    comms_update_result_t result;

    reset_test();
    feed_bytes(&sof, 1U);
    result = comms_update(200U);
    assert(!result.event_available);
    result = comms_update(251U);
    assert(result.event_available);
    assert(result.parser_output == PARSER_TIMEOUT);
    assert(result.transport_output == NACK_INVALID_PACKET_QUEUED);
    assert(last_transmitted[2] == 1U);

    comms_setup();
    assert(comms_start() == COMMS_STATUS_OK);
    uint8_t bytes[PACKET_BUFFER_LENGTH + 1U] = {0};
    feed_bytes(bytes, sizeof(bytes));
    result = comms_update(300U);
    assert(result.error == COMMS_ERROR_RX_OVERRUN);
}

static void test_uart_error_and_tx_queue(void) {
    comms_update_result_t result;
    const uint8_t invalid_type[] = {SOF_VALUE, ACK_PACKET};

    reset_test();
    test_uart.ErrorCode = 0x1234U;
    comms_on_uart_error(&test_uart);
    result = comms_update(10U);
    assert(result.error == COMMS_ERROR_UART);
    assert(result.uart_error_code == 0x1234U);

    for (uint8_t i = 0U; i < 4U; i++) {
        feed_bytes(invalid_type, sizeof(invalid_type));
        result = comms_update((uint32_t)(20U + i));
        if (i < 3U) {
            assert(result.transport_output == NACK_INVALID_PACKET_QUEUED);
        } else {
            assert(result.transport_output == RESPONSE_QUEUE_FULL);
            assert(result.error == COMMS_ERROR_TX_QUEUE_FULL);
        }
    }

    uint32_t sent_before = transmit_count;
    finish_transmit();
    assert(transmit_count == sent_before + 1U);
}

static void test_dma_and_transmit_start_failures(void) {
    comms_update_result_t result;
    const uint8_t invalid_type[] = {SOF_VALUE, ACK_PACKET};

    test_uart.gState = HAL_UART_STATE_READY;
    comms_setup();
    receive_status = HAL_ERROR;
    assert(comms_start() == COMMS_STATUS_DMA_START_FAILED);
    receive_status = HAL_OK;
    assert(comms_start() == COMMS_STATUS_OK);

    transmit_status = HAL_ERROR;
    feed_bytes(invalid_type, sizeof(invalid_type));
    result = comms_update(10U);
    assert(result.transport_output == NACK_INVALID_PACKET_QUEUED);
    assert(result.error == COMMS_ERROR_TX_START);

    transmit_status = HAL_OK;
    result = comms_update(11U);
    assert(result.error == COMMS_ERROR_NONE);
    assert(test_uart.gState == HAL_UART_STATE_BUSY_TX);
}

static void test_reset_sequence(void) {
    uint8_t frame[21];
    comms_update_result_t result;

    reset_test();
    make_data_frame(frame, 1U, 0U);
    feed_bytes(frame, sizeof(frame));
    result = comms_update(50U);
    assert(result.packet_available);
    finish_transmit();

    comms_setup();
    assert(comms_start() == COMMS_STATUS_OK);
    make_data_frame(frame, 1U, 0U);
    feed_bytes(frame, sizeof(frame));
    result = comms_update(60U);
    assert(result.packet_available);
    assert(result.packet.sequence == 1U);
}

static void test_sequence_wraparound(void) {
    uint8_t frame[21];
    comms_update_result_t result;

    reset_test();
    for (uint16_t sequence = 1U; sequence <= 256U; sequence++) {
        uint8_t wire_sequence = (uint8_t)sequence;
        make_data_frame(frame, wire_sequence, 0U);
        feed_bytes(frame, sizeof(frame));
        result = comms_update(sequence);
        assert(result.packet_available);
        assert(result.packet.sequence == wire_sequence);
        assert(last_transmitted[1] == ACK_PACKET);
        assert(last_transmitted[2] == wire_sequence);
        finish_transmit();
    }

    make_data_frame(frame, 2U, 0U);
    feed_bytes(frame, sizeof(frame));
    result = comms_update(300U);
    assert(result.transport_output == NACK_INCORRECT_SEQUENCE_QUEUED);
    assert(last_transmitted[2] == 1U);
}

int main(void) {
    test_start_and_validation();
    test_invalid_frame_fields();
    test_timeout_and_overrun();
    test_uart_error_and_tx_queue();
    test_dma_and_transmit_start_failures();
    test_reset_sequence();
    test_sequence_wraparound();
    puts("comms tests passed");
    return 0;
}
