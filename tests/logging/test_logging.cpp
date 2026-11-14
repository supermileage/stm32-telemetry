#include "logging/csv_format.h"
#include "logging/logger.h"
#include "storage/storage.h"
#include "queue.h"
#include "task.h"
#include "ffconf.h"

#include <cassert>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

static std::set<std::string> directories;
static std::map<std::string, std::string> files;
static std::vector<std::string> handles;
static bool in_logger_task;
static unsigned critical_depth;
static unsigned open_calls;
static unsigned open_files;
static unsigned write_calls;
static unsigned sync_calls;
static unsigned close_calls;
static unsigned unmount_calls;
static FRESULT open_error = FR_OK;
static FRESULT write_error = FR_OK;
static FRESULT sync_error = FR_OK;
static FRESULT close_error = FR_OK;
static unsigned first_failed_write = 1U;
static unsigned first_failed_open = 1U;
static uint32_t records_at_periodic_sync;
static TickType_t record_processing_ticks;
static bool short_write;
static bool stop_after_sync;
static TaskFunction_t worker;
static void *worker_argument;
static TickType_t ticks;
static std::jmp_buf suspended;
static constexpr unsigned SensorFileCount = 5U;

static void check_io_owner()
{
    assert(in_logger_task && critical_depth == 0U);
}

extern "C" void test_enter_critical(void) { ++critical_depth; }
extern "C" void test_exit_critical(void) { assert(critical_depth > 0U); --critical_depth; }

extern "C" QueueHandle_t xQueueCreateStatic(UBaseType_t capacity, UBaseType_t item_size,
                                            uint8_t *storage, StaticQueue_t *control)
{
    *control = {storage, capacity, item_size, 0U, 0U};
    return control;
}

extern "C" BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait)
{
    assert(wait == 0U);
    if (queue->count == queue->capacity) {
        return pdFALSE;
    }
    UBaseType_t tail = (queue->head + queue->count) % queue->capacity;
    std::memcpy(queue->storage + tail * queue->item_size, item, queue->item_size);
    ++queue->count;
    return pdPASS;
}

extern "C" BaseType_t xQueueReceive(QueueHandle_t queue, void *out, TickType_t wait)
{
    assert(in_logger_task);
    if (queue->count == 0U) {
        ticks += wait;
        assert(ticks < 10000U);
        return pdFALSE;
    }
    std::memcpy(out, queue->storage + queue->head * queue->item_size, queue->item_size);
    queue->head = (queue->head + 1U) % queue->capacity;
    --queue->count;
    ticks += record_processing_ticks;
    return pdPASS;
}

extern "C" BaseType_t xQueueReset(QueueHandle_t queue)
{
    queue->head = queue->count = 0U;
    return pdPASS;
}
extern "C" UBaseType_t uxQueueMessagesWaiting(QueueHandle_t queue) { return queue->count; }
extern "C" TickType_t xTaskGetTickCount(void) { return ticks; }

extern "C" TaskHandle_t xTaskCreateStatic(TaskFunction_t function, const char *name,
                                          uint32_t depth, void *argument, UBaseType_t priority,
                                          StackType_t *stack, StaticTask_t *control)
{
    (void)name;
    (void)depth;
    (void)priority;
    (void)stack;
    assert(worker == nullptr);
    worker = function;
    worker_argument = argument;
    return control;
}

extern "C" void vTaskSuspend(TaskHandle_t task)
{
    assert(task == nullptr);
    std::longjmp(suspended, 1);
}

FRESULT storage_mount(void) { check_io_owner(); return FR_OK; }
FRESULT storage_unmount(void)
{
    check_io_owner();
    ++unmount_calls;
    return FR_OK;
}

extern "C" FRESULT f_mkdir(const char *path)
{
    check_io_owner();
    if (directories.count(path) != 0U || files.count(path) != 0U) {
        return FR_EXIST;
    }
    std::string name(path);
    size_t slash = name.find_last_of('/');
    if (slash > 2U && directories.count(name.substr(0U, slash)) == 0U) {
        return FR_NO_PATH;
    }
    directories.insert(path);
    return FR_OK;
}

