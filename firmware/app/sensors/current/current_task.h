#ifndef CURRENT_TASK_H
#define CURRENT_TASK_H

#include "stm32u5xx_hal.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CURRENT_POLL_INTERVAL_MS 500U
#define CURRENT_TRANSFER_TIMEOUT_MS 20U

typedef struct {
    bool active;
    bool failed;
    uint32_t valid_readings;
    uint32_t transfer_errors;
    uint32_t invalid_frames;
    uint32_t unavailable_readings;
    uint32_t rejected_records;
} current_status_t;

/** Call once before scheduling, after SPI and CS GPIO initialization.
 * SPI must be master, full-duplex, 8-bit, mode 0, MSB-first, software NSS.
 * The active-low CS output must initially be high. No ISR or DMA is used.
 */
bool current_start_task(SPI_HandleTypeDef *spi, GPIO_TypeDef *cs_port,
                        uint16_t cs_pin, uint32_t interval_ms);
void current_get_status(current_status_t *out);

#ifdef __cplusplus
}
#endif
#endif
