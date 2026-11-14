#include "sample_clock.h"
#include "rtc_mock.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t hal_tick_ms;
static uint32_t interrupt_mask;
static uint32_t interrupt_number;

uint32_t HAL_GetTick(void)
{
    if (rtc_mock_stuck_shift) ++hal_tick_ms;
    return hal_tick_ms;
}
uint32_t __get_IPSR(void) { return interrupt_number; }
uint32_t __get_PRIMASK(void) { return interrupt_mask; }
void __disable_irq(void) { interrupt_mask = 1U; }
void __set_PRIMASK(uint32_t mask) { interrupt_mask = mask; }

static sample_calendar_t calendar(void)
{
    const sample_calendar_t utc = {2025U, 1U, 1U, 12U, 34U, 56U, 123U};
    return utc;
}

static void assert_calendar(sample_calendar_t actual, sample_calendar_t expected)
{
    assert(actual.year == expected.year && actual.month == expected.month);
    assert(actual.day == expected.day && actual.hour == expected.hour);
    assert(actual.minute == expected.minute && actual.second == expected.second);
    assert(actual.millisecond == expected.millisecond);
}

static void test_elapsed(void)
{
    sample_timestamp_t sample = sample_clock_now();
    assert(sample.elapsed_ms == 0U && sample.status == SAMPLE_TIME_UNSYNCED);
    assert(!sample_clock_utc_is_set() && rtc_mock_get_time_calls == 0U);
    hal_tick_ms = 25U;
    assert(sample_clock_elapsed_ms() == 25U);
    hal_tick_ms = UINT32_MAX - 1U;
    sample_clock_tick();
    hal_tick_ms = 2U;
    assert(sample_clock_elapsed_ms() == (uint64_t)UINT32_MAX + 3U);
    hal_tick_ms = UINT32_MAX;
    sample_clock_tick();
    hal_tick_ms = 3U;
    assert(sample_clock_elapsed_ms() == 2ULL * ((uint64_t)UINT32_MAX + 1U) + 3U);
    assert(interrupt_mask == 0U);
}

static void test_rtc(void)
{
    sample_calendar_t utc = calendar();
    hal_tick_ms = 100U;
    assert(sample_clock_init_utc(&utc));
    assert(sample_clock_utc_is_set());
    assert(rtc_mock_set_date_calls == 1U && rtc_mock_set_time_calls == 1U);
    assert(rtc_mock_shift_calls == 1U && rtc_mock_date.WeekDay == 3U);
    sample_timestamp_t sample = sample_clock_now();
    assert(sample.elapsed_ms == 100U && sample.status == SAMPLE_TIME_RTC);
    assert_calendar(sample.utc, utc);

    // RTC advancement is independent of the software elapsed clock.
    rtc_mock_advance_ms(500U);
    utc.millisecond = 623U;
    sample = sample_clock_now();
    assert(sample.elapsed_ms == 100U);
    assert_calendar(sample.utc, utc);
    hal_tick_ms = 5000U;
    sample = sample_clock_now();
    assert(sample.elapsed_ms == 5000U);
    assert_calendar(sample.utc, utc);

    utc.year = 2026U;
    assert(!sample_clock_init_utc(&utc));
    assert(rtc_mock_set_date_calls == 1U && rtc_mock_set_time_calls == 1U);
    rtc_mock_advance_ms(60000U);
    assert(sample_clock_now().status == SAMPLE_TIME_RTC);
}

static void test_invalid_input(void)
{
    sample_calendar_t utc = calendar();
    assert(!sample_clock_init_utc(NULL));
    const sample_calendar_t invalid[] = {
        {1999, 1, 1, 0, 0, 0, 0}, {2100, 1, 1, 0, 0, 0, 0},
        {2025, 0, 1, 0, 0, 0, 0}, {2025, 13, 1, 0, 0, 0, 0},
        {2025, 1, 0, 0, 0, 0, 0}, {2025, 1, 32, 0, 0, 0, 0},
        {2025, 2, 29, 0, 0, 0, 0}, {2024, 2, 30, 0, 0, 0, 0},
        {2025, 4, 31, 0, 0, 0, 0}, {2025, 1, 1, 24, 0, 0, 0},
        {2025, 1, 1, 0, 60, 0, 0}, {2025, 1, 1, 0, 0, 60, 0},
        {2025, 1, 1, 0, 0, 0, 1000}
    };
    for (size_t i = 0U; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        assert(!sample_calendar_is_valid(&invalid[i]));
        assert(!sample_clock_init_utc(&invalid[i]));
    }
    assert(rtc_mock_set_date_calls == 0U && !sample_clock_utc_is_set());
    assert(sample_clock_init_utc(&utc));
}

static void test_interrupt_mask(void)
{
    sample_calendar_t utc = calendar();
    interrupt_number = 16U;
    assert(!sample_clock_init_utc(&utc));
    interrupt_number = 0U;
    interrupt_mask = 1U;
    assert(!sample_clock_init_utc(&utc));
    assert(sample_clock_now().status == SAMPLE_TIME_UNSYNCED);
    assert(interrupt_mask == 1U);
    interrupt_mask = 0U;
    assert(sample_clock_init_utc(&utc));
    interrupt_mask = 1U;
    assert(sample_clock_now().status == SAMPLE_TIME_RTC);
    assert(sample_clock_utc_is_set() && interrupt_mask == 1U);
    interrupt_mask = 0U;
    interrupt_number = 16U;
    assert(sample_clock_now().status == SAMPLE_TIME_RTC);
    assert(interrupt_mask == 0U);
}

