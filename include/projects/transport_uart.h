/*
 * @file transport_uart.h
 * @brief transport_t 4 Zephyr uart: isr -> embedkit ringbuf -> thread
 */

#ifndef PARCTICE_TRANSPORT_UART_H
#define PARCTICE_TRANSPORT_UART_H

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include "ringbuf.h"
#include "transport.h"

#define TRANSPORT_UART_RX_SIZE 256U // has 2 be power of 2


/// @brief transport_uart_t is a transport_t over Zephyr uart, using ringbuf for rx
typedef struct {
    const struct device *dev;
    ringbuf_t rx;
    uint8_t rx_storage[TRANSPORT_UART_RX_SIZE];
    struct k_sem rx_ready;
    uint32_t rx_dropped;
} transport_uart_t;

/// @brief returns 0 || neg value
int transport_uart_init(transport_uart_t *uart, const struct device *dev, transport_t *out);

/// @brief sleeps till there is sth 2 read, returns 0 || -EAGAIN on timeout
int transport_uart_wait(transport_uart_t *uart, k_timeout_t timeout);


#endif // PARCTICE_TRANSPORT_UART_H