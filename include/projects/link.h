/*
proto msgs over any transport_t 
*/

#ifndef PRACTICE_LINK_H
#define PRACTICE_LINK_H

#include <zephyr/kernel.h>
#include <projects/proto.h>
#include "frame_parser.h"
#include "transport.h"


typedef struct link link_t; // link is connected between 2 endpoints

/// @brief callback for each msg received
typedef void (*link_rx_fn)(link_t *link, const proto_msg_t *msg);

/// @brief link is a connection between 2 endpoints, over any transport_t
struct link {
    transport_t *transport; // underlying transport
    frame_parser_t parser;   // parses frames into proto msgs
    uint8_t parser_buf[PROTO_MAX_PAYLOAD]; // buffer for parser
    link_rx_fn on_msg;       // callback for each msg received
    struct k_mutex tx_lock;  // many threads can send, frames cannot interleave
    uint32_t decode_errors;  // count of decode errors
};

/// @brief initializes link, sets transport and on_msg callback
void link_init(link_t *link, transport_t *transport, link_rx_fn on_msg);

/// @brief sends 1 msg, thread context only, returns 0 or negative errno
int link_send(link_t *link, const proto_msg_t *msg);

/// @brief reads everything available now & calls on_msg 4 each correct msg
void link_poll(link_t *link);


#endif // PRACTICE_LINK_H