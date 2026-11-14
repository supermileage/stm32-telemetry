#include "sensors/current/current_task.h"
#include "sensors/current/current_protocol.h"
#include "logging/logger.h"
#include "spi/spi_bus.h"
#include "task.h"
#include <cassert>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <vector>

SPI_TypeDef mock_spi2{};
static GPIO_TypeDef cs{};
static SPI_HandleTypeDef spi{};
static TaskFunction_t worker;
static void *worker_argument;
static TaskHandle_t running_task;
static SemaphoreHandle_t mutex;
static std::jmp_buf finished;
static unsigned depth, attempts, delays, selections, releases;
static unsigned cycles = 1U;
static TickType_t ticks;
static bool cs_high = true;
static const char *scenario;
static std::vector<log_record_t> records;

extern "C" {
uint32_t __get_IPSR(void) { return 0U; }
BaseType_t xTaskGetSchedulerState(void) { return taskSCHEDULER_RUNNING; }
TaskHandle_t xTaskGetCurrentTaskHandle(void) { return running_task; }
void test_enter_critical(void) { ++depth; }
void test_exit_critical(void) { assert(depth != 0U); --depth; }
TickType_t xTaskGetTickCount(void) { return ticks; }
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *storage)
{
    if (std::strcmp(scenario, "mutex_failure") == 0) { return nullptr; }
    storage->owner = nullptr;
    return mutex = storage;
}
TaskHandle_t xSemaphoreGetMutexHolder(SemaphoreHandle_t m) { return m->owner; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t m, TickType_t wait)
{
    assert(depth == 0U && wait == CURRENT_TRANSFER_TIMEOUT_MS && m->owner == nullptr);
    if (std::strcmp(scenario, "lock_failure") == 0) { return pdFALSE; }
    m->owner = running_task;
    return pdTRUE;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t m)
{
    assert(cs_high && m->owner == running_task);
    m->owner = nullptr;
    ++releases;
    return pdTRUE;
}
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state)
{
    assert(port == &cs && pin == 0x1000U && mutex->owner == running_task);
    cs_high = state == GPIO_PIN_SET;
    if (!cs_high) { ++selections; }
}
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *handle, const uint8_t *tx,
                                         uint8_t *rx, uint16_t length, uint32_t timeout)
{
    assert(handle == &spi && !cs_high && depth == 0U);
    assert(length == CURRENT_FRAME_SIZE && timeout == CURRENT_TRANSFER_TIMEOUT_MS);
    for (unsigned i = 0; i < length; ++i) { assert(tx[i] == 0U); }
    ++attempts;
    ticks += 3U; // Check that poll deadlines do not drift with transfer duration.
    if (std::strcmp(scenario, "timeout") == 0 ||
        (std::strcmp(scenario, "recover") == 0 && attempts == 1U)) { return HAL_TIMEOUT; }
    const uint8_t frame[] = {0xA5, 0x5A, 1, 0x30, 0xED, 0xEC, 0xFF, 0}; // -1250000 uA
    std::memcpy(rx, frame, sizeof(frame));
    if (std::strcmp(scenario, "unavailable") == 0) { rx[2] = 0U; }
    rx[7] = current_frame_crc(rx, 7U);
    if (std::strcmp(scenario, "bad_frame") == 0) { rx[4] ^= 1U; }
    return HAL_OK;
}
TaskHandle_t xTaskCreateStatic(TaskFunction_t function, const char *, uint32_t stack_depth,
                              void *argument, UBaseType_t priority, StackType_t *, StaticTask_t *control)
{
    assert(stack_depth == 512U && priority == tskIDLE_PRIORITY + 1U);
    if (std::strcmp(scenario, "task_failure") == 0) { return nullptr; }
    worker = function;
    worker_argument = argument;
    return running_task = control;
}
void vTaskDelayUntil(TickType_t *last, TickType_t interval)
{
    assert(cs_high && mutex->owner == nullptr && depth == 0U);
    assert(interval == 500U && *last == delays * 500U);
    *last += interval;
    ticks = *last;
    if (++delays == cycles) { std::longjmp(finished, 1); }
}
sample_timestamp_t sample_clock_now(void)
{
    sample_timestamp_t timestamp{};
    timestamp.elapsed_ms = ticks;
    return timestamp;
}
bool logger_submit(const log_record_t *record)
{
    assert(cs_high && mutex->owner == nullptr && depth == 0U);
    assert(record->source == LOG_SOURCE_CURRENT);
    if (std::strcmp(scenario, "reject") == 0) { return false; }
    records.push_back(*record);
    return true;
}
}

