#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>

/* --- Paket Senkronizasyon (Header / SOF) Baytları --- */
#define PROTO_SOF1                 0xAAU
#define PROTO_SOF2                 0x55U

/* --- Paket Boyut ve Donanımsal CRC Sabitleri --- */
#define PROTO_PACKET_SIZE          16U    /* Toplam paket boyutu (byte) */
#define PROTO_CRC_WORD_LEN         3U     /* CRC öncesi kısım: 12 byte / 4 = 3 adet 32-bit word */

/* --- 16 Byte Atomik Haberleşme Paketi --- */
typedef struct __attribute__((packed))
{
    uint8_t  sof1;      /* Offset 0  (1 byte) : 0xAA */
    uint8_t  sof2;      /* Offset 1  (1 byte) : 0x55 */
    uint16_t seq;       /* Offset 2  (2 byte) : Paket sıra numarası */
    uint16_t fl;        /* Offset 4  (2 byte) : Ön Sol (Front-Left)  [0 - 255] */
    uint16_t fr;        /* Offset 6  (2 byte) : Ön Sağ (Front-Right) [0 - 255] */
    uint16_t rl;        /* Offset 8  (2 byte) : Arka Sol (Rear-Left) [0 - 255] */
    uint16_t rr;        /* Offset 10 (2 byte) : Arka Sağ (Rear-Right)[0 - 255] */
    uint32_t crc32;     /* Offset 12 (4 byte) : Donanımsal CRC-32 (ilk 12 byte üzerinden) */
} LedCmdPacket_t;

/* Derleme zamanında paket boyutunun tam 16 byte olduğunu garantiye al */
_Static_assert(sizeof(LedCmdPacket_t) == PROTO_PACKET_SIZE, "LedCmdPacket_t 16 byte olmalidir!");

/* --- Paket Ayrıştırıcı (State Machine) Yapıları --- */
typedef enum
{
    PARSE_WAIT_SOF1 = 0,
    PARSE_WAIT_SOF2,
    PARSE_COLLECT_PAYLOAD
} ProtocolParseState_t;

typedef struct
{
    ProtocolParseState_t state;
    uint8_t buffer[PROTO_PACKET_SIZE];
    uint8_t index;
} ProtocolParser_t;

void Protocol_Init(ProtocolParser_t *parser);
bool Protocol_FeedByte(ProtocolParser_t *parser, uint8_t byte, LedCmdPacket_t *out_packet);

#endif /* PROTOCOL_H */
