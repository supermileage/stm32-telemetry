/**
 * @file spi_bus.c
 * @author Kevin Ding
 * @brief Shared SPI bus access for board devices.
 */

#include "spi_bus.h"
#include "spi.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

struct spi_bus {
    SPI_HandleTypeDef *handle;
    StaticSemaphore_t mutex_storage;
    SemaphoreHandle_t mutex;
};

spi_bus_t spi1_bus = { .handle = &hspi1 };

static bool is_task_context(void)
{
    return __get_IPSR() == 0U && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING;
}

static bool owns_bus(const spi_bus_t *bus)
{
    return is_task_context() && bus != NULL && bus->mutex != NULL &&
           xSemaphoreGetMutexHolder(bus->mutex) == xTaskGetCurrentTaskHandle();
}

bool spi_bus_init(spi_bus_t *bus)
{
    if (bus == NULL || __get_IPSR() != 0U ||
        xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED ||
        HAL_SPI_GetState(bus->handle) != HAL_SPI_STATE_READY ||
        bus->handle->Init.DataSize != SPI_DATASIZE_8BIT ||
        bus->handle->Init.Direction != SPI_DIRECTION_2LINES) {
        return false;
    }

    if (bus->mutex == NULL) {
        bus->mutex = xSemaphoreCreateMutexStatic(&bus->mutex_storage);
    }
    return bus->mutex != NULL;
}

bool spi_bus_acquire(spi_bus_t *bus, uint32_t timeout_ms)
{
    if (!is_task_context() || bus == NULL || bus->mutex == NULL) {
        return false;
    }

    // A non-recursive mutex would make the owner wait on itself.
    return xSemaphoreGetMutexHolder(bus->mutex) != xTaskGetCurrentTaskHandle() &&
           xSemaphoreTake(bus->mutex, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

bool spi_bus_transfer(spi_bus_t *bus, const uint8_t *tx, uint8_t *rx,
                      uint16_t length, uint32_t timeout_ms)
{
    return owns_bus(bus) && tx != NULL && rx != NULL && length != 0U &&
           HAL_SPI_TransmitReceive(bus->handle, tx, rx, length, timeout_ms) == HAL_OK;
}

bool spi_bus_release(spi_bus_t *bus)
{
    return owns_bus(bus) && xSemaphoreGive(bus->mutex) == pdTRUE;
}
