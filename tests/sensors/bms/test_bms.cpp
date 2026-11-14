#include "sensors/bms/bms_task.h"
#include "sensors/bms/orion_bms.h"
#include "logging/csv_format.h"
#include "logging/logger.h"
#include "can_common.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include <cassert>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static std::string scenario;
static TaskFunction_t worker;
static std::jmp_buf finished;
static unsigned critical_depth, setup_calls, stop_calls;
static bool in_isr;
static uint64_t now = 123;
static FDCAN_HandleTypeDef can, other_can;
static std::vector<log_record_t> records;
struct Frame { FDCAN_RxHeaderTypeDef header; uint8_t data[64]; };
static std::vector<Frame> fifo;
static size_t cursor;

extern "C" void test_enter_critical(void) { ++critical_depth; }
extern "C" void test_exit_critical(void) { assert(critical_depth); --critical_depth; }
extern "C" sample_timestamp_t sample_clock_now(void)
{
    assert(in_isr);
    sample_timestamp_t time{};
    time.elapsed_ms = now++;
    return time;
}
extern "C" bool logger_submit(const log_record_t *record)
{
    assert(!in_isr && critical_depth == 0U);
    records.push_back(*record);
    return scenario != "reject";
}
extern "C" QueueHandle_t xQueueCreateStatic(UBaseType_t capacity, UBaseType_t size,
    uint8_t *storage, StaticQueue_t *control)
{
    if (scenario == "queue_failure") return nullptr;
    *control = {storage, capacity, size, 0, 0};
    return control;
}
extern "C" TaskHandle_t xTaskCreateStatic(TaskFunction_t function, const char *, uint32_t,
    void *, UBaseType_t, StackType_t *, StaticTask_t *control)
{
    if (scenario == "task_failure") return nullptr;
    worker = function;
    return control;
}
extern "C" void vTaskSuspend(TaskHandle_t) { std::longjmp(finished, 1); }
extern "C" BaseType_t xQueueSendFromISR(QueueHandle_t queue, const void *item, BaseType_t *woken)
{
    assert(in_isr);
    if (queue->count == queue->capacity) return pdFALSE;
    auto tail = (queue->head + queue->count) % queue->capacity;
    std::memcpy(queue->storage + tail * queue->item_size, item, queue->item_size);
    ++queue->count;
    *woken = pdTRUE;
    return pdPASS;
}
extern "C" BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t wait)
{
    assert(!in_isr && wait == portMAX_DELAY);
    if (queue->count == 0U) std::longjmp(finished, 1);
    std::memcpy(item, queue->storage + queue->head * queue->item_size, queue->item_size);
    queue->head = (queue->head + 1U) % queue->capacity;
    --queue->count;
    now = 9999; // Processing time must not replace the interrupt's capture time.
    return pdPASS;
}
static HAL_StatusTypeDef setup_result()
{
    ++setup_calls;
    return scenario == "startup" + std::to_string(setup_calls) ? HAL_ERROR : HAL_OK;
}
extern "C" HAL_StatusTypeDef HAL_FDCAN_ConfigFilter(FDCAN_HandleTypeDef *handle, const FDCAN_FilterTypeDef *filter)
{
    assert(handle == &can && filter->FilterID1 == 0x280 && filter->FilterID2 == 0x283);
    assert(filter->IdType == FDCAN_STANDARD_ID && filter->FilterConfig == FDCAN_FILTER_TO_RXFIFO0);
    return setup_result();
}
extern "C" HAL_StatusTypeDef HAL_FDCAN_ConfigGlobalFilter(FDCAN_HandleTypeDef *, uint32_t a,
    uint32_t b, uint32_t c, uint32_t d)
{
    assert(a == FDCAN_REJECT && b == FDCAN_REJECT && c == FDCAN_REJECT_REMOTE && d == c);
    return setup_result();
}
extern "C" HAL_StatusTypeDef HAL_FDCAN_Start(FDCAN_HandleTypeDef *) { return setup_result(); }
extern "C" HAL_StatusTypeDef HAL_FDCAN_Stop(FDCAN_HandleTypeDef *) { ++stop_calls; return HAL_OK; }
extern "C" uint32_t HAL_FDCAN_GetRxFifoFillLevel(FDCAN_HandleTypeDef *, uint32_t)
{ return static_cast<uint32_t>(fifo.size() - cursor); }
extern "C" HAL_StatusTypeDef HAL_FDCAN_GetRxMessage(FDCAN_HandleTypeDef *, uint32_t,
    FDCAN_RxHeaderTypeDef *header, uint8_t *data)
{
    if (scenario == "rx_error") return HAL_ERROR;
    const auto &frame = fifo.at(cursor++);
    *header = frame.header;
    std::memcpy(data, frame.data, frame.header.DataLength > 8 ? 64 : frame.header.DataLength);
    return HAL_OK;
}
extern "C" HAL_StatusTypeDef HAL_FDCAN_ActivateNotification(FDCAN_HandleTypeDef *handle,
    uint32_t notifications, uint32_t)
{
    assert(notifications == (FDCAN_IT_RX_FIFO0_NEW_MESSAGE | FDCAN_IT_RX_FIFO0_MESSAGE_LOST));
    auto result = setup_result();
    if (result != HAL_OK) return result;
    in_isr = true;
    HAL_FDCAN_RxFifo0Callback(&other_can, notifications);
    assert(cursor == 0);
    HAL_FDCAN_RxFifo0Callback(handle, notifications);
    in_isr = false;
    return HAL_OK;
}

