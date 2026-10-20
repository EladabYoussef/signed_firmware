#include "comms.h"
#include "stm32f4xx_hal_uart.h"
#include <stdint.h>

#define CRC8_POLYNOMIAL (0x07U)
#define RECIEVER_PACKET_SIZE (4U)
#define CRC_LENGTH (1U)
#define SOF_LENGTH (1U)
#define PACKET_SIZE (21U)
#define TIMEOUT_MS (50U)

UART_HandleTypeDef *uart_handle2;
volatile uint8_t packet_buffer[PACKET_BUFFER_LENGTH];
static uint32_t last_byte_time_stamp = 0;
static uint8_t payload[RECIEVER_PACKET_SIZE];

static packet_t received_packet = {
    .sof = 0xa5,
    .type = DATA_PACKET,
    .length = 0,
    .sequence = 0,
    .data = {0},
    .crc = 0
};

static receiver_packet_t ack_packet =  {
    .sof = 0xa5,
    .type = ACK_PACKET,
    .sequence = 0,
    .crc = 0
};

static receiver_packet_t nack_packet =  {
    .sof = 0xa5,
    .type = NACK_PACKET,
    .sequence = 0,
    .crc = 0
};

// will start numbering at 1, don't wanna bother with a nothing_received_yet flag
static uint8_t current_sequence = 0;

parser_t parser_state = {
    .received_packet = NULL,
    .current_state = 0,
    .data_bytes_read = 0,
    .length = 0,
    .crc = 0
};

static void comms_parser_setup(parser_t *parser) {
    parser->received_packet = &received_packet;
    parser->current_state = REC_SOF;
    parser->data_bytes_read = 0;
    parser->length = 0;
    parser->crc = 0;
}

static uint8_t running_crc(uint8_t byte, uint8_t curr_crc) {
    uint8_t crc = (uint8_t)(curr_crc ^ byte);

    for (uint8_t bit = 0U; bit < 8U; bit++) {
        if ((crc & 0x80U) != 0U) {
            crc = (uint8_t)((crc << 1) ^ CRC8_POLYNOMIAL);
        } else {
            crc = (uint8_t)(crc << 1);
        }
    }
    return crc;
}

static uint8_t comms_compute_crc(const void *packet, packet_type_e type){
    uint8_t crc = 0;
    switch(type) {
        case DATA_PACKET: {
            packet_t *p = (packet_t*)packet;

            crc = running_crc((uint8_t)p->type, crc);
            crc = running_crc((uint8_t)p->length, crc);
            crc = running_crc((uint8_t)p->sequence, crc);
            for (uint8_t i = 0; i < MAX_DATA_LENGTH; i++) {
                crc = running_crc(p->data[i], crc);
            }
        }break;
        default: {
            receiver_packet_t *p = (receiver_packet_t*)packet;
            crc = running_crc((uint8_t)p->type, crc);
            crc = running_crc((uint8_t)p->sequence, crc);
        }break;
    }
    return crc;
}

static uint8_t setup_ack_nack_packet(receiver_packet_t *packet) {
    if(packet->type != ACK_PACKET && packet->type != NACK_PACKET) {
        return 1;
    }
    packet->crc = comms_compute_crc(packet, packet->type);
    return 0;
}

void comms_setup() {
    comms_parser_setup(&parser_state);
    setup_ack_nack_packet(&ack_packet);
    setup_ack_nack_packet(&nack_packet);
}

static bool send_ack_nack_packet(packet_type_e type) {
    if(uart_handle2->gState != HAL_UART_STATE_READY) {
        return false;
    }

    switch(type) {
        case NACK_PACKET: {
            payload[0] = nack_packet.sof;
            payload[1] = (uint8_t)nack_packet.type;
            payload[2] = nack_packet.sequence;
            payload[3] = nack_packet.crc;
        }break;
        case ACK_PACKET: {
            payload[0] = ack_packet.sof;
            payload[1] = (uint8_t)ack_packet.type;
            payload[2] = ack_packet.sequence;
            payload[3] = ack_packet.crc;
        }break;

        default: {
            return false;
        }break;
    }
    if(HAL_UART_Transmit_IT(uart_handle2, payload, RECIEVER_PACKET_SIZE) == HAL_OK) {
        return true;
    }
    return false;
}