static void test_protocol()
{
    const uint8_t check[] = "123456789";
    assert(current_frame_crc(check, 9) == 0xF4U); // Standard CRC-8/SMBUS check vector.
    const uint32_t bits[] = {0, 1250000, 0xFFECED30U, 0x80000000U, 0x7FFFFFFFU};
    const int32_t expected[] = {0, 1250000, -1250000, INT32_MIN, INT32_MAX};
    for (unsigned i = 0; i < 5; ++i) {
        uint8_t frame[] = {0xA5, 0x5A, 1, (uint8_t)bits[i], (uint8_t)(bits[i] >> 8),
                           (uint8_t)(bits[i] >> 16), (uint8_t)(bits[i] >> 24), 0};
        frame[7] = current_frame_crc(frame, 7);
        current_measurement_t out{42};
        assert(current_decode_frame(frame, 8, &out) == CURRENT_FRAME_VALID);
        assert(out.current_ua == expected[i]);
        for (unsigned byte = 0; byte < 8; ++byte) {
            frame[byte] ^= 1;
            out.current_ua = 42;
            assert(current_decode_frame(frame, 8, &out) == CURRENT_FRAME_INVALID);
            assert(out.current_ua == 42);
            frame[byte] ^= 1;
        }
        assert(current_decode_frame(nullptr, 8, &out) == CURRENT_FRAME_INVALID);
        assert(current_decode_frame(frame, 8, nullptr) == CURRENT_FRAME_INVALID);
        assert(current_decode_frame(frame, 7, &out) == CURRENT_FRAME_INVALID);
        assert(current_decode_frame(frame, 9, &out) == CURRENT_FRAME_INVALID);
        frame[2] = 0;
        frame[7] = current_frame_crc(frame, 7);
        assert(current_decode_frame(frame, 8, &out) == CURRENT_FRAME_UNAVAILABLE);
        frame[2] = 2;
        frame[7] = current_frame_crc(frame, 7);
        assert(current_decode_frame(frame, 8, &out) == CURRENT_FRAME_INVALID);
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    scenario = argv[1];
    if (std::strcmp(scenario, "protocol") == 0) {
        test_protocol();
    } else {
        spi.Instance = SPI2;
        spi.State = HAL_SPI_STATE_READY;
        spi.Init.Mode = SPI_MODE_MASTER;
        spi.Init.Direction = SPI_DIRECTION_2LINES;
        spi.Init.DataSize = SPI_DATASIZE_8BIT;
        spi.Init.NSS = SPI_NSS_SOFT;
        if (std::strcmp(scenario, "configuration") == 0) {
            assert(!current_start_task(nullptr, &cs, 0x1000, 500));
            assert(!current_start_task(&spi, nullptr, 0x1000, 500));
            assert(!current_start_task(&spi, &cs, 0, 500));
            assert(!current_start_task(&spi, &cs, 3, 500));
            assert(!current_start_task(&spi, &cs, 0x1000, 0));
            spi.Init.DataSize = 4;
            assert(!current_start_task(&spi, &cs, 0x1000, 500));
            spi.Init.DataSize = 8;
            spi.State = HAL_SPI_STATE_RESET;
            assert(!current_start_task(&spi, &cs, 0x1000, 500));
            assert(worker == nullptr);
        } else {
            bool started = current_start_task(&spi, &cs, 0x1000, 500);
            current_status_t state{};
            current_get_status(nullptr);
            current_get_status(&state);
            if (std::strcmp(scenario, "task_failure") == 0 ||
                std::strcmp(scenario, "mutex_failure") == 0) {
                assert(!started && state.failed && worker == nullptr);
            } else {
                assert(started && !state.failed);
                assert(!current_start_task(&spi, &cs, 0x1000, 500));
                cycles = std::strcmp(scenario, "recover") == 0 ? 2U : 1U;
                if (setjmp(finished) == 0) { worker(worker_argument); }
                current_get_status(&state);
                assert(state.active && !state.failed && depth == 0U);
                if (std::strcmp(scenario, "normal") == 0 || cycles == 2U) {
                    assert(records.size() == 1 && state.valid_readings == 1);
                    assert(records[0].data.current.current_ua == -1250000);
                    assert(records[0].timestamp.elapsed_ms == (cycles == 2U ? 503U : 3U));
                } else {
                    assert(records.empty());
                }
                assert(state.transfer_errors == (std::strcmp(scenario, "timeout") == 0 ||
                    std::strcmp(scenario, "lock_failure") == 0 || cycles == 2U ? 1U : 0U));
                assert(state.invalid_frames == (std::strcmp(scenario, "bad_frame") == 0 ? 1U : 0U));
                assert(state.unavailable_readings == (std::strcmp(scenario, "unavailable") == 0 ? 1U : 0U));
                assert(state.rejected_records == (std::strcmp(scenario, "reject") == 0 ? 1U : 0U));
                assert(selections == releases && cs_high);
            }
        }
    }
    std::printf("PASS: current %s\n", scenario);
}
