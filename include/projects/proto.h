/*
 * @file proto.h
 * @brief messages carried in embedkit frames. Pure C, no Zephyr -> builds on PC 2
 * payload format:
 *   +------+-----+-----------------+
 *   | type | seq | body (u32 LE)   |
 *   +------+-----+-----------------+
 */

#ifndef PRACTICE_PROTO_H
#define PRACTICE_PROTO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PROTO_MAX_PAYLOAD 16U // max payload size in bytes, including type & seq
#define PROTO_MAX_FRAME (PROTO_MAX_PAYLOAD + 3U) // start + len + crc


/// @brief telemetry data carried in PROTO_TELEMETRY message
typedef enum {
    PROTO_PING = 1,
    PROTO_PONG,
    PROTO_TELEMETRY,
    PROTO_SET_PERIOD,
    PROTO_ACK,
} proto_type_t;

/// @brief proto_telemetry_t is 4 telemetry data carried in PROTO_TELEMETRY message
typedef struct {
    uint32_t uptime_ms; // system uptime in milliseconds
    int32_t temp_mc; // temperature in milli celsius
    uint32_t presses; // number of button presses
} proto_telemetry_t;

/// @brief proto_msg_t is 4 all protocol messages, with type, seq, and a union for the body
typedef struct {
    uint8_t type; // message type
    uint8_t seq; // sequence number
    // union is in simpleme words a way to store different types of data in the same memory location
    union {
        proto_telemetry_t telemetry; // telemetry data
        uint32_t period_ms; // period in milliseconds for PROTO_SET_PERIOD message
        int32_t ack_status; // 0 or negative errno for PROTO_ACK message
    };
} proto_msg_t;

// encodes msg to complete frame, returns frame len or 0 on failure
size_t proto_encode(const proto_msg_t *msg, uint8_t *out, size_t out_size); 

/// @brief decodes frame payload, returns 0 or -1 4 malformed payload
int proto_decode(const uint8_t *payload, uint8_t len, proto_msg_t *msg);


#ifdef __cplusplus
}
#endif

#endif // PRACTICE_PROTO_H