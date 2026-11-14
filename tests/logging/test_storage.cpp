#include "storage/storage.h"
#include "storage/sd_card.h"
#include "storage/sd_diskio.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/* Replace hardware and FatFs mounting so failures can be tested on a PC. */
static bool configure_ok = true;
static bool register_ok = true;
static bool unregister_ok = true;
static FRESULT mount_result = FR_OK;
static FRESULT detach_result = FR_OK;
static bool driver_linked;
static FATFS *attached_filesystem;
static unsigned int configure_calls;
static unsigned int register_calls;
static unsigned int mount_calls;
static unsigned int detach_calls;
static unsigned int unregister_calls;

bool sd_card_configure(void)
{
    assert(!driver_linked && attached_filesystem == NULL);
    ++configure_calls;
    return configure_ok;
}

bool sd_diskio_register(char path[4])
{
    assert(!driver_linked);
    ++register_calls;
    if (!register_ok) {
        return false;
    }
    memcpy(path, "0:/", 4U);
    driver_linked = true;
    return true;
}

bool sd_diskio_unregister(char path[4])
{
    assert(driver_linked && attached_filesystem == NULL);
    assert(strcmp(path, "0:/") == 0);
    ++unregister_calls;
    if (!unregister_ok) {
        return false;
    }
    driver_linked = false;
    path[0] = '\0';
    return true;
}

FRESULT f_mount(FATFS *filesystem, const TCHAR *path, BYTE option)
{
    assert(driver_linked && strcmp(path, "0:/") == 0);
    if (filesystem != NULL) {
        assert(option == 1U);
        ++mount_calls;
        /* FatFs retains the object even if immediate mounting fails. */
        attached_filesystem = filesystem;
        return mount_result;
    }
    assert(option == 0U);
    ++detach_calls;
    if (detach_result == FR_OK) {
        attached_filesystem = NULL;
    }
    return detach_result;
}

static void reset_test(void)
{
    detach_result = FR_OK;
    unregister_ok = true;
    assert(storage_unmount() == FR_OK);
    assert(!driver_linked && attached_filesystem == NULL);
    configure_ok = true;
    register_ok = true;
    mount_result = FR_OK;
    configure_calls = 0U;
    register_calls = 0U;
    mount_calls = 0U;
    detach_calls = 0U;
    unregister_calls = 0U;
}

static void test_setup_failures(void)
{
    reset_test();
    assert(storage_unmount() == FR_OK);
    assert(detach_calls == 0U && unregister_calls == 0U);

    configure_ok = false;
    assert(storage_mount() == FR_NOT_READY);
    assert(register_calls == 0U && mount_calls == 0U);

    configure_ok = true;
    register_ok = false;
    assert(storage_mount() == FR_NOT_ENABLED);
    assert(mount_calls == 0U);
    assert(storage_unmount() == FR_OK);
    assert(detach_calls == 0U && unregister_calls == 0U);
}

static void test_normal_shutdown(void)
{
    reset_test();
    assert(storage_mount() == FR_OK);
    assert(storage_mount() == FR_OK);
    assert(configure_calls == 1U && register_calls == 1U && mount_calls == 1U);
    assert(storage_unmount() == FR_OK);
    assert(!driver_linked && attached_filesystem == NULL);
    assert(storage_unmount() == FR_OK);
    assert(detach_calls == 1U && unregister_calls == 1U);
}

static void test_mount_failure_cleanup(void)
{
    reset_test();
    mount_result = FR_NO_FILESYSTEM;
    assert(storage_mount() == FR_NO_FILESYSTEM);
    assert(!driver_linked && attached_filesystem == NULL);
    assert(detach_calls == 1U && unregister_calls == 1U);
    assert(storage_unmount() == FR_OK);
    assert(detach_calls == 1U && unregister_calls == 1U);
}

static void test_mount_failure_with_detach_failure(void)
{
    reset_test();
    mount_result = FR_NO_FILESYSTEM;
    detach_result = FR_INT_ERR;
    assert(storage_mount() == FR_NO_FILESYSTEM);
    assert(driver_linked && attached_filesystem != NULL);
    assert(unregister_calls == 0U);
    assert(storage_mount() == FR_NOT_READY);
    assert(configure_calls == 1U && mount_calls == 1U);

    detach_result = FR_OK;
    assert(storage_unmount() == FR_OK);
    assert(!driver_linked && attached_filesystem == NULL);
}

static void test_mount_failure_with_unlink_failure(void)
{
    reset_test();
    mount_result = FR_DISK_ERR;
    unregister_ok = false;
    assert(storage_mount() == FR_DISK_ERR);
    assert(driver_linked && attached_filesystem == NULL);
    assert(unregister_calls == 1U);
    assert(storage_mount() == FR_NOT_READY);
    assert(configure_calls == 1U && mount_calls == 1U);

    unregister_ok = true;
    assert(storage_unmount() == FR_OK);
    assert(!driver_linked);
    assert(unregister_calls == 2U);
}

static void test_shutdown_failures(void)
{
    reset_test();
    assert(storage_mount() == FR_OK);
    detach_result = FR_INT_ERR;
    assert(storage_unmount() == FR_INT_ERR);
    assert(driver_linked && attached_filesystem != NULL);
    assert(unregister_calls == 0U);

    detach_result = FR_OK;
    unregister_ok = false;
    assert(storage_unmount() == FR_INT_ERR);
    assert(driver_linked && attached_filesystem == NULL);
    assert(storage_mount() == FR_NOT_READY);
    assert(configure_calls == 1U);

    unregister_ok = true;
    assert(storage_unmount() == FR_OK);
    assert(!driver_linked);

    /* A complete cleanup must leave no stale driver registration. */
    assert(storage_mount() == FR_OK);
    assert(configure_calls == 2U && register_calls == 2U);
    assert(storage_unmount() == FR_OK);
}

int main(void)
{
    test_setup_failures();
    test_normal_shutdown();
    test_mount_failure_cleanup();
    test_mount_failure_with_detach_failure();
    test_mount_failure_with_unlink_failure();
    test_shutdown_failures();
    puts("Storage tests passed (6 cases).");
    return 0;
}
