#ifndef IMU_RECORD_H
#define IMU_RECORD_H

#include <stdint.h>

typedef struct{
	int32_t x, y, z;
} xyz_t;

typedef enum {
	GYROSCOPE = 0x01,
	ACCELEROMETER = 0x02,
	TIMESTAMP = 0x04
} IMU_FIFO_TAG;

typedef struct{
	uint32_t ticks;
	double time;
	xyz_t data;
	IMU_FIFO_TAG type;
	uint8_t timeslot;
} imu_data_t;

#endif
