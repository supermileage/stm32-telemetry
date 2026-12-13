/*
 * exti.c
 *
 *  Created on: Oct 12, 2026
 *      Author: Faysal
 *
 *  Callback for interrupts
 */

#include "main.h"

#include "imu/imu_task.h"
#include "urban_bms/orion_bms.h"

void HAL_GPIO_EXTI_Rising_Callback(uint16_t pin) {
	if (pin == Mems_ISM330DLC_INT1_Pin) {
		IMU_INT1_from_ISR();
	}
}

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
