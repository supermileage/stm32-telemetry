#include "bms_task.h"
#include "orion_bms.h"
#include "can_common.h"
#include "logging/logger.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include <string.h>

enum { BMS_QUEUE_DEPTH = 32, BMS_STACK_DEPTH = 512 };

typedef struct {
    sample_timestamp_t timestamp;
    uint32_t can_id;
    uint8_t length;
    uint8_t data[8];
} bms_frame_t;

static FDCAN_HandleTypeDef *bms_can;
static StaticQueue_t queue_control;
static uint8_t queue_storage[BMS_QUEUE_DEPTH * sizeof(bms_frame_t)];
static QueueHandle_t frames;
static StaticTask_t task_control;
static StackType_t task_stack[BMS_STACK_DEPTH];
static TaskHandle_t task_handle;
/* ISR updates are serialized; task accesses mask the priority-5 CAN interrupt. */
static volatile bms_status_t status;

static void bms_task(void *argument)
{
    (void)argument;
    FDCAN_FilterTypeDef filter = {0};
    filter.IdType = FDCAN_STANDARD_ID;
    filter.FilterIndex = 0U;
    filter.FilterType = FDCAN_FILTER_RANGE;
    filter.FilterID1 = CAN_ORIONBMS_STATUS;
    filter.FilterID2 = CAN_ORIONBMS_TEMP;
    filter.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;

    const uint32_t notifications = FDCAN_IT_RX_FIFO0_NEW_MESSAGE | FDCAN_IT_RX_FIFO0_MESSAGE_LOST;
    if (HAL_FDCAN_ConfigFilter(bms_can, &filter) != HAL_OK ||
        HAL_FDCAN_ConfigGlobalFilter(bms_can, FDCAN_REJECT, FDCAN_REJECT,
                                    FDCAN_REJECT_REMOTE, FDCAN_REJECT_REMOTE) != HAL_OK ||
        HAL_FDCAN_Start(bms_can) != HAL_OK ||
        HAL_FDCAN_ActivateNotification(bms_can, notifications, 0U) != HAL_OK) {
        (void)HAL_FDCAN_Stop(bms_can);
        taskENTER_CRITICAL();
        status.failed = true;
        taskEXIT_CRITICAL();
        for (;;) { vTaskSuspend(NULL); }
    }
    taskENTER_CRITICAL();
    status.active = true;
    taskEXIT_CRITICAL();

    for (;;) {
        bms_frame_t frame;
        if (xQueueReceive(frames, &frame, portMAX_DELAY) != pdPASS) {
            continue;
        }
        log_record_t record = {0};
        if (!orion_bms_decode(frame.can_id, frame.data, frame.length, &record.data.bms)) {
            taskENTER_CRITICAL();
            ++status.invalid_frames;
            taskEXIT_CRITICAL();
            continue;
        }
        record.source = LOG_SOURCE_BMS;
        record.timestamp = frame.timestamp;
        bool accepted = logger_submit(&record);
        taskENTER_CRITICAL();
        ++status.parsed_records;
        if (!accepted) { ++status.rejected_records; }
        taskEXIT_CRITICAL();
    }
}

bool bms_start_task(FDCAN_HandleTypeDef *can)
{
    if (can == NULL || task_handle != NULL || bms_can != NULL) { return false; }
    bms_can = can;
    frames = xQueueCreateStatic(BMS_QUEUE_DEPTH, sizeof(bms_frame_t), queue_storage, &queue_control);
    if (frames != NULL) {
        task_handle = xTaskCreateStatic(bms_task, "bms", BMS_STACK_DEPTH, NULL,
                                       tskIDLE_PRIORITY + 2U, task_stack, &task_control);
    }
    status.failed = task_handle == NULL;
    return !status.failed;
}

void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *can, uint32_t interrupts)
{
    if (can != bms_can || frames == NULL) { return; }
    if ((interrupts & FDCAN_IT_RX_FIFO0_MESSAGE_LOST) != 0U) { ++status.fifo_lost_events; }
    if ((interrupts & FDCAN_IT_RX_FIFO0_NEW_MESSAGE) == 0U) { return; }

    BaseType_t woken = pdFALSE;
    /* Bound this interrupt to the frames already pending, even under continuous traffic. */
    uint32_t pending = HAL_FDCAN_GetRxFifoFillLevel(can, FDCAN_RX_FIFO0);
    while (pending-- != 0U) {
        FDCAN_RxHeaderTypeDef header;
        bms_frame_t frame = {0};
        /* HAL copies the payload before we can validate its DLC. */
        uint8_t payload[64];
        if (HAL_FDCAN_GetRxMessage(can, FDCAN_RX_FIFO0, &header, payload) != HAL_OK) {
            ++status.receive_errors;
            break;
        }
        ++status.received_frames;
        if (header.IdType != FDCAN_STANDARD_ID || header.RxFrameType != FDCAN_DATA_FRAME ||
            header.FDFormat != FDCAN_CLASSIC_CAN ||
            header.DataLength > FDCAN_DLC_BYTES_8 ||
            header.Identifier < CAN_ORIONBMS_STATUS || header.Identifier > CAN_ORIONBMS_TEMP) {
            ++status.invalid_frames;
            continue;
        }
        frame.can_id = header.Identifier;
        /* This project's U5 HAL returns the unshifted DLC (0..8 for classic CAN). */
        frame.length = (uint8_t)header.DataLength;
        memcpy(frame.data, payload, frame.length);
        frame.timestamp = sample_clock_now();
        if (xQueueSendFromISR(frames, &frame, &woken) != pdPASS) { ++status.dropped_frames; }
    }
    portYIELD_FROM_ISR(woken);
}

void bms_get_status(bms_status_t *out)
{
    if (out == NULL) { return; }
    taskENTER_CRITICAL();
    out->active = status.active;
    out->failed = status.failed;
    out->received_frames = status.received_frames;
    out->dropped_frames = status.dropped_frames;
    out->invalid_frames = status.invalid_frames;
    out->fifo_lost_events = status.fifo_lost_events;
    out->receive_errors = status.receive_errors;
    out->parsed_records = status.parsed_records;
    out->rejected_records = status.rejected_records;
    taskEXIT_CRITICAL();
}
