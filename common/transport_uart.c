#include <projects/transport_uart.h>
#include <zephyr/drivers/uart.h>
#include <errno.h>


/// @brief only producer of rx ringbuf (runs in isr)
static void uart_isr(const struct device *dev, void *user) {
    transport_uart_t *uart = user;
    uint8_t buf[16];
    bool received = false;

    // uart_irq_update checks if interrupt status has changed & updates 
    // the internal state of the UART driver. uart_irq_rx_ready checks if there is data available to read in the RX FIFO
    while (uart_irq_update(dev) && uart_irq_rx_ready(dev)) {
        const int count = uart_fifo_read(dev, buf, sizeof(buf)); // how many bytes were read from the UART FIFO into buf

        if (count <= 0) {
            break;
        }

        for (int i = 0; i < count; i++) {
            // ringbuf_push attempts to push a byte into the ring buffer; if it fails (buffer full), increment rx_dropped counter
            if (!ringbuf_push(&uart->rx, buf[i])) {
                uart->rx_dropped++;
            }
        }

        received = true;
    }

    if (received) {
        k_sem_give(&uart->rx_ready); // signal that data is available in the ring buffer
    }
}

/// @brief writes bytes to the uart, blocking
static int uart_write(void *ctx, const uint8_t *data, size_t len) {
    transport_uart_t *uart = ctx; // cast context to transport_uart_t

    for (size_t i = 0; i < len; i++) {
        uart_poll_out(uart->dev, data[i]); // write each byte to the UART device
    }

    return (int)len; // return number of bytes written    
}

/// @brief only consumer of rx ringbuf
static int uart_read(void *ctx, uint8_t *buf, size_t len) {
    transport_uart_t *uart = ctx; // cast context to transport_uart_t
    size_t count = 0U;

    while (count < len && ringbuf_pop(&uart->rx, &buf[count])) { // pop bytes from ring buffer into buf until len is reached or buffer is empty
        count++;
    }

    return (int)count;
}

/// @brief initialize transport_uart_t structure and set up UART device
int transport_uart_init(transport_uart_t *uart, const struct device *dev, transport_t *out) {
    if (!device_is_ready(dev)) {
        return -ENODEV; // return error if device is not ready
    }

    uart->dev = dev; // set UART device
    uart->rx_dropped = 0U; // initialize dropped byte counter
    k_sem_init(&uart->rx_ready, 0, 1); // initialize semaphore
    ringbuf_init(&uart->rx, uart->rx_storage, sizeof(uart->rx_storage)); // initialize ring buffer for RX
    out->write = uart_write; // set write function pointer
    out->read = uart_read; // set read function pointer
    out->ctx = uart; // set context 2 transport_uart_t structure
    const int ret = uart_irq_callback_user_data_set(dev, uart_isr, uart); // set UART interrupt callback

    if (ret != 0) {
        return ret; // return error if callback setup fails
    }

    uart_irq_rx_enable(dev); // enable UART RX interrupts

    return 0;
}

/// @brief sleeps till isr got sth, returns 0 or -EAGAIN on timeout
int transport_uart_wait(transport_uart_t *uart, k_timeout_t timeout) {
    return k_sem_take(&uart->rx_ready, timeout); // wait 4 semaphore 2 be available
}
