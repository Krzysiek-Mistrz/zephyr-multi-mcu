#include <projects/link.h>
#include <errno.h>


static void on_frame(const uint8_t *payload, uint8_t len, void *user) {
    link_t *link = user;
    proto_msg_t msg;

    if (proto_decode(payload, len, &msg) != 0) {
        link->decode_errors++;
        return;
    }

    link->on_msg(link, &msg);
}

void link_init(link_t *link, transport_t *transport, link_rx_fn on_msg) {
    link->transport = transport;
    link->on_msg = on_msg;
    link->decode_errors = 0U;
    k_mutex_init(&link->tx_lock); // initialize mutex 4 thread-safe transmission
    // initialize frame parser w/ buffer and callback func
    frame_parser_init(&link->parser, link->parser_buf, sizeof(link->parser_buf), on_frame, link);
}

int link_send(link_t *link, const proto_msg_t *msg) {
    uint8_t frame[PROTO_MAX_FRAME];
    // encode proto_msg_t into frame & return length of encoded frame
    const size_t len = proto_encode(msg, frame, sizeof(frame));

    if (len == 0U) {
        return -EINVAL;
    }

    k_mutex_lock(&link->tx_lock, K_FOREVER); // lock mutex 4 thread-safe transmission
    const int ret = transport_write_all(link->transport, frame, len); // write frame 2 transport layer
    k_mutex_unlock(&link->tx_lock); // unlock mutex after transmission

    return (ret == 0) ? 0 : -EIO; // return 0 on success, -EIO on failure
}

void link_poll(link_t *link) {
    uint8_t buf[32];
    int count;

    // while there are bytes to read from transport layer, read them into buf and feed them into frame parser
    while ((count = link->transport->read(link->transport->ctx, buf, sizeof(buf))) > 0) {
        for (int i = 0; i < count; i++) {
            frame_parser_feed(&link->parser, buf[i]); // feed received bytes into frame parser
        }
    }
}