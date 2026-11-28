#include "storage.h"

/* FatFs keeps a pointer to this object until unmount, so it must be static. */
static FATFS filesystem;

/* The SD driver (bsp/sd/sd_spi.c) is FatFs's only drive, number 0. */
static const char drive_path[] = "0:";

FRESULT storage_mount(void)
{
    /* opt = 1 mounts now, so FatFs calls disk_initialize() and reports errors here. */
    return f_mount(&filesystem, drive_path, 1U);
}

FRESULT storage_unmount(void)
{
    /* Detach FatFs. The logger must close its files first to save data. */
    return f_mount(nullptr, drive_path, 0U);
}
