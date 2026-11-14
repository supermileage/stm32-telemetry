/*
 * orion_bms.c
 *
 *  Created on: Nov 11, 2026
 *      Author: Faysal
 */

#include "orion_bms.h"
#include "can_common.h"
#include <string.h>

// Faults are prioritized from left to right, most significant bit to least significant
// and numbered from 1 (highest) to 19 (lowest).  Please refer to notion for more info
uint8_t parseFault(const uint8_t data[]) {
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

static uint16_t read_be16(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8U) | data[1]);
}

bool orion_bms_decode(uint32_t can_id, const uint8_t *data, size_t length,
                      bms_measurement_t *out)
{
    size_t minimum;
    switch (can_id) {
    case CAN_ORIONBMS_STATUS: minimum = 4U; break;
    case CAN_ORIONBMS_PACK: minimum = 5U; break;
    case CAN_ORIONBMS_CELL: minimum = 6U; break;
    case CAN_ORIONBMS_TEMP: minimum = 4U; break;
    default: return false;
    }
    if (data == NULL || out == NULL || length < minimum || length > 8U) {
        return false;
    }

    bms_measurement_t measurement = {0};
    measurement.can_id = can_id;
    measurement.length = (uint8_t)length;
    memcpy(measurement.raw, data, length);
    /* Preserve the byte order, scaling, and unsigned fields of the original decoder. */
    switch (can_id) {
    case CAN_ORIONBMS_STATUS:
        measurement.discharge_enabled = data[0] & 1U;
        measurement.charge_enabled = (data[0] >> 1U) & 1U;
        measurement.fault_id = parseFault(data);
        break;
    case CAN_ORIONBMS_PACK:
        measurement.pack_voltage_mv = (uint32_t)read_be16(data) * 100U;
        measurement.pack_current_ma = (uint32_t)read_be16(data + 2) * 100U;
        measurement.soc_permille = (uint16_t)data[4] * 5U;
        break;
    case CAN_ORIONBMS_CELL:
        measurement.cell_min_mv = read_be16(data);
        measurement.cell_max_mv = read_be16(data + 2);
        measurement.cell_avg_mv = read_be16(data + 4);
        break;
    case CAN_ORIONBMS_TEMP:
        measurement.temp_min_c = data[0];
        measurement.temp_max_c = data[1];
        measurement.temp_avg_c = data[2];
        measurement.bms_temp_c = data[3];
        break;
    }
    *out = measurement;
    return true;
}
