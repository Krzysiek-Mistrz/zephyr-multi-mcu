#include "transport_rpmsg.h"


/// @brief callback 4 when receibving data
static int on_rx(struct rpmsg_endpoint *ept, void *data, size_t len, uint32_t src, void *priv) {
    transport_rpmsg_t *rpmsg = priv;
    const uint8_t *bytes = data;

    ARG_UNUSED(src);
    ARG_UNUSED(ept);

    // if its full the rest is lost, frame crc will notice that
    for (size_t i = 0; i < len && ringbuf_push(&rpmsg->rx, bytes[i]); i++) { }

    return RPMSG_SUCCESS;
}

/// @brief sending rpm data 
static int rpmsg_write(void *ctx, const uint8_t *data, size_t len) {
    transport_rpmsg_t *rpmsg = ctx;

    return rpmsg_trysend(&rpmsg->ept, data, (int)len);
}

/// @brief read data from ring buffer
static int rpmsg_read(void *ctx, uint8_t *buf, size_t len) {
    transport_rpmsg_t *rpmsg = ctx;
    size_t count = 0U;

    while (count < len && ringbuf_pop(&rpmsg->rx, &buf[count])) {
        count++;
    }

    return (int)count;
}

/// @brief initialize transport_rpmsg_t structure and set up rpmsg endpoint
int transport_rpmsg_init(transport_rpmsg_t *rpmsg, struct rpmsg_device *dev, transport_t *out) {
    ringbuf_init(&rpmsg->rx, rpmsg->rx_storage, sizeof(rpmsg->rx_storage));
    rpmsg->ept.priv = rpmsg;

    out->write = rpmsg_write;
    out->read = rpmsg_read;
    out->ctx = rpmsg;

    // create rpmsg endpoint with name "rpmsg-tty", any source and destination address, and on_rx callback for receiving data
    return rpmsg_create_ept(&rpmsg->ept, dev, "rpmsg-tty", RPMSG_ADDR_ANY, RPMSG_ADDR_ANY, on_rx,
                            NULL);
}

/// @brief check if the rpmsg endpoint is ready ie. destination address is set
bool transport_rpmsg_ready(const transport_rpmsg_t *rpmsg) {
    return rpmsg->ept.dest_addr != RPMSG_ADDR_ANY;
}
