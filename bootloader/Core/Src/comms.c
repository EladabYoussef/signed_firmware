#include "comms.h"
#include <stdint.h>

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

}

static uint8_t comms_compute_crc(const uint8_t *packet, uint8_t length){

}

static uint8_t setup_ack_nack_packet(receiver_packet_t *packet) {
    if(packet->type != ACK_PACKET && packet->type != NACK_PACKET) {
        return 1;
    }
    packet->crc = comms_compute_crc((uint8_t*)(packet + SOF_LENGTH), sizeof(receiver_packet_t) - SOF_LENGTH - CRC_LENGTH);
    return 0;
}

void comms_setup() {
    comms_parser_setup(&parser_state);
    setup_ack_nack_packet(&ack_packet);
    setup_ack_nack_packet(&nack_packet);
}

parser_event_e comms_parse_byte(uint8_t byte, parser_t *parser) {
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
                if(parser->data_bytes_read == MAX_DATA_LENGTH - 1) {
                    parser->current_state = REC_CRC;
                }
                return BYTE_OK;
            }
            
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