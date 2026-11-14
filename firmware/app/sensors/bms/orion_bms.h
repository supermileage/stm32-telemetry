/*
 * orion_bms.h
 *
 *  Created on: Nov 11, 2026
 *      Author: Faysal
 */

#ifndef SENSORS_ORION_BMS_H_
#define SENSORS_ORION_BMS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "bms_record.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BMS_SOC_SCALING_FACTOR 		2.0f
#define BMS_VOLTAGE_SCALING_FACTOR 	10.0f
#define BMS_CURRENT_SCALING_FACTOR 	10.0f
#define BMS_CELL_SCALING_FACTOR 	1000.0f

uint8_t parseFault(const uint8_t data[]);

/** Reject unknown IDs and short/oversized payloads before accessing any fields. */
bool orion_bms_decode(uint32_t can_id, const uint8_t *data, size_t length,
                      bms_measurement_t *out);

#ifdef __cplusplus
}
#endif

#endif /* SENSORS_ORION_BMS_H_ */
