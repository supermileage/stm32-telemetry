/*
 * can.h
 *
 *  Created on: Dec 12, 2026
 *      Author: Faysal
 */

#ifndef CAN_CAN_H_
#define CAN_CAN_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "urban_bms/orion_bms.h"
#include "stm32u5xx_hal.h"

// define function pointer type
typedef void (*can_receive_callback_t)(uint32_t can_frame_id, const uint8_t *data, BaseType_t *higher_priority_task_woken);

typedef struct {
	uint32_t id_min;
	uint32_t id_max;
	can_receive_callback_t callback;
	uint32_t FilterConfig; // of type FDCAN_filter_config
} can_receiver_t;

// if you add FIFO1 then update can.c init to activate notifications for it
static const can_receiver_t can_receivers[] = {
	{CAN_ORIONBMS_MIN, CAN_ORIONBMS_MAX, bms_log_from_isr, FDCAN_FILTER_TO_RXFIFO0},
	// add more devices/receivers here
};

#define CAN_RECEIVERS_COUNT (sizeof(can_receivers) / sizeof(can_receivers[0]))
static_assert(CAN_RECEIVERS_COUNT <= 28, "too many CAN filters, max 28 on stm32u5x"); // max num of filter IDs for stm32u5x

bool fdcan_init(void);

#ifdef __cplusplus
}
#endif

#endif /* CAN_CAN_H_ */
