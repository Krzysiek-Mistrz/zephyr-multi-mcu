/*
 * PC/linux side: node_tool <tty> [period_ms]
 * sends ping & optionally set_period, then prints everything node says
 */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <projects/proto.h>
#include "frame_parser.h"
#include "transport_tty.h"


static void on_frame(const uint8_t *payload, uint8_t len, void *user) {
    proto_msg_t msg;

    (void)user;

    if (proto_decode(payload, len, &msg) != 0) {
        printf("unknown payload, len=%u\n", len);
        return;
    }

    switch (msg.type) {
        case PROTO_TELEMETRY:
            printf("#%u t=%u ms temp=%.3f C presses=%u\n", msg.seq, msg.telemetry.uptime_ms,
                   msg.telemetry.temp_mc / 1000.0, msg.telemetry.presses);
            break;
        case PROTO_ACK:
            printf("ack #%u status=%d\n", msg.seq, msg.ack_status);
            break;
        case PROTO_PONG:
            printf("pong #%u\n", msg.seq);
            break;
        default:
            printf("type=%u #%u\n", msg.type, msg.seq);
            break;
    }

    fflush(stdout);
}

static int send_msg(const transport_t *t, const proto_msg_t *msg) {
    uint8_t frame[PROTO_MAX_FRAME];
    const size_t len = proto_encode(msg, frame, sizeof(frame));

    return transport_write_all(t, frame, len);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <tty> [period_ms]\n", argv[0]);
        return 1;
    }

    transport_t t;

    if (transport_tty_open(argv[1], 115200U, &t) < 0) {
        perror("open tty");
        return 1;
    }

    uint8_t buf[PROTO_MAX_PAYLOAD];
    frame_parser_t parser;
    frame_parser_init(&parser, buf, sizeof(buf), on_frame, NULL);

    const proto_msg_t ping = { .type = PROTO_PING, .seq = 1 };
    send_msg(&t, &ping);

    if (argc > 2) {
        const proto_msg_t set = {
            .type = PROTO_SET_PERIOD,
            .seq = 2,
            .period_ms = (uint32_t)strtoul(argv[2], NULL, 10),
        };
        send_msg(&t, &set);
    }

    for (;;) {
        uint8_t rx[64];
        const int count = t.read(t.ctx, rx, sizeof(rx));

        if (count < 0) {
            perror("read");
            break;
        }
        for (int i = 0; i < count; i++) {
            frame_parser_feed(&parser, rx[i]);
        }
        usleep(1000);
    }

    transport_tty_close(&t);

    return 0;
}
