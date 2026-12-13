/*
 * orion_bms.c
 *
 *  Created on: Nov 11, 2026
 *      Author: Faysal
 */

#include "orion_bms.h"

#include "utils.h"
#include <stdio.h>
#include <stdbool.h>
#include "logging/logger.h"

#include "FreeRTOS.h"
#include "task.h"

//FDCAN_TxHeaderTypeDef TxHeader;
//uint8_t TxData[8] = { 0 }; //init all to 0
/* Currently unused, not transmitting anything
//configure TxHeader
TxHeader.Identifier = 0x1; //id of message
TxHeader.IdType = FDCAN_STANDARD_ID;
TxHeader.DataLength = FDCAN_DLC_BYTES_8; //MUST be <= 8 to comply with classic CAN
TxHeader.ErrorStateIndicator = FDCAN_ESI_ACTIVE; //no error yet
TxHeader.BitRateSwitch = FDCAN_BRS_OFF; //classic CAN does not support BRS
TxHeader.FDFormat = FDCAN_CLASSIC_CAN;
TxHeader.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
TxHeader.MessageMarker = 0; //this setting's value is irrelevant due to above line*/

bms_stats_t bms_stats;

extern FDCAN_HandleTypeDef hfdcan1; // for init, temp
//static TaskHandle_t BMS_task_handle = NULL; //for the ISR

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

void decode_bms_status(bms_message_t *bms_message, const uint8_t *data) {
	uint8_t status = data[0];
	bms_message->bms_status = (bms_status_t){
        .discharge_enabled = (status & 0x01U),
        .charge_enabled = (status & 0x02U),
        .fault = parse_fault(data),
	};
}

void decode_bms_pack(bms_message_t *bms_message, const uint8_t *data) {
	bms_message->bms_pack = (bms_pack_t){
        .state_of_charge = data[4] / BMS_SOC_SCALING_FACTOR,
        .voltage = bytes_to_u16_be(&data[0]) / BMS_VOLTAGE_SCALING_FACTOR,
        .current = bytes_to_u16_be(&data[2]) / BMS_CURRENT_SCALING_FACTOR,
    };
}

void decode_bms_cell(bms_message_t *bms_message, const uint8_t *data) {
	bms_message->bms_cell = (bms_cell_t){
        .voltage_min = bytes_to_u16_be(&data[0]) / BMS_CELL_SCALING_FACTOR,
        .voltage_max = bytes_to_u16_be(&data[2]) / BMS_CELL_SCALING_FACTOR,
        .voltage_avg = bytes_to_u16_be(&data[4]) / BMS_CELL_SCALING_FACTOR,
    };
}

void decode_bms_temperature(bms_message_t *bms_message, const uint8_t *data) {
	bms_message->bms_temperature = (bms_temperature_t){
        .temperature_min = data[0],
        .temperature_max = data[1],
        .temperature_avg = data[2],
        .bms_temperature = data[3],
    };
}

// packet = 1 message from bms like status
// message = the 4 assembled packets
void bms_log_from_isr(uint32_t message_id, const uint8_t *data, BaseType_t *higher_priority_task_woken){
	static bms_message_t bms_message;
	static uint8_t expected_packet_index = BMS_PACKET_COUNT; // make it invalid at the start
	static log_record_t record = (log_record_t) {.source = LOG_SOURCE_BMS};

	uint8_t message_index = message_id - CAN_ORIONBMS_MIN;

	// enforce packet order status -> pack -> cell -> temp or else discard
	if (message_index == 0){
		// reset message
		expected_packet_index = 0;
		record.timestamp = sample_clock_now(); // timestamp = when first packet received, arbitrary decision
	}else if (message_index != expected_packet_index) {
		if (expected_packet_index != BMS_PACKET_COUNT) { // if became invalid on this check (only count messages)
			bms_stats.incomplete_messages++;
		}
		expected_packet_index = BMS_PACKET_COUNT; // ensure invalid until next first packet
		return;
	}

	// here if message_index lines up with expected
	expected_packet_index++;

	switch (message_id) {
		case CAN_ORIONBMS_STATUS:
			decode_bms_status(&bms_message, data);
			break;
		case CAN_ORIONBMS_PACK:
			decode_bms_pack(&bms_message, data);
			break;
		case CAN_ORIONBMS_CELL:
			decode_bms_cell(&bms_message, data);
			break;
		case CAN_ORIONBMS_TEMP:
			decode_bms_temperature(&bms_message, data);
			break;
	}

	// message fully built, log it
	if (expected_packet_index == BMS_PACKET_COUNT) {
		bms_message.bms_stats = bms_stats; // update stats to newest values
		record.data.bms = bms_message;
		if(!logger_submit_from_isr(&record, higher_priority_task_woken)) {
			bms_stats.logger_queue_full++;
		}
	}

}

bool orion_bms_fdcan_setup(void){
	FDCAN_FilterTypeDef filter;
	filter.IdType = FDCAN_STANDARD_ID; //11 bit id
	filter.FilterIndex = 0; //init the first filter
	//filter for all BMS data
	filter.FilterType = FDCAN_FILTER_RANGE;
	filter.FilterID1 = CAN_ORIONBMS_STATUS; //BMS_ID_MINIMUM
	filter.FilterID2 = CAN_ORIONBMS_TEMP; //BMS_ID_MAXIMUM
	filter.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;

    if (HAL_FDCAN_ConfigFilter(&hfdcan1, &filter) != HAL_OK) { return false; }

	HAL_FDCAN_Start(&hfdcan1);

	//get interupt when data arrives or is lost at FIFO0, last param ignored due to other parameters
	HAL_FDCAN_ActivateNotification(&hfdcan1,
			FDCAN_IT_RX_FIFO0_NEW_MESSAGE |
			FDCAN_IT_RX_FIFO0_MESSAGE_LOST
			, 0);

	return true;
}

void BMS_ISR(FDCAN_HandleTypeDef *hfdcan) {
	FDCAN_RxHeaderTypeDef RxHeader;
	uint8_t RxData[8];

	BaseType_t higher_priority_waken = pdFALSE;
	while(HAL_FDCAN_GetRxFifoFillLevel(hfdcan, FDCAN_RX_FIFO0) > 0){
		if (HAL_FDCAN_GetRxMessage(hfdcan, FDCAN_RX_FIFO0, &RxHeader, RxData) == HAL_OK){
			bms_log_from_isr(RxHeader.Identifier, RxData, &higher_priority_waken);
		}
	}

	portYIELD_FROM_ISR(higher_priority_waken);
}

//void orion_bms_start_task(void){
//	configASSERT(orion_bms_fdcan_setup() == true);
//	BaseType_t xStatus = xTaskCreate(bms_log, "Log orion bms", 256, NULL, tskIDLE_PRIORITY + 1U, &BMS_task_handle);
//	configASSERT(xStatus == pdPASS);
//}
