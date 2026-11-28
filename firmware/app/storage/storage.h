/**
 * @file storage.h
 * @brief Mounting and unmounting the SD card from the logger task.
 */

#ifndef STORAGE_H
#define STORAGE_H

#include "ff.h"

/**
 * Mount the card's existing filesystem as FatFs drive 0.
 * Call from the logger task after the scheduler starts.
 * @return FR_OK when the volume is ready to use, or a setup or FatFs error.
 */
FRESULT storage_mount(void);

/**
 * Unmount the card and unregister its driver. Flush and close open files first.
 * You can call this after a failed mount. If cleanup fails, retry before
 * mounting again.
 * @return FR_OK when the drive is detached, or a cleanup error.
 */
FRESULT storage_unmount(void);

#endif
