#ifndef CURRENT_PROTOCOL_H
#define CURRENT_PROTOCOL_H

#include "current_record.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CURRENT_FRAME_SIZE 8U

/** Proposed SPI contract: A5 5A status current_ua[4, little endian] CRC8. */
typedef enum {
    CURRENT_FRAME_INVALID,
    CURRENT_FRAME_UNAVAILABLE,
    CURRENT_FRAME_VALID
} current_frame_result_t;

/** CRC-8/SMBUS: polynomial 0x07, initial 0, no reflection or final XOR. */
uint8_t current_frame_crc(const uint8_t *bytes, size_t length);

/** Only modifies out for a complete, valid measurement (status == 1). */
current_frame_result_t current_decode_frame(const uint8_t *frame, size_t length,
                                          current_measurement_t *out);

#ifdef __cplusplus
}
#endif
#endif