extern "C" FRESULT f_open(FIL *file, const char *path, BYTE mode)
{
    check_io_owner();
    assert(mode == (FA_WRITE | FA_CREATE_NEW));
    ++open_calls;
    if (open_error != FR_OK && open_calls >= first_failed_open) {
        return open_error;
    }
    if (files.count(path) != 0U) {
        return FR_EXIST;
    }
    // Match the real FatFs limit so an extra sensor cannot silently break startup.
    assert(_FS_LOCK == 0U || open_files < _FS_LOCK);
    ++open_files;
    file->id = static_cast<unsigned>(handles.size());
    handles.emplace_back(path);
    files[path] = "";
    file->open = 1U;
    return FR_OK;
}

extern "C" FRESULT f_write(FIL *file, const void *data, UINT length, UINT *written)
{
    check_io_owner();
    assert(file->open == 1U);
    ++write_calls;
    if (write_error != FR_OK && write_calls >= first_failed_write) {
        *written = 0U;
        return write_error;
    }
    *written = short_write && write_calls >= first_failed_write ? length / 2U : length;
    files[handles[file->id]].append(static_cast<const char *>(data), *written);
    return FR_OK;
}

extern "C" FRESULT f_sync(FIL *file)
{
    check_io_owner();
    assert(file->open == 1U);
    ++sync_calls;
    if (sync_error != FR_OK) {
        return sync_error;
    }
    if (stop_after_sync && sync_calls == SensorFileCount + 1U) {
        logger_status_t snapshot;
        logger_get_status(&snapshot);
        records_at_periodic_sync = snapshot.processed_records;
        assert(logger_request_stop());
    }
    return FR_OK;
}

extern "C" FRESULT f_close(FIL *file)
{
    check_io_owner();
    assert(file->open == 1U);
    ++close_calls;
    if (close_error == FR_OK) {
        file->open = 0U;
        assert(open_files > 0U);
        --open_files;
    }
    return close_error;
}

static void run_worker()
{
    assert(worker != nullptr && !in_logger_task);
    in_logger_task = true;
    if (setjmp(suspended) == 0) {
        worker(worker_argument);
        assert(false);
    }
    in_logger_task = false;
    assert(critical_depth == 0U);
}

static log_record_t gps_record()
{
    log_record_t record{};
    record.source = LOG_SOURCE_GPS;
    record.timestamp = {1000U, {2025, 1, 1, 0, 0, 0, 123}, SAMPLE_TIME_RTC};
    record.data.gps = {true, true, 48117300, 11516666, 11523, 84400, true};
    return record;
}

static logger_status_t status()
{
    logger_status_t result;
    logger_get_status(&result);
    return result;
}

static void test_recording(bool periodic)
{
    files["0:/LOG00000.BIN"] = "earlier recording";
    log_record_t record = gps_record();
    logger_start_task();
    assert(open_calls == 0U);
    assert(logger_submit(&record));
    record.timestamp.elapsed_ms = 9999U;
    record.data.gps.fix_valid = false;
    if (periodic) {
        stop_after_sync = true;
    } else {
        assert(logger_request_stop());
        assert(!logger_submit(&record));
    }
    run_worker();
    logger_status_t result = status();
    assert(result.state == LOGGER_STOPPED && result.filesystem_error == FR_OK);
    assert(result.accepted_records == 1U && result.processed_records == 1U);
    assert(result.synced_records == 1U && unmount_calls == 1U);
    assert(std::strcmp(result.path, "0:/LOGS/RUN00001") == 0);
    assert(files["0:/LOGS/RUN00001/GPS.CSV"] == std::string(GNSS_CSV_HEADER) +
           "\n1000,2025-01-01T00:00:00.123Z,RTC,1,1,48117300,11516666,11523,84400,1\n");
    assert(files["0:/LOGS/RUN00001/FCC.CSV"] == std::string(FCC_CSV_HEADER) + "\n");
    assert(files["0:/LOG00000.BIN"] == "earlier recording");
    assert(files["0:/LOGS/RUN00001/IMU.CSV"] == std::string(IMU_CSV_HEADER) + "\n");
    assert(files["0:/LOGS/RUN00001/BMS.CSV"] == std::string(BMS_CSV_HEADER) + "\n");
    assert(files["0:/LOGS/RUN00001/CURRENT.CSV"] == std::string(CURRENT_CSV_HEADER) + "\n");
    assert(open_calls == SensorFileCount && close_calls == SensorFileCount);
    assert(sync_calls == SensorFileCount + (periodic ? 1U : 0U));
}

