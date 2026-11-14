#include "sensors/gnss/gnss_task.h"
#include "logging/logger.h"
#include "uart/uart_port.h"
#include "task.h"
#include "../../time/rtc_mock.h"

#include <cassert>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <vector>

extern "C" void test_gnss_c_api(void);

struct InputByte { uint8_t byte; uint32_t processed_ms; };
static std::vector<InputByte> input;
static std::vector<log_record_t> records;
static size_t cursor;
static uint32_t hal_tick_ms;
static uint32_t interrupt_mask;
static unsigned critical_depth;
static bool accept_records = true;
static bool retry_rtc;
static TaskFunction_t worker;
static void *worker_argument;
static BaseType_t scheduler_state = taskSCHEDULER_NOT_STARTED;
static std::jmp_buf finished;

extern "C" uint32_t HAL_GetTick(void) { return hal_tick_ms; }
extern "C" uint32_t __get_IPSR(void) { return 0U; }
extern "C" uint32_t __get_PRIMASK(void) { return interrupt_mask; }
extern "C" void __disable_irq(void) { interrupt_mask = 1U; }
extern "C" void __set_PRIMASK(uint32_t mask) { interrupt_mask = mask; }
extern "C" void test_enter_critical(void) { ++critical_depth; }
extern "C" void test_exit_critical(void) { assert(critical_depth > 0U); --critical_depth; }
extern "C" BaseType_t xTaskGetSchedulerState(void) { return scheduler_state; }
extern "C" void vTaskDelay(TickType_t ticks) { hal_tick_ms += ticks; }

extern "C" TaskHandle_t xTaskCreateStatic(TaskFunction_t function, const char *,
    uint32_t, void *argument, UBaseType_t, StackType_t *, StaticTask_t *control)
{
    assert(worker == nullptr);
    worker = function;
    worker_argument = argument;
    return control;
}
extern "C" bool uart_port_init(uart_port_t *port, UART_HandleTypeDef *handle)
{
    port->handle = handle;
    return true;
}
extern "C" bool uart_port_start_rx(uart_port_t *) { return true; }
extern "C" uart_rx_status_t uart_port_rx_status(const uart_port_t *) { return {true, 0U, 0U}; }

extern "C" size_t uart_port_read(uart_port_t *, uint8_t *out, size_t capacity, TickType_t)
{
    if (cursor == input.size()) std::longjmp(finished, 1);
    const uint32_t next_tick = input[cursor].processed_ms;
    if (sample_clock_utc_is_set()) rtc_mock_advance_ms(next_tick - hal_tick_ms);
    hal_tick_ms = next_tick;
    sample_clock_tick();
    if (retry_rtc && rtc_mock_set_time_calls > 0U) rtc_mock_set_time_result = HAL_OK;
    size_t count = 0U;
    while (count < capacity && cursor < input.size() && input[cursor].processed_ms == next_tick) {
        out[count++] = input[cursor++].byte;
    }
    return count;
}

extern "C" bool logger_submit(const log_record_t *record)
{
    assert(critical_depth == 0U && interrupt_mask == 0U);
    records.push_back(*record);
    return accept_records;
}

static void add_rmc(const char *time, char valid, const char *date, uint32_t processed_ms)
{
    char body[128];
    char line[160];
    std::snprintf(body, sizeof(body),
        "GNRMC,%s,%c,4807.038,N,01131.000,E,022.4,084.4,%s,003.1,W", time, valid, date);
    unsigned checksum = 0U;
    for (const char *p = body; *p; ++p) checksum ^= static_cast<unsigned char>(*p);
    const int length = std::snprintf(line, sizeof(line), "$%s*%02X\r\n", body, checksum);
    assert(length > 0 && static_cast<size_t>(length) < sizeof(line));
    for (int i = 0; i < length; ++i) {
        input.push_back({static_cast<uint8_t>(line[i]), processed_ms});
    }
}

static gnss_status_t run_task()
{
    UART_HandleTypeDef uart{};
    uart.Init.Mode = UART_MODE_RX;
    assert(!gnss_start_task(nullptr));
    assert(gnss_start_task(&uart) && gnss_start_task(&uart));
    scheduler_state = taskSCHEDULER_RUNNING;
    if (setjmp(finished) == 0) {
        worker(worker_argument);
        assert(false);
    }
    assert(critical_depth == 0U && interrupt_mask == 0U);
    gnss_status_t status{};
    gnss_get_status(&status);
    return status;
}