static std::vector<std::string> columns(const std::string &line)
{
    std::vector<std::string> result;
    size_t start = 0, end;
    while ((end = line.find(',', start)) != std::string::npos) {
        result.push_back(line.substr(start, end - start));
        start = end + 1;
    }
    result.push_back(line.substr(start));
    return result;
}
static void check_decode_and_csv()
{
    const uint8_t payloads[4][8] = {
        {3, 0x80, 0, 0, 0, 0, 0, 0},
        {0x01, 0xE0, 0, 123, 150, 0, 0, 0},
        {0x0C, 0xE4, 0x10, 0x68, 0x0E, 0x74, 0, 0},
        {10, 40, 25, 30, 0, 0, 0, 0}
    };
    const std::vector<std::vector<std::string>> expected = {
        {"1", "1", "1"}, {"48000", "12300", "750"},
        {"3300", "4200", "3700"}, {"10", "40", "25", "30"}
    };
    for (unsigned group = 0; group < 4; ++group) {
        log_record_t record{};
        record.source = LOG_SOURCE_BMS;
        record.timestamp.elapsed_ms = 123;
        assert(orion_bms_decode(0x280 + group, payloads[group], 8, &record.data.bms));
        assert(std::memcmp(record.data.bms.raw, payloads[group], 8) == 0);
        char row[CSV_ROW_CAPACITY];
        int length = bms_csv_format(&record, row, sizeof(row));
        assert(length > 0);
        auto cells = columns(row);
        assert(cells.size() == columns(BMS_CSV_HEADER).size() && cells.size() == 18);
        assert(cells[0] == "123" && cells[1].empty() && cells[2] == "UNSYNCED");
        assert(cells[3] == "0x28" + std::to_string(group));
        assert(cells[4].size() == 16);
        for (unsigned col = 0; col < 13; ++col) {
            unsigned first = group * 3;
            assert(cells[col + 5] == (col >= first && col < first + expected[group].size()
                ? expected[group][col - first] : ""));
        }
        assert(bms_csv_format(&record, row, static_cast<size_t>(length)) == -1);
        assert(bms_csv_format(&record, row, static_cast<size_t>(length) + 1) == length);
        assert(bms_csv_format(&record, nullptr, 0) == -1);
        const size_t minimum[] = {4, 5, 6, 4};
        assert(!orion_bms_decode(0x280 + group, payloads[group], minimum[group] - 1, &record.data.bms));
        assert(orion_bms_decode(0x280 + group, payloads[group], minimum[group], &record.data.bms));
        assert(!orion_bms_decode(0x280 + group, payloads[group], 9, &record.data.bms));
        fifo.push_back({{0x280 + group, FDCAN_STANDARD_ID, FDCAN_DATA_FRAME, 8, FDCAN_CLASSIC_CAN}, {}});
        std::memcpy(fifo.back().data, payloads[group], 8);
    }
    bms_measurement_t bms{};
    uint8_t zeros[8]{};
    assert(orion_bms_decode(0x280, zeros, 8, &bms) && bms.fault_id == 0);
    zeros[1] = 0x04; // Sixth prioritized bit maps past the two reserved fault IDs.
    assert(orion_bms_decode(0x280, zeros, 8, &bms) && bms.fault_id == 8);
    zeros[0] = zeros[1] = zeros[2] = zeros[3] = 0xFF;
    assert(orion_bms_decode(0x281, zeros, 8, &bms) && bms.pack_current_ma == 6553500);
    assert(!orion_bms_decode(0x279, zeros, 8, &bms));
    assert(!orion_bms_decode(0x280, nullptr, 8, &bms));
    assert(!orion_bms_decode(0x280, zeros, 8, nullptr));
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    scenario = argv[1];
    check_decode_and_csv();
    if (scenario == "overflow") {
        fifo.assign(40, fifo.front());
    } else {
        auto bad = fifo.front();
        bad.header.DataLength = 3; fifo.push_back(bad); // Task rejects short status.
        bad.header.DataLength = 8;
        bad.header.IdType = FDCAN_EXTENDED_ID; fifo.push_back(bad);
        bad.header.IdType = FDCAN_STANDARD_ID;
        bad.header.RxFrameType = FDCAN_REMOTE_FRAME; fifo.push_back(bad);
        bad.header.RxFrameType = FDCAN_DATA_FRAME;
        bad.header.FDFormat = FDCAN_FD_CAN; fifo.push_back(bad);
        bad.header.FDFormat = FDCAN_CLASSIC_CAN;
        bad.header.DataLength = 15; fifo.push_back(bad);
        bad.header.DataLength = 8; bad.header.Identifier = 0x279; fifo.push_back(bad);
    }
    assert(!bms_start_task(nullptr));
    bool started = bms_start_task(&can);
    bms_status_t status{};
    if (scenario == "queue_failure" || scenario == "task_failure") {
        assert(!started);
        bms_get_status(&status);
        assert(status.failed && !status.active && setup_calls == 0);
    } else {
        assert(started && !bms_start_task(&can));
        if (setjmp(finished) == 0) worker(nullptr);
        bms_get_status(&status);
        if (scenario.find("startup") == 0) {
            assert(status.failed && !status.active && records.empty() && stop_calls == 1);
        } else if (scenario == "rx_error") {
            assert(status.receive_errors == 1 && records.empty());
        } else if (scenario == "overflow") {
            assert(status.received_frames == 40 && status.dropped_frames == 8);
            assert(records.size() == 32 && status.parsed_records == 32);
        } else {
            assert(status.active && !status.failed && status.received_frames == 10);
            assert(status.invalid_frames == 6 && status.dropped_frames == 0);
            assert(status.parsed_records == 4 && records.size() == 4);
            assert(status.rejected_records == (scenario == "reject" ? 4U : 0U));
            for (unsigned i = 0; i < 4; ++i) {
                assert(records[i].source == LOG_SOURCE_BMS && records[i].timestamp.elapsed_ms == 123 + i);
                assert(records[i].data.bms.can_id == 0x280 + i);
            }
        }
        if (scenario.find("startup") != 0) assert(status.fifo_lost_events == 1);
    }
    assert(critical_depth == 0);
    bms_get_status(nullptr);
    std::printf("PASS: BMS %s\n", argv[1]);
}
