/**
 * @file spi_bus.h
 * @author Kevin Ding
 * @brief Shared SPI bus access for board devices.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** SPI bus state owned by the BSP. */
typedef struct spi_bus spi_bus_t;

/** Shared SPI1 bus. */
extern spi_bus_t spi1_bus;

/** Set up the bus mutex after CubeMX initialization and before starting tasks. */
bool spi_bus_init(spi_bus_t *bus);

/**
 * Acquire the bus from a running task before selecting the device.
 * A zero timeout tries once.
 * @return true if the task acquired the bus.
 */
bool spi_bus_acquire(spi_bus_t *bus, uint32_t timeout_ms);

/**
 * Exchange bytes while holding the bus. Both buffers must hold length bytes.
 * @return true if the transfer succeeded.
 */
bool spi_bus_transfer(spi_bus_t *bus, const uint8_t *tx, uint8_t *rx,
                      uint16_t length, uint32_t timeout_ms);

/**
 * Release the bus from the task that acquired it. Deselect the device first,
 * even after a transfer error.
 * @return true if the bus was released.
 */
bool spi_bus_release(spi_bus_t *bus);

#ifdef __cplusplus
}
#endif