static void test_first_fix()
{
    add_rmc("000000.123456", 'A', "010125", 2000U);
    add_rmc("005959.999", 'A', "010125", 3000U);
    add_rmc("235959", 'A', "311224", 4000U);
    const auto status = run_task();
    assert(status.parsed_records == 3U && status.rtc_initializations == 1U);
    assert(status.rejected_records == 0U && status.rtc_init_failures == 0U);
    assert(status.invalid_utc_sentences == 0U && records.size() == 3U);
    assert(records[0].source == LOG_SOURCE_GPS && records[0].data.gps.fix_valid);
    const auto &measurement = records[0].data.gps;
    assert(measurement.latitude_udeg == 48117300);
    assert(measurement.longitude_udeg == 11516666);
    assert(measurement.speed_valid && measurement.speed_mm_s == 11523);
    assert(measurement.course_valid && measurement.course_mdeg == 84400);
    assert(records[0].timestamp.elapsed_ms == 2000U);
    assert(records[0].timestamp.status == SAMPLE_TIME_RTC);
    assert(records[0].timestamp.utc.year == 2025U && records[0].timestamp.utc.millisecond == 123U);
    // Future and stale GPS time messages do not reset an initialized RTC.
    assert(records[1].timestamp.elapsed_ms == 3000U && records[1].timestamp.utc.second == 1U);
    assert(records[2].timestamp.utc.second == 2U && records[2].timestamp.utc.millisecond == 123U);
    assert(rtc_mock_set_time_calls == 1U && rtc_mock_set_date_calls == 1U);
}

static void test_free_running()
{
    add_rmc("000000.123", 'A', "010125", 1000U);
    add_rmc("010000", 'V', "010125", 61000U);
    const auto status = run_task();
    assert(status.rtc_initializations == 1U && status.invalid_utc_sentences == 1U);
    assert(!records[1].data.gps.fix_valid && records[1].timestamp.status == SAMPLE_TIME_RTC);
    assert(!records[1].data.gps.course_valid && records[1].data.gps.course_mdeg == 0);
    assert(!records[1].data.gps.speed_valid && records[1].data.gps.speed_mm_s == 0);
    assert(records[1].timestamp.utc.minute == 1U && records[1].timestamp.utc.millisecond == 123U);
}

static void test_invalid_before_fix()
{
    add_rmc("000000", 'A', "310226", 1000U);
    add_rmc("000000", 'V', "010125", 2000U);
    add_rmc("000010.789", 'A', "010125", 3000U);
    const auto status = run_task();
    assert(status.parsed_records == 3U && status.rtc_initializations == 1U);
    assert(status.invalid_utc_sentences == 2U && status.rtc_init_failures == 0U);
    assert(records[0].timestamp.status == SAMPLE_TIME_UNSYNCED);
    assert(records[1].timestamp.status == SAMPLE_TIME_UNSYNCED);
    assert(records[2].timestamp.status == SAMPLE_TIME_RTC);
    assert(records[2].timestamp.utc.second == 10U && records[2].timestamp.utc.millisecond == 789U);
}

static void test_rejected_logging()
{
    accept_records = false;
    add_rmc("000000", 'A', "010125", 2000U);
    const auto status = run_task();
    assert(status.rejected_records == 1U && status.rtc_initializations == 1U);
    assert(sample_clock_now().status == SAMPLE_TIME_RTC);
}

static void test_tick_wrap()
{
    hal_tick_ms = UINT32_MAX - 100U;
    sample_clock_tick();
    add_rmc("000000", 'A', "010125", 80U);
    const auto status = run_task();
    assert(status.rtc_initializations == 1U);
    assert(records[0].timestamp.elapsed_ms == static_cast<uint64_t>(UINT32_MAX) + 81U);
    assert(records[0].timestamp.utc.year == 2025U && records[0].timestamp.utc.second == 0U);
}

static void test_rtc_retry()
{
    retry_rtc = true;
    rtc_mock_set_time_result = HAL_ERROR;
    add_rmc("000000", 'A', "010125", 1000U);
    add_rmc("000001.456", 'A', "010125", 2000U);
    const auto status = run_task();
    assert(status.rtc_initializations == 1U && status.rtc_init_failures == 1U);
    assert(records[0].timestamp.status == SAMPLE_TIME_UNSYNCED);
    assert(records[1].timestamp.status == SAMPLE_TIME_RTC);
    assert(records[1].timestamp.utc.second == 1U && records[1].timestamp.utc.millisecond == 456U);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    test_gnss_c_api();
    if (std::strcmp(argv[1], "first_fix") == 0) test_first_fix();
    else if (std::strcmp(argv[1], "free_running") == 0) test_free_running();
    else if (std::strcmp(argv[1], "invalid_before_fix") == 0) test_invalid_before_fix();
    else if (std::strcmp(argv[1], "rejected_logging") == 0) test_rejected_logging();
    else if (std::strcmp(argv[1], "tick_wrap") == 0) test_tick_wrap();
    else if (std::strcmp(argv[1], "rtc_retry") == 0) test_rtc_retry();
    else return 1;
    std::printf("PASS: GNSS task %s\n", argv[1]);
}
