#include "comms.h"
#include <stdint.h>

uint8_t packet_buffer[PACKET_BUFFER_LENGTH * PACKET_SIZE];
volatile packet_buffer_state_e buffer_state = NOTHING_ARRIVED;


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

}

static uint8_t comms_compute_crc(const void *packet, packet_type_e type){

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

static void send_ack_nack_packet(packet_type_e type) {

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
        send_ack_nack_packet(NACK_PACKET);
        return SENT_NACK_INVALID_PACKET;
    }
    if((packet->sequence != (uint8_t)(current_sequence + 1u)) && (packet->sequence != (current_sequence))) {
        send_ack_nack_packet(NACK_PACKET);
        return SENT_NACK_INCORRECT_SEQUENCE;
    }
    else if (packet->sequence == (uint8_t)(current_sequence + 1u)) {
        ++current_sequence;
    }
    ack_packet.sequence = current_sequence;
    ack_packet.crc = comms_compute_crc(&ack_packet, ACK_PACKET);
    send_ack_nack_packet(ACK_PACKET);

    return SENT_ACK;
}

comms_state_t comms_update(const parser_t *parser_state) {
    if(buffer_state == NOTHING_ARRIVED) {
        return (comms_state_t){
            .parser_output=BYTE_DISCARDED,
            .transport_output=SENT_NOTHING
        };
    }
    comms_state_t comms_state;
    uint8_t buffer_offset = 0;
    parser_event_e parser_event = BYTE_DISCARDED;
    transport_event_e transport_event;

    while(parser_event == BYTE_DISCARDED) {
        parser_event = 
    }

    if(buffer_state == SECOND_HALF_FULL) {
        buffer_offset = PACKET_SIZE;
    }
    for(uint8_t index = SOF_LENGTH; index < PACKET_SIZE; index++) {
        parser_event = comms_parse_byte(packet_buffer[buffer_offset + index], parser_state);
        if(parser_event != BYTE_OK) {
            break;
        }
    }
    
    transport_event = comms_transport_packet(parser_state->received_packet, parser_event);
    comms_state.parser_output = parser_event;
    comms_state.transport_output = transport_event;

    buffer_state = NOTHING_ARRIVED;

    return comms_state;
}