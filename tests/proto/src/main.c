#include <zephyr/ztest.h>
#include <projects/link.h>
#include "transport_mem.h"


static transport_mem_t mem;
static transport_t transport;
static link_t link;
static proto_msg_t last;
static int received;

static void on_msg(link_t *l, const proto_msg_t *msg) {
    ARG_UNUSED(l);
    last = *msg;
    received++;
}

static void before(void *fixture) {
    ARG_UNUSED(fixture);
    received = 0;
    zassert_ok(transport_mem_init(&mem, &transport));
    link_init(&link, &transport, on_msg);
}

ZTEST_SUITE(proto, NULL, NULL, before, NULL, NULL);

ZTEST(proto, test_telemetry_roundtrip) {
    const proto_msg_t msg = {
        .type = PROTO_TELEMETRY,
        .seq = 7,
        .telemetry = { .uptime_ms = 0xDEADBEEF, .temp_mc = -12345, .presses = 3 },
    };

    zassert_ok(link_send(&link, &msg));
    link_poll(&link);

    zassert_equal(received, 1);
    zassert_equal(last.seq, 7);
    zassert_equal(last.telemetry.uptime_ms, 0xDEADBEEF);
    zassert_equal(last.telemetry.temp_mc, -12345);
    zassert_equal(last.telemetry.presses, 3);
}

ZTEST(proto, test_all_types_roundtrip) {
    for (uint8_t type = PROTO_PING; type <= PROTO_ACK; type++) {
        const proto_msg_t msg = { .type = type, .seq = type };

        zassert_ok(link_send(&link, &msg));
    }

    link_poll(&link);
    zassert_equal(received, 5);
}

ZTEST(proto, test_corrupted_frame_is_dropped) {
    const proto_msg_t msg = { .type = PROTO_SET_PERIOD, .period_ms = 500 };
    uint8_t frame[PROTO_MAX_FRAME];
    const size_t len = proto_encode(&msg, frame, sizeof(frame));

    frame[4] ^= 0x01;
    zassert_ok(transport_write_all(&transport, frame, len));
    link_poll(&link);

    zassert_equal(received, 0);
    zassert_equal(link.parser.crc_errors, 1);
}

ZTEST(proto, test_resync_after_garbage) {
    const uint8_t garbage[] = { 0x00, 0xFF, 0x13, 0x37 };
    const proto_msg_t msg = { .type = PROTO_PING };

    zassert_ok(transport_write_all(&transport, garbage, sizeof(garbage)));
    zassert_ok(link_send(&link, &msg));
    link_poll(&link);

    zassert_equal(received, 1);
}

ZTEST(proto, test_unknown_type_and_bad_len) {
    const proto_msg_t bad = { .type = 0xEE };
    const uint8_t short_body[] = { PROTO_TELEMETRY, 0, 1, 2, 3 };
    proto_msg_t out;

    zassert_equal(link_send(&link, &bad), -EINVAL);
    zassert_equal(proto_decode(short_body, sizeof(short_body), &out), -1);
    zassert_equal(proto_decode(short_body, 1, &out), -1);
}
