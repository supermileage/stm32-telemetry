/*
 * imu_task.c
 *
 *  Created on: Oct 12, 2026
 *      Author: Faysal
 */

#include "ism330dhcx.h"
#include "FreeRTOS.h"
#include "task.h"

void IMU_task(void *parameters) {
	imu_t imu = {
			.i2c_bus = &i2c2_bus,
			.i2c_errors = 0
	};

	IMU_init(&imu);
	uint8_t consecutive_empty_reads = 0; //how many reads in a row resulted in no data

	for (;;) {
		// The IMU interrupt pin is configured as a plain input.
		vTaskDelay(pdMS_TO_TICKS(100));

		//if not reading any data multiple times in a row then IMU might've lost power or reset, init it again
		uint16_t words_read = IMU_drain_fifo(&imu);
		if(words_read > 0) { consecutive_empty_reads = 0; }
		else if(++consecutive_empty_reads >= 5){
			uint8_t ODR_XL;
			if (i2c_read(imu.i2c_bus, IMU_ADDRESS, 0x10, &ODR_XL, 1) == HAL_OK &&
			    ODR_XL != 0b01001000) {
				IMU_init(&imu);
			}
			consecutive_empty_reads = 0;
		}

		IMU_log_clock_pair(&imu);
	}
}

void IMU_start_task(){
	xTaskCreate(IMU_task, "IMU init + drain + log", 512, NULL, tskIDLE_PRIORITY + 1U, NULL); //make higher priority than SD card, and SD card buffer large enough to not overflow
}
