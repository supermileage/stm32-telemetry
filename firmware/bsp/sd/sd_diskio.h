/**
 * @file sd_diskio.h
 * @author Kevin Ding
 * @brief FatFs drive registration for the SD card.
 */

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Register the SD card as FatFs drive 0. Set up SPI first, then mount the
 * volume after registration succeeds.
 * @param path Four-byte buffer that receives `0:/` on success.
 * @return true if FatFs registered the drive.
 */
bool sd_diskio_register(char path[4]);

/**
 * Remove the SD drive from FatFs after closing files and unmounting the volume.
 * @param path Drive path from sd_diskio_register(). It is cleared on success.
 * @return true if FatFs removed the drive.
 */
bool sd_diskio_unregister(char path[4]);

#ifdef __cplusplus
}
#endif