static void test_folders()
{
    directories.insert("0:/LOGS");
    directories.insert("0:/LOGS/RUN00001");
    files["0:/LOGS/RUN00002"] = "occupied name";
    logger_start_task();
    assert(logger_request_stop());
    run_worker();
    assert(status().state == LOGGER_STOPPED);
    assert(std::strcmp(status().path, "0:/LOGS/RUN00003") == 0);
    assert(files["0:/LOGS/RUN00002"] == "occupied name");
}

static void test_invalid_records()
{
    logger_start_task();
    log_record_t record = gps_record();
    record.source = static_cast<sensor_source_t>(999);
    assert(!logger_submit(&record));
    assert(!logger_submit(nullptr));
    record = gps_record();
    assert(logger_submit(&record));
    assert(open_calls == 0U && directories.empty());
    assert(status().invalid_records == 2U && status().accepted_records == 1U);
    assert(logger_request_stop());
    run_worker();
    assert(status().state == LOGGER_STOPPED);
}

static void test_failure(const char *kind)
{
    logger_start_task();
    log_record_t record = gps_record();
    assert(logger_submit(&record));
    assert(logger_request_stop());
    FRESULT expected = FR_DISK_ERR;
    if (std::strcmp(kind, "root_file") == 0) {
        files["0:/LOGS"] = "keep this file";
        expected = FR_NO_PATH;
    } else if (std::strcmp(kind, "open_failure") == 0) {
        open_error = FR_DISK_ERR;
    } else if (std::strcmp(kind, "second_open_failure") == 0) {
        open_error = FR_DISK_ERR;
        first_failed_open = 2U;
    } else if (std::strcmp(kind, "second_header_write_failure") == 0) {
        write_error = FR_DISK_ERR;
        first_failed_write = 2U;
    } else if (std::strcmp(kind, "header_sync_failure") == 0) {
        sync_error = FR_DISK_ERR;
        close_error = FR_DENIED;
    } else if (std::strcmp(kind, "write_failure") == 0) {
        write_error = FR_DISK_ERR;
        first_failed_write = SensorFileCount + 1U;
    } else if (std::strcmp(kind, "short_write") == 0) {
        short_write = true;
        first_failed_write = SensorFileCount + 1U;
        close_error = FR_DISK_ERR;
        expected = FR_DENIED;
    } else if (std::strcmp(kind, "close_failure") == 0) {
        close_error = FR_DISK_ERR;
    } else {
        assert(false);
    }
    run_worker();
    assert(status().state == LOGGER_FAILED && status().filesystem_error == expected);
    assert(unmount_calls == 1U && status().synced_records == 0U);
    assert(close_calls == handles.size());
    if (std::strcmp(kind, "write_failure") == 0 || std::strcmp(kind, "short_write") == 0) {
        assert(write_calls == SensorFileCount + 1U && status().processed_records == 1U);
    }
}

