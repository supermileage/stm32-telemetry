/*
 * orion_bms.c
 *
 *  Created on: Nov 11, 2026
 *      Author: Faysal
 */

#include "orion_bms.h"

#include "can/can_rx.h"
#include "can_common.h"
#include "logging/logger.h"
#include "utils.h"

#include "FreeRTOS.h"
#include "task.h"

enum { BMS_STACK_DEPTH = 256 };

static StackType_t task_stack[BMS_STACK_DEPTH];
static StaticTask_t task_control;
static TaskHandle_t task_handle;

// Faults are prioritized from left to right, most significant bit to least significant
// and numbered from 1 (highest) to 19 (lowest).  Please refer to notion for more info
static uint8_t parse_fault(const uint8_t data[]) {
	uint8_t fault = 1;
	for (int i = 1; i < 4; i++) {
		uint8_t currentByte = data[i];

		int bitCount = 8;
		if (i == 3)
			bitCount = 3;

		for (int j = 0; j < bitCount; j++) {
			if (currentByte & (1 << (bitCount - j - 1))) {
				return fault > 5 ? fault + 2 : fault;
			}
			fault++;
		}
	}
	return 0;
}

static bool decode(const can_frame_t *frame, log_record_t *record)
{
    const uint8_t *data = frame->data;
    switch (frame->id) {
    case CAN_ORIONBMS_STATUS:
        if (frame->length < 4U) {
            return false;
        }
        record->source = LOG_SOURCE_BMS_STATUS;
        record->data.bms_status = (bms_status_t){
            .discharge_enabled = (data[0] & 0x01U) != 0U,
            .charge_enabled = (data[0] & 0x02U) != 0U,
            .fault = parse_fault(data),
        };
        return true;

    case CAN_ORIONBMS_PACK:
        if (frame->length < 5U) {
            return false;
        }
        record->source = LOG_SOURCE_BMS_PACK;
        record->data.bms_pack = (bms_pack_t){
            .state_of_charge = data[4] / BMS_SOC_SCALING_FACTOR,
            .voltage = bytes_to_u16_be(&data[0]) / BMS_VOLTAGE_SCALING_FACTOR,
            .current = bytes_to_u16_be(&data[2]) / BMS_CURRENT_SCALING_FACTOR,
        };
        return true;

    case CAN_ORIONBMS_CELL:
        if (frame->length < 6U) {
            return false;
        }
        record->source = LOG_SOURCE_BMS_CELL;
        record->data.bms_cell = (bms_cell_t){
            .voltage_min = bytes_to_u16_be(&data[0]) / BMS_CELL_SCALING_FACTOR,
            .voltage_max = bytes_to_u16_be(&data[2]) / BMS_CELL_SCALING_FACTOR,
            .voltage_avg = bytes_to_u16_be(&data[4]) / BMS_CELL_SCALING_FACTOR,
        };
        return true;

    case CAN_ORIONBMS_TEMP:
        if (frame->length < 4U) {
            return false;
        }
        record->source = LOG_SOURCE_BMS_TEMPERATURE;
        record->data.bms_temperature = (bms_temperature_t){
            .temperature_min = data[0],
            .temperature_max = data[1],
            .temperature_avg = data[2],
            .bms_temperature = data[3],
        };
        return true;

    default:
        return false;
    }
}

static void bms_task(void *parameters)
{
    (void)parameters;
    const bool started = can_rx_start(CAN_ORIONBMS_STATUS, CAN_ORIONBMS_TEMP);
    configASSERT(started);
    if (!started) {
        vTaskDelete(NULL);
        return;
    }

    for (;;) {
        can_frame_t frame;
        can_rx_wait(&frame);
        log_record_t record = {0};
        if (decode(&frame, &record)) {
            record.timestamp = sample_clock_now();
            (void)logger_submit(&record);
        }
    }
}

bool orion_bms_start_task(void)
{
    if (task_handle == NULL) {
        task_handle = xTaskCreateStatic(bms_task, "orion_bms", BMS_STACK_DEPTH, NULL,
                                      tskIDLE_PRIORITY + 1U, task_stack, &task_control);
    }
    return task_handle != NULL;
}
