#include "rtc_mock.h"
#include <assert.h>

RTC_HandleTypeDef hrtc = {{1023U}};
RTC_TimeTypeDef rtc_mock_time = {.SecondFraction = 1023U, .SubSeconds = 1023U};
RTC_DateTypeDef rtc_mock_date;
unsigned rtc_mock_set_time_calls, rtc_mock_set_date_calls, rtc_mock_shift_calls;
unsigned rtc_mock_get_time_calls, rtc_mock_get_date_calls;
HAL_StatusTypeDef rtc_mock_set_time_result, rtc_mock_set_date_result;
HAL_StatusTypeDef rtc_mock_get_time_result, rtc_mock_get_date_result, rtc_mock_shift_result;
bool rtc_mock_stuck_shift;
void (*rtc_mock_after_time_read)(void);
static RTC_DateTypeDef latched_date;
static bool date_latched;

HAL_StatusTypeDef HAL_RTC_SetDate(RTC_HandleTypeDef *handle, RTC_DateTypeDef *date, uint32_t format)
{
    assert(handle == &hrtc && format == RTC_FORMAT_BIN && __get_PRIMASK() == 0U);
    ++rtc_mock_set_date_calls;
    if (rtc_mock_set_date_result == HAL_OK) rtc_mock_date = *date;
    return rtc_mock_set_date_result;
}

HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *handle, RTC_TimeTypeDef *time, uint32_t format)
{
    assert(handle == &hrtc && format == RTC_FORMAT_BIN && __get_PRIMASK() == 0U);
    ++rtc_mock_set_time_calls;
    if (rtc_mock_set_time_result == HAL_OK) {
        rtc_mock_time = *time;
        rtc_mock_time.SecondFraction = hrtc.Init.SynchPrediv;
        rtc_mock_time.SubSeconds = hrtc.Init.SynchPrediv;
    }
    return rtc_mock_set_time_result;
}

HAL_StatusTypeDef HAL_RTCEx_SetSynchroShift(RTC_HandleTypeDef *handle, uint32_t add, uint32_t subtract)
{
    assert(handle == &hrtc && add == RTC_SHIFTADD1S_SET && __get_PRIMASK() == 0U);
    assert(subtract > 0U && subtract <= hrtc.Init.SynchPrediv);
    ++rtc_mock_shift_calls;
    if (rtc_mock_shift_result == HAL_OK) rtc_mock_time.SubSeconds = subtract - 1U;
    return rtc_mock_shift_result;
}

bool rtc_mock_shift_pending(void) { return rtc_mock_stuck_shift; }

HAL_StatusTypeDef HAL_RTC_GetTime(const RTC_HandleTypeDef *handle, RTC_TimeTypeDef *time, uint32_t format)
{
    assert(handle == &hrtc && format == RTC_FORMAT_BIN && __get_PRIMASK() == 1U);
    assert(!date_latched);
    ++rtc_mock_get_time_calls;
    *time = rtc_mock_time;
    latched_date = rtc_mock_date;
    date_latched = true;
    if (rtc_mock_after_time_read) rtc_mock_after_time_read();
    return rtc_mock_get_time_result;
}

HAL_StatusTypeDef HAL_RTC_GetDate(const RTC_HandleTypeDef *handle, RTC_DateTypeDef *date, uint32_t format)
{
    assert(handle == &hrtc && format == RTC_FORMAT_BIN && __get_PRIMASK() == 1U);
    assert(date_latched);
    ++rtc_mock_get_date_calls;
    *date = latched_date;
    date_latched = false;
    return rtc_mock_get_date_result;
}

void rtc_mock_advance_ms(uint32_t milliseconds)
{
    uint64_t ticks = rtc_mock_time.SecondFraction - rtc_mock_time.SubSeconds;
    ticks += (uint64_t)milliseconds * (hrtc.Init.SynchPrediv + 1U) / 1000U;
    uint32_t seconds = (uint32_t)(ticks / (hrtc.Init.SynchPrediv + 1U));
    seconds += rtc_mock_time.Hours * 3600U + rtc_mock_time.Minutes * 60U + rtc_mock_time.Seconds;
    assert(seconds < 86400U);
    rtc_mock_time.Hours = (uint8_t)(seconds / 3600U);
    rtc_mock_time.Minutes = (uint8_t)(seconds / 60U % 60U);
    rtc_mock_time.Seconds = (uint8_t)(seconds % 60U);
    rtc_mock_time.SubSeconds = hrtc.Init.SynchPrediv - (uint32_t)(ticks % (hrtc.Init.SynchPrediv + 1U));
}