static void test_formatting()
{
    logger_start_task();
    log_record_t record = gps_record();
    record.timestamp = {4294967300ULL, {}, SAMPLE_TIME_UNSYNCED};
    record.data.gps = {};
    assert(logger_submit(&record));

    record = gps_record();
    record.data.gps = {true, false, -49274166, -123185333, 0, 0, true};
    assert(logger_submit(&record));

    record.source = LOG_SOURCE_FCC;
    record.data.fcc = {3U, 25500, 29970, 3000, 68000, 50000, 12000};
    assert(logger_submit(&record));
    // Check signed values and a row longer than either sensor's usual sample.
    record.timestamp = {UINT64_MAX, {}, SAMPLE_TIME_UNSYNCED};
    record.data.fcc = {255U, INT32_MIN, INT32_MAX, INT32_MIN,
                       INT32_MAX, INT32_MIN, INT32_MAX};
    assert(logger_submit(&record));
    assert(logger_request_stop());
    run_worker();

    assert(status().state == LOGGER_STOPPED);
    assert(status().accepted_records == 4U && status().synced_records == 4U);
    assert(files["0:/LOGS/RUN00001/GPS.CSV"] == std::string(GNSS_CSV_HEADER) +
        "\n4294967300,,UNSYNCED,0,0,0,0,0,0,0\n"
        "1000,2025-01-01T00:00:00.123Z,RTC,1,0,-49274166,-123185333,0,0,1\n");
    assert(files["0:/LOGS/RUN00001/FCC.CSV"] == std::string(FCC_CSV_HEADER) +
        "\n1000,2025-01-01T00:00:00.123Z,RTC,3,25500,29970,3000,68000,50000,12000\n"
        "18446744073709551615,,UNSYNCED,255,-2147483648,2147483647,-2147483648,"
        "2147483647,-2147483648,2147483647\n");
    // GPS and FCC rows are buffered; the unused IMU file has only its header.
    assert(write_calls == SensorFileCount + 2U && close_calls == SensorFileCount);
}

static void test_timestamp()
{
    auto timestamp = gps_record().timestamp;
    char text[64];
    const int length = csv_format_timestamp(&timestamp, text, sizeof(text));
    assert(length > 0 && static_cast<size_t>(length) == std::strlen(text));
    assert(csv_format_timestamp(&timestamp, text, static_cast<size_t>(length)) == -1);
    assert(csv_format_timestamp(&timestamp, text, static_cast<size_t>(length) + 1U) == length);
    assert(csv_format_timestamp(nullptr, text, sizeof(text)) == -1);
    assert(csv_format_timestamp(&timestamp, nullptr, sizeof(text)) == -1);
    assert(csv_format_timestamp(&timestamp, text, 0U) == -1);
    timestamp.utc.month = 2U;
    timestamp.utc.day = 29U;
    assert(csv_format_timestamp(&timestamp, text, sizeof(text)) == -1);
    timestamp.utc.year = 2024U;
    assert(csv_format_timestamp(&timestamp, text, sizeof(text)) > 0);
    timestamp.utc.millisecond = 1000U;
    assert(csv_format_timestamp(&timestamp, text, sizeof(text)) == -1);
}

static void test_full_queue()
{
    logger_start_task();
    record_processing_ticks = 20U;
    auto record = gps_record();
    for (unsigned i = 0; i < LOGGER_QUEUE_DEPTH; ++i) {
        assert(logger_submit(&record));
    }
    assert(!logger_submit(&record));
    assert(!logger_request_stop());
    assert(status().state == LOGGER_STARTING);
    assert(status().dropped_records == 1U);
    stop_after_sync = true;
    run_worker();
    assert(status().state == LOGGER_STOPPED);
    assert(status().synced_records == LOGGER_QUEUE_DEPTH);
    assert(records_at_periodic_sync > 0U && records_at_periodic_sync < LOGGER_QUEUE_DEPTH);
}

static void test_bms_recording()
{
    logger_start_task();
    log_record_t record{};
    record.source = LOG_SOURCE_BMS;
    record.timestamp.elapsed_ms = 42;
    record.data.bms.can_id = 0x281;
    record.data.bms.length = 5;
    const uint8_t payload[] = {1, 224, 0, 123, 150};
    std::memcpy(record.data.bms.raw, payload, sizeof(payload));
    record.data.bms.pack_voltage_mv = 48000;
    record.data.bms.pack_current_ma = 12300;
    record.data.bms.soc_permille = 750;
    assert(logger_submit(&record));
    assert(logger_request_stop());
    run_worker();
    assert(status().state == LOGGER_STOPPED && status().synced_records == 1);
    assert(files["0:/LOGS/RUN00001/BMS.CSV"] == std::string(BMS_CSV_HEADER) +
           "\n42,,UNSYNCED,0x281,01E0007B96,,,,48000,12300,750,,,,,,,\n");
    assert(files["0:/LOGS/RUN00001/GPS.CSV"] == std::string(GNSS_CSV_HEADER) + "\n");
    assert(files["0:/LOGS/RUN00001/IMU.CSV"] == std::string(IMU_CSV_HEADER) + "\n");
    assert(files["0:/LOGS/RUN00001/FCC.CSV"] == std::string(FCC_CSV_HEADER) + "\n");
    assert(open_calls == SensorFileCount && close_calls == SensorFileCount);
}

