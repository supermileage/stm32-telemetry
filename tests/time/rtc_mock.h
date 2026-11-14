#pragma once
#include "rtc.h"

#ifdef __cplusplus
extern "C" {
#endif
extern RTC_TimeTypeDef rtc_mock_time;
extern RTC_DateTypeDef rtc_mock_date;
extern unsigned rtc_mock_set_time_calls, rtc_mock_set_date_calls, rtc_mock_shift_calls;
extern unsigned rtc_mock_get_time_calls, rtc_mock_get_date_calls;
extern HAL_StatusTypeDef rtc_mock_set_time_result, rtc_mock_set_date_result;
extern HAL_StatusTypeDef rtc_mock_get_time_result, rtc_mock_get_date_result, rtc_mock_shift_result;
extern bool rtc_mock_stuck_shift;
extern void (*rtc_mock_after_time_read)(void);

// Advance only the mock's time of day. Date rollover tests set the calendar
// themselves. The mock does not simulate or test the hardware calendar.
void rtc_mock_advance_ms(uint32_t milliseconds);
#ifdef __cplusplus
}
#endif
