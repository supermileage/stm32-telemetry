#include "current_protocol.h"

uint8_t current_frame_crc(const uint8_t *bytes, size_t length)
{
    uint8_t crc = 0U;
    for (size_t i = 0U; i < length; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0U; bit < 8U; ++bit) {
            uint8_t shifted = (uint8_t)(crc << 1U);
            crc = (crc & 0x80U) != 0U ? (uint8_t)(shifted ^ 0x07U) : shifted;
        }
    }
    return crc;
}

current_frame_result_t current_decode_frame(const uint8_t *frame, size_t length,
                                          current_measurement_t *out)
{
    if (frame == NULL || out == NULL || length != CURRENT_FRAME_SIZE ||
        frame[0] != 0xA5U || frame[1] != 0x5AU || frame[2] > 1U ||
        current_frame_crc(frame, CURRENT_FRAME_SIZE - 1U) != frame[7]) {
        return CURRENT_FRAME_INVALID;
    }
    if (frame[2] == 0U) {
        return CURRENT_FRAME_UNAVAILABLE;
    }

    uint32_t raw = (uint32_t)frame[3] | ((uint32_t)frame[4] << 8U) |
                   ((uint32_t)frame[5] << 16U) | ((uint32_t)frame[6] << 24U);
    /* Subtract in 64 bits to avoid an implementation-defined unsigned cast. */
    out->current_ua = raw <= INT32_MAX ? (int32_t)raw :
                      (int32_t)((int64_t)raw - 4294967296LL);
    return CURRENT_FRAME_VALID;
}
