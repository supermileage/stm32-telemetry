#include "can_rx.h"

#include "fdcan.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include <string.h>

enum { CAN_RX_QUEUE_DEPTH = 16 };

static QueueHandle_t rx_queue;
static StaticQueue_t rx_queue_control;
static uint8_t rx_queue_storage[CAN_RX_QUEUE_DEPTH * sizeof(can_frame_t)];
/* Watch these in the debugger when checking burst traffic. */
static volatile uint32_t rx_queue_drops;
static volatile uint32_t rx_fifo_overruns;

bool can_rx_start(uint16_t first_id, uint16_t last_id)
{
    if (first_id > last_id || last_id > 0x7FFU ||
        NVIC_GetPriority(FDCAN1_IT0_IRQn) < configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY) {
        return false;
    }

    const FDCAN_FilterTypeDef filter = {
        .IdType = FDCAN_STANDARD_ID,
        .FilterIndex = 0,
        .FilterType = FDCAN_FILTER_RANGE,
        .FilterConfig = FDCAN_FILTER_TO_RXFIFO0,
        .FilterID1 = first_id,
        .FilterID2 = last_id,
    };
    if (HAL_FDCAN_ConfigFilter(&hfdcan1, &filter) != HAL_OK ||
        HAL_FDCAN_ConfigGlobalFilter(&hfdcan1, FDCAN_REJECT, FDCAN_REJECT,
                                    FDCAN_REJECT_REMOTE, FDCAN_REJECT_REMOTE) != HAL_OK) {
        return false;
    }

    rx_queue = xQueueCreateStatic(CAN_RX_QUEUE_DEPTH, sizeof(can_frame_t),
                                  rx_queue_storage, &rx_queue_control);
    const uint32_t events = FDCAN_IT_RX_FIFO0_NEW_MESSAGE | FDCAN_IT_RX_FIFO0_MESSAGE_LOST;
    if (rx_queue == NULL || HAL_FDCAN_ActivateNotification(&hfdcan1, events, 0) != HAL_OK) {
        return false;
    }
    if (HAL_FDCAN_Start(&hfdcan1) != HAL_OK) {
        (void)HAL_FDCAN_DeactivateNotification(&hfdcan1, events);
        return false;
    }
    return true;
}

void can_rx_wait(can_frame_t *frame)
{
    (void)xQueueReceive(rx_queue, frame, portMAX_DELAY);
}

void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *fdcan, uint32_t events)
{
    if (fdcan != &hfdcan1) {
        return;
    }
    if ((events & FDCAN_IT_RX_FIFO0_MESSAGE_LOST) != 0U) {
        ++rx_fifo_overruns;
    }

    BaseType_t higher_priority_task_woken = pdFALSE;
    // Drain the frames already pending. A later arrival can pend another interrupt.
    uint32_t pending = HAL_FDCAN_GetRxFifoFillLevel(fdcan, FDCAN_RX_FIFO0);
    while (pending > 0U) {
        --pending;
        FDCAN_RxHeaderTypeDef header;
        // HAL copies according to the DLC, which can encode up to 64 bytes.
        uint8_t payload[64];
        if (HAL_FDCAN_GetRxMessage(fdcan, FDCAN_RX_FIFO0, &header, payload) != HAL_OK) {
            break;
        }

        can_frame_t frame = {0};
        if (header.IdType != FDCAN_STANDARD_ID || header.RxFrameType != FDCAN_DATA_FRAME ||
            header.FDFormat != FDCAN_CLASSIC_CAN || header.DataLength > FDCAN_DLC_BYTES_8) {
            continue;
        }
        frame.id = (uint16_t)header.Identifier;
        frame.length = (uint8_t)header.DataLength;
        memcpy(frame.data, payload, frame.length);
        if (xQueueSendFromISR(rx_queue, &frame, &higher_priority_task_woken) != pdPASS) {
            ++rx_queue_drops;
        }
    }
    portYIELD_FROM_ISR(higher_priority_task_woken);
}
