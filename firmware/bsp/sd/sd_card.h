/**
 * @file sd_card.h
 * @author Kevin Ding
 * @brief Board setup for the SD card on SPI1.
 */

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /**
     * Connect the SD driver to SPI1. FatFs initializes the card when it mounts.
     * Call from the logger task with all files closed and the card unmounted.
     * SPI1 must use mode 0 at 400 kHz or less.
     * @return true if the connection is ready for FatFs.
     */
    bool sd_card_configure(void);

#ifdef __cplusplus
}
#endif
