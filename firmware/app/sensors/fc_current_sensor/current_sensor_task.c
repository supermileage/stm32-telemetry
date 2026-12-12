/*
 * flowmeter_task.c
 *
 *  Created on: Nov 7, 2026
 *      Author: Faysal
 */

#include "current_sensor_task.h"
#include "ina228.h"
#include "FreeRTOS.h"
#include "task.h"
#include "logging/logger.h"

#include <stdio.h>

char buf[32];

char* u64_str(uint64_t val, char* buf) {
    char* p = buf + 20;
    *p = '\0';
    do {
        *--p = '0' + (val % 10);
        val /= 10;
    } while (val > 0);
    return p;
}

void FlowMeter_task(void *parameters) {
	//device specific parameters

	//TODO: check max current based on shunt
	ina228_t ina228 = {
			.i2c_bus = &i2c2_bus,
			.i2c_errors = 0,
			.shunt_ohms = 0.005f,
			.max_current_a = 30.0f,
			.adc_range_high = false
	};

	INA228_init(&ina228);

	for (;;) {
		//block ourselves until interrupt or 100ms pass
		//use pdTRUE to act as a binary semaphore as drain clears everything no need to build up multiple drains
		ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));

		float current, bus_voltage;

		HAL_StatusTypeDef status_current = INA228_read_current(&ina228, &current);
		HAL_StatusTypeDef status_voltage = INA228_read_voltage_bus(&ina228, &bus_voltage);
		if(status_current != HAL_OK || status_voltage != HAL_OK){
			printf("Error with reading flow sensor\r\n");
			//restart sensor/handle error
		}else{
			printf("Current is %fA\r\n", current);
			printf("Voltage (bus) is %fV\r\n", bus_voltage);
			flowmeter_data_t flowmeter_data;
			flowmeter_data.current_a = current;
			flowmeter_data.voltage_bus_v = bus_voltage;

			log_record_t record;
			record.timestamp = sample_clock_now();
			record.source = LOG_SOURCE_FLOWMETER;
			printf("Logging with %s ms\r\n", u64_str(record.timestamp.elapsed_ms, buf));
			record.data.flowmeter = flowmeter_data;
			bool accepted = logger_submit(&record);
		}
	}
}

void FlowMeter_start_task(){
	xTaskCreate(FlowMeter_task, "Flow meter init + drain + log", 512, NULL, 2, NULL);
}
