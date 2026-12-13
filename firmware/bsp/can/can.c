/*
 * can.c
 *
 *  Created on: Dec 12, 2026
 *      Author: Faysal
 */

#include "can.h"

volatile uint32_t hardware_fifo0_lost; /* FDCAN dropped a frame meaning interrupt was too slow */

void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *hfdcan, uint32_t RxFifo0ITs){
	// if a new message has arrived
	if(RxFifo0ITs & FDCAN_IT_RX_FIFO0_NEW_MESSAGE){
		BMS_ISR(hfdcan);
	}

	// message lost
	if(RxFifo0ITs & FDCAN_IT_RX_FIFO0_MESSAGE_LOST){
		hardware_fifo0_lost++;
	}
}

extern FDCAN_HandleTypeDef hfdcan1; // for init

bool fdcan_init(void){
	configASSERT(CAN_RECEIVERS_COUNT <= hfdcan1.Init.StdFiltersNbr && "raise Std Filters Nbr in CubeMX");

	for (size_t i = 0; i < CAN_RECEIVERS_COUNT; ++i) {
		can_receiver_t receiver = can_receivers[i];

		FDCAN_FilterTypeDef filter;
		filter.IdType = FDCAN_STANDARD_ID; //11 bit id
		filter.FilterIndex = i;
		filter.FilterType = FDCAN_FILTER_RANGE;
		filter.FilterID1 = receiver.id_min;
		filter.FilterID2 = receiver.id_max;
		filter.FilterConfig = receiver.FilterConfig;

	    if (HAL_FDCAN_ConfigFilter(&hfdcan1, &filter) != HAL_OK) { return false; }
	}

	//Reject packets that we don't have a filter for
	if (HAL_FDCAN_ConfigGlobalFilter(&hfdcan1, FDCAN_REJECT, FDCAN_REJECT, FDCAN_REJECT_REMOTE, FDCAN_REJECT_REMOTE) != HAL_OK) { return false; }

	if (HAL_FDCAN_Start(&hfdcan1) != HAL_OK) { return false; }

	//get interupt when data arrives or is lost at FIFO0, last param ignored due to other parameters
	if (HAL_FDCAN_ActivateNotification(&hfdcan1,
			FDCAN_IT_RX_FIFO0_NEW_MESSAGE |
			FDCAN_IT_RX_FIFO0_MESSAGE_LOST
			, 0) != HAL_OK){
		return false;
	}

	return true;
}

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
