#include <projects/proto.h>
#include "bits.h"
#include "frame_parser.h"

#define HDR_LEN 2U


/// @brief body len 4 given type -1 if type is unknown
static int body_len(uint8_t type) {
    switch (type) {
        case PROTO_PING:
        case PROTO_PONG:
            return 0;
        case PROTO_TELEMETRY:
            return 12;
        case PROTO_SET_PERIOD:
        case PROTO_ACK:
            return 4;
        default:
            return -1;
    }
}

/// @brief encode proto_msg_t into byte array, return number of bytes written to out
size_t proto_encode(const proto_msg_t *msg, uint8_t *out, size_t out_size) {
    uint8_t payload[PROTO_MAX_PAYLOAD];
    const int body = body_len(msg->type);

    if (body < 0) {
        return 0U;
    }

    payload[0] = msg->type;
    payload[1] = msg->seq;

    switch (msg->type) {
        case PROTO_TELEMETRY:
            bits_pack_u32_le(&payload[2], msg->telemetry.uptime_ms);
            bits_pack_u32_le(&payload[6], (uint32_t)msg->telemetry.temp_mc);
            bits_pack_u32_le(&payload[10], msg->telemetry.presses);
            break;
        case PROTO_SET_PERIOD:
            bits_pack_u32_le(&payload[2], msg->period_ms);
            break;
        case PROTO_ACK:
            bits_pack_u32_le(&payload[2], (uint32_t)msg->ack_status);
            break;
        default:
            break;
    }

    // packing B by B instead of memcpy of struct
    return frame_encode(payload, (uint8_t)(HDR_LEN + (unsigned)body), out, out_size);
}

/// @brief decode byte array into proto_msg_t, return 0 on success, -1 on failure
int proto_decode(const uint8_t *payload, uint8_t len, proto_msg_t *msg) {
    if (len < HDR_LEN) {
        return -1;
    }

    const int body = body_len(payload[0]);

    if (body < 0 || len != HDR_LEN + (unsigned)body) {
        return -1;
    }

    msg->type = payload[0];
    msg->seq = payload[1];

    // unpacking B by B instead of memcpy of struct
    switch (msg->type) {
        case PROTO_TELEMETRY:
            msg->telemetry.uptime_ms = bits_unpack_u32_le(&payload[2]);
            msg->telemetry.temp_mc = (int32_t)bits_unpack_u32_le(&payload[6]);
            msg->telemetry.presses = bits_unpack_u32_le(&payload[10]);
            break;
        case PROTO_SET_PERIOD:
            msg->period_ms = bits_unpack_u32_le(&payload[2]);
            break;
        case PROTO_ACK:
            msg->ack_status = (int32_t)bits_unpack_u32_le(&payload[2]);
            break;
        default:
            break;
    }

    return 0;
}