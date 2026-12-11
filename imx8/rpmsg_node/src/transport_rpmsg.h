#ifndef TRANSPORT_RPMSG_H
#define TRANSPORT_RPMSG_H

#include <openamp/open_amp.h>
#include "ringbuf.h"
#include "transport.h"

#define TRANSPORT_RPMSG_RX_SIZE 1024U // has 2 be power of 2


/// @brief creates "rpmsg-tty" endpoint -> linux shows it as /dev/ttyRPMSGx
typedef struct {
    struct rpmsg_endpoint ept; // endpoint for RPMsg communication
    ringbuf_t rx; // ring buffer for received data
    uint8_t rx_storage[TRANSPORT_RPMSG_RX_SIZE]; // storage for the ring buffer
} transport_rpmsg_t;

/// @brief inits "rpmsg-tty" endpoint -> linux shows it as /dev/ttyRPMSGx
int transport_rpmsg_init(transport_rpmsg_t *rpmsg, struct rpmsg_device *dev, transport_t *out);

/// @brief checks if the "rpmsg-tty" endpoint is ready
bool transport_rpmsg_ready(const transport_rpmsg_t *rpmsg);


#endif // TRANSPORT_RPMSG_H