static void test_init_failure(const char *name)
{
    sample_calendar_t utc = calendar();
    if (strcmp(name, "set_date_failure") == 0) rtc_mock_set_date_result = HAL_ERROR;
    else if (strcmp(name, "set_time_failure") == 0) rtc_mock_set_time_result = HAL_ERROR;
    else if (strcmp(name, "shift_failure") == 0) rtc_mock_shift_result = HAL_ERROR;
    else if (strcmp(name, "shift_timeout") == 0) rtc_mock_stuck_shift = true;
    else assert(0);
    assert(!sample_clock_init_utc(&utc));
    assert(!sample_clock_utc_is_set());
    if (strcmp(name, "set_time_failure") == 0) assert(rtc_mock_set_date_calls == 0U);
    assert(sample_clock_now().status == SAMPLE_TIME_UNSYNCED);
    assert(interrupt_mask == 0U);
    rtc_mock_set_date_result = rtc_mock_set_time_result = rtc_mock_shift_result = HAL_OK;
    rtc_mock_stuck_shift = false;
    assert(sample_clock_init_utc(&utc));
    assert_calendar(sample_clock_now().utc, utc);
}

static void test_read_failures(void)
{
    sample_calendar_t utc = calendar();
    assert(sample_clock_init_utc(&utc));
    rtc_mock_get_time_result = HAL_ERROR;
    assert(sample_clock_now().status == SAMPLE_TIME_UNSYNCED);
    assert(rtc_mock_get_date_calls == 1U);
    rtc_mock_get_time_result = HAL_OK;
    rtc_mock_get_date_result = HAL_ERROR;
    assert(sample_clock_now().status == SAMPLE_TIME_UNSYNCED);
    rtc_mock_get_date_result = HAL_OK;
    rtc_mock_time.SubSeconds = rtc_mock_time.SecondFraction + 1U;
    assert(sample_clock_now().status == SAMPLE_TIME_UNSYNCED);
    rtc_mock_time.SubSeconds = rtc_mock_time.SecondFraction;
    rtc_mock_date.Month = 13U;
    assert(sample_clock_now().status == SAMPLE_TIME_UNSYNCED);
    rtc_mock_date.Month = 1U;
    assert(sample_clock_now().status == SAMPLE_TIME_RTC);
    assert(rtc_mock_get_time_calls == rtc_mock_get_date_calls);
}

static void roll_to_leap_day(void)
{
    rtc_mock_after_time_read = NULL;
    rtc_mock_date.Date = 29U;
    rtc_mock_time.Hours = rtc_mock_time.Minutes = rtc_mock_time.Seconds = 0U;
    rtc_mock_time.SubSeconds = rtc_mock_time.SecondFraction;
}

static void test_rollover(void)
{
    sample_calendar_t utc = {2024, 2, 28, 23, 59, 59, 999};
    assert(sample_clock_init_utc(&utc));
    rtc_mock_after_time_read = roll_to_leap_day;
    sample_timestamp_t before = sample_clock_now();
    sample_timestamp_t after = sample_clock_now();
    assert_calendar(before.utc, utc);
    assert(after.utc.year == 2024U && after.utc.month == 2U && after.utc.day == 29U);
    assert(after.utc.hour == 0U && after.utc.second == 0U && after.utc.millisecond == 0U);
    // Calendar rollover comes from the RTC, with no software UTC interpolation.
    rtc_mock_date = (RTC_DateTypeDef){3U, 1U, 1U, 25U};
    assert(sample_clock_now().utc.year == 2025U);
    assert_calendar(before.utc, utc);
}

static void test_fraction(void)
{
    sample_calendar_t utc = calendar();
    utc.millisecond = 0U;
    assert(sample_clock_init_utc(&utc));
    assert(rtc_mock_shift_calls == 0U);
    for (uint32_t ms = 0U; ms < 1000U; ++ms) {
        uint32_t fraction = (ms * 1024U + 500U) / 1000U;
        rtc_mock_time.SubSeconds = 1023U - fraction;
        assert(sample_clock_now().utc.millisecond == ms);
    }
}

int main(int argc, char **argv)
{
    assert(argc >= 2);
    if (strcmp(argv[1], "elapsed") == 0) test_elapsed();
    else if (strcmp(argv[1], "rtc") == 0) test_rtc();
    else if (strcmp(argv[1], "invalid_input") == 0) test_invalid_input();
    else if (strcmp(argv[1], "interrupt_mask") == 0) test_interrupt_mask();
    else if (strcmp(argv[1], "read_failures") == 0) test_read_failures();
    else if (strcmp(argv[1], "rollover") == 0) test_rollover();
    else if (strcmp(argv[1], "fraction") == 0) test_fraction();
    else if (strcmp(argv[1], "date") == 0) {
        assert(argc == 10);
        sample_calendar_t utc = {
            (uint16_t)strtoul(argv[2], NULL, 10), (uint8_t)strtoul(argv[3], NULL, 10),
            (uint8_t)strtoul(argv[4], NULL, 10), (uint8_t)strtoul(argv[5], NULL, 10),
            (uint8_t)strtoul(argv[6], NULL, 10), (uint8_t)strtoul(argv[7], NULL, 10),
            (uint16_t)strtoul(argv[8], NULL, 10)
        };
        assert(sample_clock_init_utc(&utc));
        assert(rtc_mock_date.WeekDay == strtoul(argv[9], NULL, 10));
        assert_calendar(sample_clock_now().utc, utc);
    } else test_init_failure(argv[1]);
    printf("PASS: %s\n", argv[1]);
    return 0;
}
