#include <errno.h>
#include <projects/link.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "rpmsg_platform.h"
#include "transport_rpmsg.h"

static transport_rpmsg_t rpmsg;
static transport_t transport;
static link_t link;
static uint32_t period_ms = 1000;
static uint8_t seq;
static K_SEM_DEFINE(telemetry_due, 0, 1);


// logging module registration
LOG_MODULE_REGISTER(main);

/// @brief  
static void telemetry_timer_handler(struct k_timer *timer) {
    ARG_UNUSED(timer);
    k_sem_give(&telemetry_due);
}

// define a timer 
static K_TIMER_DEFINE(telemetry_timer, telemetry_timer_handler, NULL);

/// @brief set telemetry period and start timer
static int set_period(uint32_t ms) {
    if (ms < 10U || ms > 60000U) {
        return -EINVAL;
    }

    period_ms = ms;
	// start the timer with the new period
    k_timer_start(&telemetry_timer, K_MSEC(ms), K_MSEC(ms));

    return 0;
}

/// @brief handle incoming messages
static void on_msg(link_t *l, const proto_msg_t *msg) {
    proto_msg_t reply = { .seq = msg->seq };

    switch (msg->type) {
        case PROTO_PING:
            reply.type = PROTO_PONG;
            link_send(l, &reply);
            break;
        case PROTO_SET_PERIOD:
            reply.type = PROTO_ACK;
            reply.ack_status = set_period(msg->period_ms);
            LOG_INF("period %u ms: %d", msg->period_ms, reply.ack_status);
            link_send(l, &reply); // send reply back to the sender
            break;
        default:
            break;
    }
}

/// @brief send telemetry data
static void send_telemetry(void) {
    // M7 has no temp sensor here, triangle 20..30 C instead
    const int32_t phase = (int32_t)(seq % 200U);
    const int32_t distance = (phase > 100) ? (phase - 100) : (100 - phase);
    const proto_msg_t msg = {
        .type = PROTO_TELEMETRY,
        .seq = seq,
        .telemetry = {
            .uptime_ms = k_uptime_get_32(), // get the current uptime in milliseconds
            .temp_mc = 20000 + distance * 100,
        },
    };

    seq++;

	// send telem...
    if (link_send(&link, &msg) != 0) {
        LOG_WRN("telemetry lost");
    }
}

int main(void) {
    LOG_INF("waiting 4 linux");

    struct rpmsg_device *dev = rpmsg_platform_init();

    if (dev == NULL) {
        return -EIO;
    }

    const int ret = transport_rpmsg_init(&rpmsg, dev, &transport);

    if (ret != 0) {
        LOG_ERR("endpoint failed: %d", ret);
        
		return ret;
    }

    link_init(&link, &transport, on_msg);
    set_period(period_ms);
    LOG_INF("rpmsg ready");

    // everything in 1 thread -> OpenAMP needs no locks
    for (;;) {
        rpmsg_platform_process(K_MSEC(5));
        link_poll(&link); // used for polling the link 4 incoming messages

		// when rpmsg is read and telemetry is due, send telemetry
        if (transport_rpmsg_ready(&rpmsg) && k_sem_take(&telemetry_due, K_NO_WAIT) == 0) {
            send_telemetry();
        }
    }

    return 0;
}
