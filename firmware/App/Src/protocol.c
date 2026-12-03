#include "protocol.h"
#include <string.h>

void Protocol_Init(ProtocolParser_t *parser)
{
    if (parser == NULL)
    {
        return;
    }

    parser->state = PARSE_WAIT_SOF1;
    parser->index = 0U;
}

bool Protocol_FeedByte(ProtocolParser_t *parser, uint8_t byte, LedCmdPacket_t *out_packet)
{
    if ((parser == NULL) || (out_packet == NULL))
    {
        return false;
    }

    switch (parser->state)
    {
        case PARSE_WAIT_SOF1:
            if (byte == PROTO_SOF1)
            {
                parser->buffer[0] = byte;
                parser->index = 1U;
                parser->state = PARSE_WAIT_SOF2;
            }
            break;

        case PARSE_WAIT_SOF2:
            if (byte == PROTO_SOF2)
            {
                parser->buffer[1] = byte;
                parser->index = 2U;
                parser->state = PARSE_COLLECT_PAYLOAD;
            }
            else if (byte == PROTO_SOF1)
            {
                /* 0xAA 0xAA 0x55 durumunu kacirmamak icin WAIT_SOF2'de kal */
                parser->buffer[0] = byte;
                parser->index = 1U;
            }
            else
            {
                parser->state = PARSE_WAIT_SOF1;
                parser->index = 0U;
            }
            break;

        case PARSE_COLLECT_PAYLOAD:
            parser->buffer[parser->index] = byte;
            parser->index++;

            if (parser->index >= PROTO_PACKET_SIZE)
            {
                /* 16 byte tamamlandi: alignment guvenligi icin memcpy kullan */
                memcpy(out_packet, parser->buffer, PROTO_PACKET_SIZE);

                /* Yeni paket icin parser'i sifirla */
                parser->state = PARSE_WAIT_SOF1;
                parser->index = 0U;
                return true;
            }
            break;

        default:
            parser->state = PARSE_WAIT_SOF1;
            parser->index = 0U;
            break;
    }

    return false;
}
