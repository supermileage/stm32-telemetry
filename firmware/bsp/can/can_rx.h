#ifndef CAN_RX_H
#define CAN_RX_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t id;
    uint8_t length;
    uint8_t data[8];
} can_frame_t;

/* Start FDCAN1 reception for an inclusive range of standard IDs from a task. */
bool can_rx_start(uint16_t first_id, uint16_t last_id);

/* Wait for the next frame in task context. */
void can_rx_wait(can_frame_t *frame);

#ifdef __cplusplus
}
#endif

#endif
