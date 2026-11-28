/**
 * @file sd_spi_port.h
 * @author Kevin Ding
 * @brief SD card access over the shared SPI1 bus.
 */

#pragma once

#include "SD_reader.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// The FatFs adapter uses this port from the logger task.

/**
 * Take the SPI1 bus for one operation, with the card's chip select high.
 * Call sd_card_configure() first. After a successful begin, call
 * sd_spi_port_end() even if the card operation fails.
 * @return Card handle valid until sd_spi_port_end(), or NULL if begin fails.
 */
SD_Card *sd_spi_port_begin(void);

/**
 * Deselect the card and release SPI1.
 * @return true if SPI1 was released and the transfers succeeded.
 */
bool sd_spi_port_end(void);

/**
 * Read the card's cached status.
 * @return true if the card is initialized and the port has no recorded SPI error.
 */
bool sd_spi_port_is_ready(void);

#ifdef __cplusplus
}
#endif