static void test_current_recording()
{
    logger_start_task();
    log_record_t record{};
    record.source = LOG_SOURCE_CURRENT;
    record.timestamp.elapsed_ms = 500U;
    const int32_t readings[] = {0, 1250000, -1250000, INT32_MIN, INT32_MAX};
    std::string expected = std::string(CURRENT_CSV_HEADER) + "\n";
    for (int32_t value : readings) {
        record.data.current.current_ua = value;
        assert(logger_submit(&record));
        expected += "500,,UNSYNCED," + std::to_string(value) + "\n";
    }
    // The queue must own its copies, even after the producer reuses its record.
    record.data.current.current_ua = 42;
    assert(logger_request_stop());
    run_worker();
    assert(status().state == LOGGER_STOPPED && status().synced_records == 5U);
    assert(files["0:/LOGS/RUN00001/CURRENT.CSV"] == expected);
    assert(files["0:/LOGS/RUN00001/GPS.CSV"] == std::string(GNSS_CSV_HEADER) + "\n");
    assert(open_calls == SensorFileCount && close_calls == SensorFileCount);

    char text[CSV_ROW_CAPACITY];
    int length = current_csv_format(&record, text, sizeof(text));
    assert(length > 0);
    assert(current_csv_format(&record, text, (size_t)length) == -1);
    assert(current_csv_format(&record, text, (size_t)length + 1U) == length);
    assert(current_csv_format(&record, nullptr, sizeof(text)) == -1);
    assert(current_csv_format(&record, text, 0U) == -1);
    assert(current_csv_format(nullptr, text, sizeof(text)) == -1);
    record.source = LOG_SOURCE_GPS;
    assert(current_csv_format(&record, text, sizeof(text)) == -1);
}

int main(int argc, char **argv)
{
    assert(argc >= 2);
    if (std::strcmp(argv[1], "recording") == 0) {
        test_recording(false);
    } else if (std::strcmp(argv[1], "periodic_sync") == 0) {
        test_recording(true);
    } else if (std::strcmp(argv[1], "folders") == 0) {
        test_folders();
    } else if (std::strcmp(argv[1], "invalid_records") == 0) {
        test_invalid_records();
    } else if (std::strcmp(argv[1], "formatting") == 0) {
        test_formatting();
    } else if (std::strcmp(argv[1], "timestamp") == 0) {
        test_timestamp();
    } else if (std::strcmp(argv[1], "full_queue") == 0) {
        test_full_queue();
    } else if (std::strcmp(argv[1], "bms") == 0) {
        test_bms_recording();
    } else if (std::strcmp(argv[1], "current") == 0) {
        test_current_recording();
    } else if (std::strcmp(argv[1], "date") == 0) {
        assert(argc == 10);
        sample_timestamp_t timestamp{123U, {
            static_cast<uint16_t>(std::strtoul(argv[2], nullptr, 10)),
            static_cast<uint8_t>(std::strtoul(argv[3], nullptr, 10)),
            static_cast<uint8_t>(std::strtoul(argv[4], nullptr, 10)),
            static_cast<uint8_t>(std::strtoul(argv[5], nullptr, 10)),
            static_cast<uint8_t>(std::strtoul(argv[6], nullptr, 10)),
            static_cast<uint8_t>(std::strtoul(argv[7], nullptr, 10)),
            static_cast<uint16_t>(std::strtoul(argv[8], nullptr, 10))
        }, SAMPLE_TIME_RTC};
        char text[128];
        assert(csv_format_timestamp(&timestamp, text, sizeof(text)) > 0);
        assert(text == std::string("123,") + argv[9] + ",RTC");
    } else {
        test_failure(argv[1]);
    }
    std::printf("PASS: %s\n", argv[1]);
}
