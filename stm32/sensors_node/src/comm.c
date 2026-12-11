#include "app.h"
#include <errno.h>
#include <projects/link.h>
#include <projects/transport_uart.h>
#include <zephyr/logging/log.h>
#include <zephyr/task_wdt/task_wdt.h>

LOG_MODULE_REGISTER(comm, CONFIG_APP_LOG_LEVEL);

static transport_uart_t uart;
static transport_t transport;
static link_t link;
static atomic_t seq;

// zbus listener (producer) -> msgq -> tx thread (consumer), uart doesnt slow sensor down
K_MSGQ_DEFINE(tx_queue, sizeof(proto_telemetry_t), 8, 4);

static void on_telemetry(const struct zbus_channel *chan) {
    if (k_msgq_put(&tx_queue, zbus_chan_const_msg(chan), K_NO_WAIT) != 0) {
        LOG_WRN("tx queue full");
    }
}
ZBUS_LISTENER_DEFINE(comm_listener, on_telemetry);

static uint8_t next_seq(void) {
    return (uint8_t)atomic_inc(&seq);
}

static void on_msg(link_t *l, const proto_msg_t *msg) {
    proto_msg_t reply = { .seq = msg->seq };

    switch (msg->type) {
        case PROTO_PING:
            reply.type = PROTO_PONG;
            link_send(l, &reply);
            break;
        case PROTO_PONG:
            LOG_INF("pong seq=%u", msg->seq);
            break;
        case PROTO_SET_PERIOD:
            reply.type = PROTO_ACK;
            reply.ack_status = config_set_period_ms(msg->period_ms);
            link_send(l, &reply);
            break;
        case PROTO_ACK:
            LOG_INF("ack seq=%u status=%d", msg->seq, msg->ack_status);
            break;
        case PROTO_TELEMETRY:
            // we only get it w/ D8-D2 loopback wire
            LOG_DBG("telemetry seq=%u temp=%d mC", msg->seq, msg->telemetry.temp_mc);
            break;
        default:
            break;
    }
}

static void rx_thread(void *p1, void *p2, void *p3) {
    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    k_event_wait(&app_events, APP_EVT_READY, false, K_FOREVER);
    const int wdt = app_wdt_add("rx");

    for (;;) {
        transport_uart_wait(&uart, K_MSEC(500));
        link_poll(&link);
        task_wdt_feed(wdt);
    }
}
K_THREAD_DEFINE(rx_tid, 1536, rx_thread, NULL, NULL, NULL, 5, 0, 0);

static void tx_thread(void *p1, void *p2, void *p3) {
    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    k_event_wait(&app_events, APP_EVT_READY, false, K_FOREVER);
    const int wdt = app_wdt_add("tx");

    for (;;) {
        proto_msg_t msg = { .type = PROTO_TELEMETRY };

        if (k_msgq_get(&tx_queue, &msg.telemetry, K_MSEC(500)) == 0) {
            msg.seq = next_seq();
            link_send(&link, &msg);
        }

        task_wdt_feed(wdt);
    }
}
K_THREAD_DEFINE(tx_tid, 1024, tx_thread, NULL, NULL, NULL, 6, 0, 0);

int comm_init(void) {
    const int ret = transport_uart_init(&uart, DEVICE_DT_GET(DT_ALIAS(link_uart)), &transport);

    if (ret != 0) {
        return ret;
    }

    link_init(&link, &transport, on_msg);

    return 0;
}

int comm_ping(void) {
    const proto_msg_t msg = { .type = PROTO_PING, .seq = next_seq() };

    return link_send(&link, &msg);
}

int comm_set_remote_period(uint32_t period_ms) {
    const proto_msg_t msg = {
        .type = PROTO_SET_PERIOD,
        .seq = next_seq(),
        .period_ms = period_ms,
    };

    return link_send(&link, &msg);
}

void comm_stats(uint32_t *ok, uint32_t *crc_errors, uint32_t *dropped) {
    *ok = link.parser.frames_ok;
    *crc_errors = link.parser.crc_errors;
    *dropped = uart.rx_dropped;
}
