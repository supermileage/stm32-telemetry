#ifndef BMS_TASK_H
#define BMS_TASK_H

#include "stm32u5xx_hal.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool active;
    bool failed;
    uint32_t received_frames;
    uint32_t dropped_frames;
    uint32_t invalid_frames;
    uint32_t fifo_lost_events;
    uint32_t receive_errors;
    uint32_t parsed_records;
    uint32_t rejected_records;
} bms_status_t;

/** Call before scheduling, after MX_FDCAN1_Init(). The worker starts CAN reception. */
bool bms_start_task(FDCAN_HandleTypeDef *can);
void bms_get_status(bms_status_t *out);

#ifdef __cplusplus
}
#endif
#endif
