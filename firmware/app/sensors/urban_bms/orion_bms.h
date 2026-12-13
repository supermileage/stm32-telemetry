/*
 * orion_bms.h
 *
 *  Created on: Nov 11, 2026
 *      Author: Faysal
 */

#ifndef SENSORS_ORION_BMS_H_
#define SENSORS_ORION_BMS_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "stm32u5xx_hal.h"
#include "can_common.h"

#define BMS_SOC_SCALING_FACTOR 		2.0f
#define BMS_VOLTAGE_SCALING_FACTOR 	10.0f
#define BMS_CURRENT_SCALING_FACTOR 	10.0f
#define BMS_CELL_SCALING_FACTOR 	1000.0f
#define BMS_PACKET_COUNT			4
// TODO: put in can_common.h
#define CAN_ORIONBMS_MIN			CAN_ORIONBMS_STATUS
#define CAN_ORIONBMS_MAX			CAN_ORIONBMS_TEMP

typedef struct {
    volatile uint32_t incomplete_messages; /* packet sequence check threw away a partial message */
    volatile uint32_t logger_queue_full; /* complete message, but the logger task was behind */
} bms_stats_t;

typedef struct{
	bool discharge_enabled;
	bool charge_enabled;
	uint8_t fault;
} bms_status_t;

typedef struct{
	float state_of_charge;
	float voltage;
	float current;
} bms_pack_t;

typedef struct{
	float voltage_min;
	float voltage_max;
	float voltage_avg;
} bms_cell_t;

typedef struct{
	uint8_t temperature_min;
	uint8_t temperature_max;
	uint8_t temperature_avg;
	uint8_t bms_temperature;
} bms_temperature_t;

typedef struct{
	bms_status_t bms_status;
	bms_pack_t bms_pack;
	bms_cell_t bms_cell;
	bms_temperature_t bms_temperature;
	bms_stats_t bms_stats;
} bms_message_t;

void BMS_ISR(FDCAN_HandleTypeDef *hfdcan);
void bms_log_from_isr(uint32_t message_id, const uint8_t *data, BaseType_t *higher_priority_task_woken);

#ifdef __cplusplus
}
#endif

#endif /* SENSORS_ORION_BMS_H_ */
