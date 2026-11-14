#include "current_task.h"
#include "current_protocol.h"
#include "logging/logger.h"
#include "spi/spi_bus.h"
#include "task.h"

enum { CURRENT_STACK_DEPTH = 512 };
static spi_bus_t bus;
static spi_device_t device;
static StaticTask_t task_control;
static StackType_t task_stack[CURRENT_STACK_DEPTH];
static TaskHandle_t task_handle;
static TickType_t poll_ticks;
static current_status_t status;

static void current_task(void *argument)
{
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();
    taskENTER_CRITICAL();
    status.active = true;
    taskEXIT_CRITICAL();

    for (;;) {
        /* A master must transmit dummy bytes to generate receive clocks. */
        const uint8_t tx[CURRENT_FRAME_SIZE] = {0};
        uint8_t rx[CURRENT_FRAME_SIZE] = {0};
        bool transferred = false;
        log_record_t record = {0};
        record.source = LOG_SOURCE_CURRENT;

        if (spi_begin(&device, pdMS_TO_TICKS(CURRENT_TRANSFER_TIMEOUT_MS))) {
            transferred = spi_transfer(&device, tx, rx, CURRENT_FRAME_SIZE,
                                       CURRENT_TRANSFER_TIMEOUT_MS);
            /* Always release CS and the mutex, including on a HAL timeout. */
            spi_end(&device);
        }
        /* Reception time, not the time the remote INA228 took its measurement. */
        record.timestamp = sample_clock_now();
        current_frame_result_t result = transferred ?
            current_decode_frame(rx, sizeof(rx), &record.data.current) : CURRENT_FRAME_INVALID;
        bool accepted = result == CURRENT_FRAME_VALID && logger_submit(&record);

        taskENTER_CRITICAL();
        if (!transferred) {
            ++status.transfer_errors;
        } else if (result == CURRENT_FRAME_INVALID) {
            ++status.invalid_frames;
        } else if (result == CURRENT_FRAME_UNAVAILABLE) {
            ++status.unavailable_readings;
        } else {
            ++status.valid_readings;
            if (!accepted) { ++status.rejected_records; }
        }
        taskEXIT_CRITICAL();

        /* Delay relative to the previous deadline, rather than the read's end. */
        vTaskDelayUntil(&last_wake, poll_ticks);
    }
}

bool current_start_task(SPI_HandleTypeDef *spi, GPIO_TypeDef *cs_port,
                        uint16_t cs_pin, uint32_t interval_ms)
{
    if (task_handle != NULL || spi == NULL || cs_port == NULL || cs_pin == 0U ||
        (cs_pin & (cs_pin - 1U)) != 0U || interval_ms < CURRENT_TRANSFER_TIMEOUT_MS * 2U ||
        spi->Init.Mode != SPI_MODE_MASTER || spi->Init.Direction != SPI_DIRECTION_2LINES ||
        spi->Init.DataSize != SPI_DATASIZE_8BIT || spi->Init.FirstBit != SPI_FIRSTBIT_MSB ||
        spi->Init.CLKPolarity != SPI_POLARITY_LOW || spi->Init.CLKPhase != SPI_PHASE_1EDGE ||
        spi->Init.NSS != SPI_NSS_SOFT || spi->Init.TIMode != SPI_TIMODE_DISABLE ||
        spi->Init.CRCCalculation != SPI_CRCCALCULATION_DISABLE) {
        return false;
    }
    poll_ticks = pdMS_TO_TICKS(interval_ms);
    if (poll_ticks == 0U || !spi_bus_init(&bus, spi)) {
        status.failed = true;
        return false;
    }
    device = (spi_device_t){&bus, cs_port, cs_pin};
    task_handle = xTaskCreateStatic(current_task, "current", CURRENT_STACK_DEPTH, NULL,
                                   tskIDLE_PRIORITY + 1U, task_stack, &task_control);
    status.failed = task_handle == NULL;
    return task_handle != NULL;
}

void current_get_status(current_status_t *out)
{
    if (out == NULL) { return; }
    taskENTER_CRITICAL();
    *out = status;
    taskEXIT_CRITICAL();
}
