/**
 * @file utils.h
 * @author Faysal & Kevin
 * @brief Generic helper functions
 */

#ifndef UTIL_H_
#define UTIL_H_

#include <stdint.h>

//return early if HAL error, only use on functions with return type void
#define HAL_TRY_VOID(expr) do{ \
		HAL_StatusTypeDef status = (expr); \
		if (status != HAL_OK) return; \
} while(0)

//return early if HAL error, only use on functions with return type HAL_StatusTypeDef
#define HAL_TRY_STATUS(expr) do{ \
		HAL_StatusTypeDef status = (expr); \
		if (status != HAL_OK) return status; \
} while(0)

static inline uint16_t min_u16(uint16_t a, uint16_t b) {
	return (a < b) ? a : b;
}

static inline uint16_t combine_u8_to_u16(uint8_t a, uint8_t b) {
	return ((uint16_t) a << 8) | b;
}

static inline uint32_t combine_u8_to_u32(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
	return ((uint32_t) a << 24) | ((uint32_t) b << 16) | ((uint32_t) c << 8) | d;
}

static inline uint16_t bytes_to_u16_be(const uint8_t *buf) {
	return ((uint16_t)buf[0] << 8 | (uint16_t)buf[1]);
}

static inline uint32_t bytes_to_u32_be(const uint8_t *buf) {
    return ((uint32_t)buf[0] << 24) | 
           ((uint32_t)buf[1] << 16) | 
           ((uint32_t)buf[2] << 8)  | 
            (uint32_t)buf[3];
}

static inline uint16_t bytes_to_u16_le(const uint8_t* buf) {
	return ((uint16_t)buf[1] << 8 | (uint16_t)buf[0]);
}

static inline uint32_t bytes_to_u32_le(const uint8_t *buf) {
    return ((uint32_t)buf[3] << 24) | 
           ((uint32_t)buf[2] << 16) | 
           ((uint32_t)buf[1] << 8)  | 
            (uint32_t)buf[0];
}

#endif /* UTIL_H_ */
