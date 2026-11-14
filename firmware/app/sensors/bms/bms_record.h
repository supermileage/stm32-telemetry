#ifndef BMS_RECORD_H
#define BMS_RECORD_H

#include <stdint.h>

/** One Orion CAN message, not a snapshot combining measurements of different ages. */
typedef struct {
    uint32_t can_id;
    uint8_t length;
    uint8_t raw[8];
    uint8_t discharge_enabled;
    uint8_t charge_enabled;
    uint8_t fault_id;
    uint32_t pack_voltage_mv;
    uint32_t pack_current_ma; /* Existing protocol treats this as unsigned. */
    uint16_t soc_permille;
    uint16_t cell_min_mv;
    uint16_t cell_max_mv;
    uint16_t cell_avg_mv;
    uint8_t temp_min_c;
    uint8_t temp_max_c;
    uint8_t temp_avg_c;
    uint8_t bms_temp_c;
} bms_measurement_t;

#endif
