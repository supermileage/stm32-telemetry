/*
 * ism330dhcx.h
 *
 *  Created on: Oct 12, 2026
 *      Author: Faysal
 */

#ifndef APP_DRIVERS_ISM330DHCX_H_
#define APP_DRIVERS_ISM330DHCX_H_

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "i2c/i2c_bus.h"

#define IMU_ADDRESS (0b1101011 << 1U)

#define CHUNK 32	//max 256 or else can have high and low byte mismatch
#define BYTES_PER_WORD 7

#define STARTUP_MS 35

typedef struct{
	i2c_bus_t *i2c_bus;
	unsigned int i2c_errors;
	float mg_per_lsb;
	float mdps_per_lsb;
	double timestamp_resolution;
	double timestamp_offset;
} imu_t;

typedef struct{
	int32_t x, y, z;
} xyz_t;

#define IMU_FIFO_TAG_LIST(X) \
	X(GYROSCOPE, 0x01) \
	X(ACCELEROMETER, 0x02) \
	X(TIMESTAMP, 0x04)

typedef enum {
	#define AS_ENUM(name, value) name = (value),
	IMU_FIFO_TAG_LIST(AS_ENUM)
	#undef AS_ENUM
} IMU_FIFO_TAG;

const char* IMU_fifo_tag_name(IMU_FIFO_TAG tag);

typedef struct{
	uint32_t ticks;
	double time;
	xyz_t data;
	IMU_FIFO_TAG type;
	uint8_t timeslot;
} imu_data_t;

void IMU_init(imu_t *imu);
uint16_t IMU_drain_fifo(imu_t *imu);
void IMU_log_clock_pair(imu_t *imu);

#ifdef __cplusplus
}
#endif

#endif /* APP_DRIVERS_ISM330DHCX_H_ */