static parser_event_e comms_parse_byte(uint8_t byte, parser_t *parser) {
    switch(parser->current_state) {
        case REC_SOF: {
            if(byte == 0xa5) {
                parser->current_state = REC_TYPE;
                return BYTE_OK;
            }

            return BYTE_DISCARDED;
        }break;
        case REC_TYPE: {
            if(byte != DATA_PACKET) {
                comms_parser_setup(parser);
                return INVALID_TYPE;
            }
            parser->current_state = REC_LENGTH;
            parser->received_packet->type = (packet_type_e)byte;
            parser->crc = running_crc(byte,  parser->crc);
            return BYTE_OK;
        }break;
        case REC_LENGTH: {
            if(byte > MAX_DATA_LENGTH) {
                comms_parser_setup(parser);
                return INVALID_LENGTH;
            }
            parser->crc = running_crc(byte, parser->crc);
            parser->received_packet->length = byte;
            parser->length = byte;
            parser->current_state = REC_SEQUENCE;
            return BYTE_OK;
        }break;
        case REC_SEQUENCE: {
            parser->crc = running_crc(byte, parser->crc);
            parser->received_packet->sequence = byte;
            parser->current_state = REC_DATA;
            return BYTE_OK;
        }break;
        case REC_DATA: {
            if(parser->data_bytes_read < MAX_DATA_LENGTH) {
                if(parser->data_bytes_read >= parser->length) {
                    if(byte != 0xff) {
                        comms_parser_setup(parser);
                        return INVALID_DATA_BYTE;
                    }
                }

                parser->received_packet->data[parser->data_bytes_read] = byte;
                parser->crc = running_crc(byte, parser->crc);
                parser->data_bytes_read++;
                if(parser->data_bytes_read == MAX_DATA_LENGTH) {
                    parser->current_state = REC_CRC;
                }
                return BYTE_OK;
            }
            return INVALID_LENGTH;
            
        }break;
        case REC_CRC: {
            if(parser->crc == byte) {
                parser->received_packet->crc = byte;
                comms_parser_setup(parser);
                return VALID_PACKET;
            }
            
            comms_parser_setup(parser);
            return INCORRECT_CRC;
        }break;
        default: {
            parser->current_state = REC_SOF;
            return BYTE_DISCARDED;
        }
    }
}

static transport_event_e comms_transport_packet(const packet_t *packet, parser_event_e parsing_output) {
    if(parsing_output != VALID_PACKET) {
        if(send_ack_nack_packet(NACK_PACKET)) {
            return SENT_NACK_INVALID_PACKET;
        }
        return SENT_NOTHING;
    }
    if((packet->sequence != (uint8_t)(current_sequence + 1u)) && (packet->sequence != (current_sequence))) {
        if(send_ack_nack_packet(NACK_PACKET)) {
            return SENT_NACK_INCORRECT_SEQUENCE;
        }
        return SENT_NOTHING;
    }
    else if (packet->sequence == (uint8_t)(current_sequence + 1u)) {
        ack_packet.sequence = (uint8_t)(current_sequence + 1u);
        ack_packet.crc = comms_compute_crc(&ack_packet, ACK_PACKET);
        if(!send_ack_nack_packet(ACK_PACKET)) {
            return SENT_NOTHING;
        }
        ++current_sequence;
    }
    else {
        ack_packet.sequence = current_sequence;
        ack_packet.crc = comms_compute_crc(&ack_packet, ACK_PACKET);
        if(!send_ack_nack_packet(ACK_PACKET)) {
            return SENT_NOTHING;
        }
    }

    return SENT_ACK;
}

comms_state_t comms_update(parser_t *parser_state, uint8_t *tail, const uint8_t head, const uint32_t current_time_stamp) {
    comms_state_t out = {
        .parser_output= BYTE_DISCARDED,
        .transport_output = SENT_NOTHING
    };

    while ((*tail) != head) {
        if((parser_state->current_state != REC_SOF) && 
        ((uint32_t)(current_time_stamp - last_byte_time_stamp) > TIMEOUT_MS)) {
            comms_parser_setup(parser_state);
        }
        parser_event_e parser_event = comms_parse_byte(packet_buffer[*tail], parser_state);
        *tail = (*tail + 1u) & (PACKET_BUFFER_LENGTH - 1u);
        last_byte_time_stamp = current_time_stamp;

        if((parser_event != BYTE_OK) && (parser_event != BYTE_DISCARDED)) {
            out.parser_output = parser_event;
            out.transport_output = comms_transport_packet(parser_state->received_packet, parser_event);
            return out;
        }
    }
    return out;
}
