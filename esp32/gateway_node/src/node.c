/*
boot
  ├── K_THREAD_DEFINE → node_thread startuje, blokuje na k_sem_take
  └── main() → node_init()
                  ├── transport_uart_init()  (UART z device tree)
                  ├── link_init()            (link layer + callback)
                  └── k_sem_give()           → budzi node_thread

node_thread (pętla główna):
  for(;;) {
      transport_uart_wait()   ← blokuje na UART (IRQ / poll)
      link_poll()             ← parsuje pakiety, wywołuje on_msg()
  }

on_msg() (callback z kontekstu UART):
  ├── PING      → odpisuje PONG
  ├── TELEMETRY → k_msgq_put (drop-oldest jeśli pełna)
  └── ACK       → log
*/

#include "app.h"
#include <projects/link.h>
#include <projects/transport_uart.h>
#include <zephyr/logging/log.h>

// register logging module for node.c with the log level defined in the cfg
LOG_MODULE_REGISTER(node, CONFIG_APP_LOG_LEVEL);

static transport_uart_t uart; // transport instance 4 uart
static transport_t transport; // transport instance 4 link layer
static link_t link; // link layer instance
static atomic_t seq; // atomic variable for sequence number
static K_SEM_DEFINE(node_ready, 0, 1); // semaphore to signal that node is read, 0 initial count, 1 max count

// @brief callback func to handle incoming messages 4m link layer
static void on_msg(link_t *l, const proto_msg_t *msg) {
    proto_telemetry_t dropped; // variable to hold dropped telemetry data
    proto_msg_t reply = { .type = PROTO_PONG, .seq = msg->seq }; // prepare reply msg w/ same seq as received msg

    switch (msg->type) {
        case PROTO_PING:
            link_send(l, &reply); // send reply msg back to sender
            break;
        case PROTO_TELEMETRY:
            while (k_msgq_put(&telemetry_queue, &msg->telemetry, K_NO_WAIT) != 0) { // try 2 put telemetry data into queue
                k_msgq_get(&telemetry_queue, &dropped, K_NO_WAIT); // drop oldest telemetry data if queue is full
            }
            break;
        case PROTO_ACK:
            LOG_INF("node ack seq=%u status=%d", msg->seq, msg->ack_status); // log ack msg received from sender
            break;
        default:
            break;
    }
}

static void node_thread(void *p1, void *p2, void *p3) {
    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    k_sem_take(&node_ready, K_FOREVER); // wait for node to be ready, after this line node_ready semaphore is taken

    for (;;) {
        transport_uart_wait(&uart, K_FOREVER); // wait 4 data 2 be available on uart
        link_poll(&link); // poll link layer 4 incoming messages
    }
}

K_THREAD_DEFINE(node_tid, 2048, node_thread, NULL, NULL, NULL, 5, 0, 0); // define thread 4 node, w/ stack size of 2048 bytes, priority 5 & no options

int node_init(void) {
    const int ret = transport_uart_init(&uart, DEVICE_DT_GET(DT_ALIAS(link_uart)), &transport); // init uart transport layer

    if (ret != 0) {
        return ret; // return error code if uart transport layer init fails
    }

    link_init(&link, &transport, on_msg); // init link layer w/ transport layer & callback func 4 incoming messages
    k_sem_give(&node_ready); // signal that node is ready by giving semaphore

    return 0;
}

int node_set_period(uint32_t period_ms) {
    const proto_msg_t msg = {
        .type = PROTO_SET_PERIOD, // set msg type 2 set period
        .seq = (uint8_t)atomic_inc(&seq), // increment sequence number atomically & assign to msg seq
        .period_ms = period_ms, // set period in msg
    };

    return link_send(&link, &msg); // send msg 2 link layer
}