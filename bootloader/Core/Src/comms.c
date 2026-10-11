#include "comms.h"

static packet_t received_packet = {
    .sof = 0xa5,
    .type = DATA_PACKET,
    .length = 0,
    .sequence = 0,
    .data = {0},
    .crc = 0
};

static packet_t ack_packet =  {
    .sof = 0xa5,
    .type = ACK_PACKET,
    .length = 0,
    .sequence = 0,
    .data = {0},
    .crc = 0
}

parser_t parser_state = {
    .received_packet = NULL,
    .current_state = 0,
    .data_bytes_read = 0,
    .length = 0,
    .payload = {0},
    .crc = 0
};

static void comms_parser_setup() {
    parser_state.received_packet = &received_packet;
    parser_state.current_state = REC_SOF;
    parser_state.data_bytes_read = 0;
    parser_state.length = 0;
    parser_state.payload = {0};
    parser_state.crc = 0;
}

static void setup_ack_packet() {
    ack_packet.length = 1;
    ack_packet.data = {0xff};
    ack_packet.crc = comms_compute_crc(ack_packet);
}

void comms_setup() {
    comms_parser_setup();
    setup_ack_packet();
}

parser_state_e comms_parse_byte(uint8_t byte, parser_t *parser) {
    switch(parser->current_state) {
        case REC_SOF: {

        }break;
        case REC_TYPE: {

        }break;
        case REC_LENGTH: {

        }break;
        case REC_SEQUENCE: {

        }break;
        case REC_DATA: {

        }break;
        case REC_CRC: {

        }break;
        default: {
            parser->state = REC_SOF
        }
    }
}