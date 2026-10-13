#include <stdint.h>
#include <string.h>

#define MAX_DATA_LENGTH (16)
#define CRC_LENGTH (1)
#define SOF_LENGTH (1)

extern uint8_t packet_read;
extern uint8_t* packet_buffer;

typedef enum parser_state_e {
    REC_SOF,
    REC_TYPE,
    REC_LENGTH,
    REC_SEQUENCE,
    REC_DATA,
    REC_CRC
}parser_state_e;

typedef enum parser_event_e {
    BYTE_DISCARDED,
    INVALID_TYPE,
    INVALID_LENGTH,
    INCORRECT_CRC,
    INVALID_DATA_BYTE,
    BYTE_OK,
    VALID_PACKET
}parser_event_e;

typedef enum transport_event_e{
    SENT_NACK,
    SENT_ACK,
}transport_event_e;

typedef enum transport_layer_event_e {
    INCORRECT_SEQUENCE,
    REPEATED_SEQUENCE,
    CORRECT_SEQUENCE
}transport_layer_event_e;

typedef enum packet_type_e {
    ACK_PACKET,
    NACK_PACKET,
    DATA_PACKET,

}packet_type_e;

typedef struct packet_t {
    uint8_t sof;
    packet_type_e type;
    uint8_t length;
    uint8_t sequence;
    uint8_t data[MAX_DATA_LENGTH];
    uint8_t crc;
}packet_t;

typedef struct receiever_packet_t {
    uint8_t sof;
    packet_type_e type;
    uint8_t sequence;
    uint8_t crc;
}receiver_packet_t;

typedef struct parser_t {
    packet_t *received_packet;
    parser_state_e current_state;
    uint8_t length;
    uint8_t data_bytes_read;
    uint8_t crc;
}parser_t;

extern parser_t parser_state;

void comms_setup();
void send_packet(packet_type_e type);
parser_event_e comms_parse_byte(uint8_t byte, parser_t *parser);
transport_event_e comms_transport_packet(const packet_t *packet, parser_event_e parsing_output);