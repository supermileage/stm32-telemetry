/**
 * @file uart_port.h
 * @author Kevin Ding
 * @brief Buffered UART reception from a running task with interrupts enabled.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** UART port state owned by the BSP. */
typedef struct uart_port uart_port_t;

/** GNSS receive port. */
extern uart_port_t usart3_port;

/** FCC receive port. */
extern uart_port_t lpuart1_port;

/** A received byte and its arrival time. */
typedef struct {
    uint32_t tick_ms; /**< Arrival time from HAL_GetTick(). */
    uint8_t byte; /**< Received byte. */
} uart_rx_byte_t;

/** Snapshot of receive state and counters. */
typedef struct {
    bool active; /**< Reception is running. */
    uint32_t dropped_bytes; /**< Bytes lost because the receive queue was full. */
    uint32_t errors; /**< UART errors and failed attempts to start reception. */
} uart_rx_status_t;

/**
 * Set up the static receive queue before starting tasks.
 * CubeMX must enable RX with 8-bit words, no parity, and FIFO off.
 */
bool uart_port_init(uart_port_t *port);

/**
 * Start reception from the reader task. Enable the UART IRQ at a FreeRTOS-safe priority.
 * @return true if reception is active.
 */
bool uart_port_start_rx(uart_port_t *port);

/**
 * Read up to capacity bytes from the port's reader task.
 * The timeout applies to the first byte. A zero timeout polls the queue.
 * @return Number of bytes read, or zero if no data arrives or the call fails.
 */
size_t uart_port_read(uart_port_t *port, uint8_t *destination, size_t capacity,
                     uint32_t timeout_ms);

/**
 * Read up to capacity timestamped entries from the same reader task.
 * The timeout applies to the first entry. A zero timeout polls the queue.
 * @return Number of entries read, or zero if no data arrives or the call fails.
 */
size_t uart_port_read_timestamped(uart_port_t *port, uart_rx_byte_t *destination,
                                 size_t capacity, uint32_t timeout_ms);

/** Read a consistent snapshot of receive state and counters. */
uart_rx_status_t uart_port_get_rx_status(const uart_port_t *port);

#ifdef __cplusplus
}
#endif
