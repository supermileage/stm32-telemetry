#ifndef TEST_STM32U5XX_HAL_H
#define TEST_STM32U5XX_HAL_H

#include <stdint.h>
#include <stdbool.h>

#ifndef TEST_HAL_STATUS_DEFINED
#define TEST_HAL_STATUS_DEFINED
typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
#endif

typedef struct { uint32_t SynchPrediv; } RTC_InitTypeDef;
typedef struct { RTC_InitTypeDef Init; } RTC_HandleTypeDef;
typedef struct {
    uint8_t Hours, Minutes, Seconds;
    uint32_t SubSeconds, SecondFraction, DayLightSaving, StoreOperation;
} RTC_TimeTypeDef;
typedef struct { uint8_t WeekDay, Month, Date, Year; } RTC_DateTypeDef;

#define RTC_FORMAT_BIN 0U
#define RTC_DAYLIGHTSAVING_NONE 0U
#define RTC_STOREOPERATION_RESET 0U
#define RTC_WEEKDAY_SUNDAY 7U
#define RTC_SHIFTADD1S_SET 0x80000000U
#define RTC_FLAG_SHPF 1U
#define RTC_TIMEOUT_VALUE 1000U
#define __HAL_RTC_SHIFT_GET_FLAG(handle, flag) rtc_mock_shift_pending()

#ifdef __cplusplus
extern "C" {
#endif

uint32_t HAL_GetTick(void);
uint32_t __get_IPSR(void);
uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __set_PRIMASK(uint32_t mask);
HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *, RTC_TimeTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_RTC_SetDate(RTC_HandleTypeDef *, RTC_DateTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_RTC_GetTime(const RTC_HandleTypeDef *, RTC_TimeTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_RTC_GetDate(const RTC_HandleTypeDef *, RTC_DateTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_RTCEx_SetSynchroShift(RTC_HandleTypeDef *, uint32_t, uint32_t);
bool rtc_mock_shift_pending(void);

#ifdef __cplusplus
}
#endif

#endif
