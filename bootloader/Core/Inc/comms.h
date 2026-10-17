#include <stdint.h>
#include <string.h>
#include <stdbool.h>

#define PACKET_BUFFER_LENGTH (2U)
#define MAX_DATA_LENGTH (16U)
#define CRC_LENGTH (1U)
#define SOF_LENGTH (1U)
#define PACKET_SIZE (21U)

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
    SENT_ACK,
    SENT_NACK_INCORRECT_SEQUENCE,
    SENT_NACK_INVALID_PACKET
    
}transport_event_e;

typedef enum packet_type_e {
    ACK_PACKET,
    NACK_PACKET,
    DATA_PACKET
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

typedef struct comms_state_t {
    parser_event_e parser_output;
    transport_event_e transport_output;
}comms_state_t;

typedef enum packet_buffer_state_e {
    FIRST_HALF_FULL,
    SECOND_HALF_FULL,
    NOTHING_ARRIVED
}packet_buffer_state_e;

extern uint8_t packet_buffer[(PACKET_BUFFER_LENGTH) * sizeof(packet_t)];
extern parser_t parser_state;
extern packet_buffer_state_e buffer_state;

void comms_setup();
parser_event_e comms_parse_byte(uint8_t byte, parser_t *parser);
transport_event_e comms_transport_packet(const packet_t *packet, parser_event_e parsing_output);
comms_state_t comms_update(void);