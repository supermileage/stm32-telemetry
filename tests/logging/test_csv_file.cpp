#include "logging/csv_file.hpp"

#include <cassert>
#include <cstdio>
#include <string>
#include <type_traits>

static_assert(!std::is_copy_constructible_v<CsvFile>);

static std::string saved_bytes;
static unsigned open_calls;
static unsigned write_calls;
static unsigned sync_calls;
static unsigned close_calls;
static FRESULT next_open_result;
static FRESULT next_sync_result;
static FRESULT next_close_result;
static bool short_write;

static void reset_io()
{
    saved_bytes.clear();
    open_calls = write_calls = sync_calls = close_calls = 0U;
    next_open_result = next_sync_result = next_close_result = FR_OK;
    short_write = false;
}

extern "C" FRESULT f_open(FIL *file, const char *path, BYTE mode)
{
    assert(path != nullptr && mode == (FA_WRITE | FA_CREATE_NEW));
    ++open_calls;
    FRESULT result = next_open_result;
    next_open_result = FR_OK;
    if (result == FR_OK) {
        file->open = 1U;
    }
    return result;
}

extern "C" FRESULT f_write(FIL *file, const void *data, UINT length, UINT *written)
{
    assert(file->open == 1U);
    ++write_calls;
    *written = short_write ? length / 2U : length;
    saved_bytes.append(static_cast<const char *>(data), *written);
    short_write = false;
    return FR_OK;
}

extern "C" FRESULT f_sync(FIL *file)
{
    assert(file->open == 1U);
    ++sync_calls;
    FRESULT result = next_sync_result;
    next_sync_result = FR_OK;
    return result;
}

extern "C" FRESULT f_close(FIL *file)
{
    assert(file->open == 1U);
    ++close_calls;
    FRESULT result = next_close_result;
    next_close_result = FR_OK;
    if (result == FR_OK) {
        file->open = 0U;
    }
    return result;
}

static void test_buffering()
{
    reset_io();
    CsvFile file;
    assert(!file.is_open() && !file.dirty());
    assert(file.open("GPS.CSV", "elapsed_ms,value") == FR_OK);
    assert(file.is_open() && !file.dirty());
    assert(open_calls == 1U && write_calls == 1U && sync_calls == 1U);
    assert(saved_bytes == "elapsed_ms,value\n");
    assert(file.open("OTHER.CSV", "header") == FR_INVALID_OBJECT);

    assert(file.append("100,1") == FR_OK);
    assert(file.append("200,2") == FR_OK);
    assert(file.dirty() && write_calls == 1U);
    assert(file.sync() == FR_OK);
    assert(!file.dirty() && write_calls == 2U && sync_calls == 2U);
    assert(saved_bytes == "elapsed_ms,value\n100,1\n200,2\n");
    assert(file.append("300,3") == FR_OK);
    assert(file.close() == FR_OK);
    assert(!file.is_open() && !file.dirty());
    assert(saved_bytes == "elapsed_ms,value\n100,1\n200,2\n300,3\n");
    assert(file.close() == FR_OK && close_calls == 1U);
    std::puts("PASS: CSV buffering, sync, and close");
}

static void test_full_buffer()
{
    reset_io();
    CsvFile file;
    assert(file.open("GPS.CSV", "header") == FR_OK);
    std::string row(CsvFile::BufferSize - 1U, 'A');
    assert(file.append(row.c_str()) == FR_OK);
    assert(write_calls == 1U);
    assert(file.append("B") == FR_OK);
    assert(write_calls == 2U && file.dirty());
    assert(file.sync() == FR_OK);
    assert(saved_bytes == "header\n" + row + "\nB\n");
    assert(file.close() == FR_OK);
    std::puts("PASS: CSV full buffer flush");
}

static void test_parameters()
{
    reset_io();
    CsvFile file;
    std::string oversized(CsvFile::BufferSize, 'A');
    assert(file.append("row") == FR_INVALID_OBJECT);
    assert(file.sync() == FR_INVALID_OBJECT);
    assert(file.open(nullptr, "header") == FR_INVALID_PARAMETER);
    assert(file.open("GPS.CSV", nullptr) == FR_INVALID_PARAMETER);
    assert(file.open("GPS.CSV", "") == FR_INVALID_PARAMETER);
    assert(file.open("GPS.CSV", oversized.c_str()) == FR_INVALID_PARAMETER);
    assert(open_calls == 0U);
    assert(file.open("GPS.CSV", "header") == FR_OK);
    assert(file.append(nullptr) == FR_INVALID_PARAMETER);
    assert(file.append("") == FR_INVALID_PARAMETER);
    assert(file.append(oversized.c_str()) == FR_INVALID_PARAMETER);
    assert(file.append("valid") == FR_OK);
    assert(file.close() == FR_OK);
    std::puts("PASS: CSV parameter validation");
}

static void test_open_failure()
{
    reset_io();
    CsvFile file;
    next_open_result = FR_EXIST;
    assert(file.open("GPS.CSV", "header") == FR_EXIST);
    assert(!file.is_open() && write_calls == 0U);
    assert(file.open("OTHER.CSV", "header") == FR_OK);
    assert(file.close() == FR_OK);
    std::puts("PASS: CSV existing file protection");
}

static void test_short_write()
{
    reset_io();
    CsvFile file;
    assert(file.open("GPS.CSV", "header") == FR_OK);
    assert(file.append("100,1") == FR_OK);
    short_write = true;
    assert(file.sync() == FR_DENIED);
    assert(file.sync() == FR_DENIED);
    assert(file.append("200,2") == FR_DENIED);
    next_close_result = FR_DISK_ERR;
    assert(file.close() == FR_DENIED);
    assert(write_calls == 2U && close_calls == 1U);
    assert(file.open("OTHER.CSV", "header") == FR_DENIED);
    assert(open_calls == 1U);
    std::puts("PASS: CSV short writes preserve the first error without retrying");
}

static void test_header_sync_failure()
{
    reset_io();
    CsvFile file;
    next_sync_result = FR_DISK_ERR;
    assert(file.open("GPS.CSV", "header") == FR_DISK_ERR);
    assert(file.is_open());
    assert(file.close() == FR_DISK_ERR);
    assert(write_calls == 1U && close_calls == 1U);
    std::puts("PASS: CSV cleanup after header sync failure");
}

static void test_close_failure()
{
    reset_io();
    CsvFile file;
    assert(file.open("GPS.CSV", "header") == FR_OK);
    assert(file.append("100,1") == FR_OK);
    next_close_result = FR_DISK_ERR;
    assert(file.close() == FR_DISK_ERR);
    assert(file.close() == FR_DISK_ERR && close_calls == 1U);
    assert(file.open("OTHER.CSV", "header") == FR_DISK_ERR);
    std::puts("PASS: CSV failed close prevents reuse");
}

int main()
{
    test_buffering();
    test_full_buffer();
    test_parameters();
    test_open_failure();
    test_short_write();
    test_header_sync_failure();
    test_close_failure();
}
