#include "sensors/fcc/fcc_task.h"
#include "logging/logger.h"
#include "uart/uart_port.h"
#include "task.h"

#include <cassert>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <vector>

extern "C" void test_fcc_c_api(void);

struct ReadStep {
    uint32_t now;
    std::vector<uart_rx_byte_t> bytes;
    std::vector<uart_rx_byte_t> pending;
    bool error{};
};
static std::vector<ReadStep> steps;
static std::vector<uart_rx_byte_t> pending;
static std::vector<log_record_t> records;
static std::size_t cursor;
static unsigned critical_depth;
static uint32_t now_ms;
static uint32_t rx_errors;
static BaseType_t scheduler = taskSCHEDULER_NOT_STARTED;
static TaskFunction_t worker;
static void *worker_argument;
static std::jmp_buf finished;
static bool accept_records = true;

extern "C" uint32_t __get_IPSR(void) { return 0U; }
extern "C" uint32_t HAL_GetTick(void) { return now_ms; }
extern "C" BaseType_t xTaskGetSchedulerState(void) { return scheduler; }
extern "C" void test_enter_critical(void) { ++critical_depth; }
extern "C" void test_exit_critical(void) { assert(critical_depth > 0U); --critical_depth; }
extern "C" void vTaskDelay(TickType_t ticks) { now_ms += ticks; }
extern "C" TaskHandle_t xTaskCreateStatic(TaskFunction_t function, const char *, uint32_t,
    void *argument, UBaseType_t, StackType_t *, StaticTask_t *control)
{
    assert(worker == nullptr);
    worker = function;
    worker_argument = argument;
    return control;
}
extern "C" bool uart_port_init(uart_port_t *port, UART_HandleTypeDef *uart)
{
    port->handle = uart;
    return true;
}
extern "C" bool uart_port_start_rx(uart_port_t *) { return true; }
extern "C" uart_rx_status_t uart_port_rx_status(const uart_port_t *)
{
    return {true, 0U, rx_errors};
}
extern "C" size_t uart_port_read_timed(uart_port_t *, uart_rx_byte_t *out,
                                       size_t capacity, TickType_t wait)
{
    if (wait == 0U) {
        assert(critical_depth > 0U);
        assert(pending.size() <= capacity);
        const std::size_t count = pending.size();
        for (std::size_t i = 0; i < count; ++i) out[i] = pending[i];
        pending.clear();
        return count;
    }
    assert(critical_depth == 0U);
    if (cursor == steps.size()) std::longjmp(finished, 1);
    const ReadStep &step = steps[cursor++];
    now_ms = step.now;
    if (step.error) ++rx_errors;
    pending = step.pending;
    assert(step.bytes.size() <= capacity);
    for (std::size_t i = 0; i < step.bytes.size(); ++i) out[i] = step.bytes[i];
    return step.bytes.size();
}
extern "C" sample_timestamp_t sample_clock_now(void)
{
    assert(critical_depth == 0U);
    sample_timestamp_t time{};
    time.elapsed_ms = now_ms;
    return time;
}
extern "C" bool logger_submit(const log_record_t *record)
{
    assert(critical_depth == 0U);
    records.push_back(*record);
    return accept_records;
}

static std::vector<uart_rx_byte_t> packet(uint32_t start, std::size_t first = 0U,
                                       std::size_t end = 8U)
{
    const uint8_t wire[] = {3U, 51U, 90U, 30U, 136U, 0U, 250U, 120U};
    std::vector<uart_rx_byte_t> bytes;
    for (std::size_t i = first; i < end; ++i) {
        bytes.push_back({start + static_cast<uint32_t>(i), wire[i]});
    }
    return bytes;
}

int main(int argc, char **argv)
{
    test_fcc_c_api();
    accept_records = argc < 2 || std::strcmp(argv[1], "reject") != 0;
    UART_HandleTypeDef uart{};
    uart.Init.Mode = UART_MODE_RX;
    assert(!fcc_start_task(nullptr, 20U));
    assert(!fcc_start_task(&uart, 0U));
    assert(!fcc_start_task(&uart, 500U));
    assert(fcc_start_task(&uart, 20U));
    assert(fcc_start_task(&uart, 20U));
    assert(!fcc_start_task(&uart, 30U));

    steps = {
        {10U, packet(0U, 0U, 3U), {}, false},
        {40U, {}, {}, false}, // Drop initial partial burst, synchronize.
        {1007U, packet(1000U, 0U, 4U), {}, false},
        // Timeout returned but task was delayed: bytes with earlier arrival
        // ticks are pending. Rechecking before poll must complete this packet.
        {1040U, {}, packet(1000U, 4U, 8U), false},
        {1050U, {}, {}, false},
        {1507U, packet(1500U, 0U, 7U), {}, false},
        {1540U, {}, {}, false}, // Seven-byte burst is invalid.
        {2007U, packet(2000U), {}, true}, // Error resets stream.
        {2507U, packet(2500U), {}, false},
        {2540U, {}, {}, false}, // Drop first post-reset burst.
        {3007U, packet(3000U), {}, false},
        {3040U, {}, {}, false}
    };
    scheduler = taskSCHEDULER_RUNNING;
    assert(!fcc_start_task(&uart, 20U));
    if (setjmp(finished) == 0) worker(worker_argument);
    assert(critical_depth == 0U);
    assert(records.size() == 2U);
    assert(records[0].source == LOG_SOURCE_FCC);
    const auto &measurement = records[0].data.fcc;
    assert(measurement.error_flag == 3U);
    assert(measurement.ambient_temperature_mc == 25500);
    assert(measurement.fuel_cell_voltage_mv == 29970);
    assert(measurement.hydrogen_leak_voltage_mv == 3000);
    assert(measurement.fuel_cell_temperature_mc == 68000);
    assert(measurement.fuel_cell_current_ma == 50000);
    assert(measurement.battery_voltage_mv == 12000);
    assert(records[0].timestamp.elapsed_ms == 1050U);
    assert(records[1].timestamp.elapsed_ms == 3040U);
    fcc_status_t status{};
    fcc_get_status(&status);
    fcc_get_status(nullptr);
    assert(status.parsed_packets == 2U && status.framing_errors == 1U);
    assert(status.stream_resets == 1U && status.rx_errors == 1U);
    assert(status.rejected_records == (accept_records ? 0U : 2U));
    std::puts("FCC task framing, delayed-wake race, UART error recovery, and submission tests passed.");
}
