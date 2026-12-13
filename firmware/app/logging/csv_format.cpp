#include "csv_format.h"

#include <cstdio>
#include <stdbool.h>

static void format_elapsed(uint64_t value, char out[21])
{
    /** Format this ourselves because nano printf cannot print 64-bit integers. */
    char reversed[20];
    size_t length = 0U;

    do {
        reversed[length++] = (char)('0' + value % 10U);
        value /= 10U;
    } while (value != 0U);

    for (size_t i = 0U; i < length; ++i) {
        out[i] = reversed[length - 1U - i];
    }

    out[length] = '\0';
}

int csv_format_timestamp(const sample_timestamp_t *timestamp, char *out, size_t capacity)
{
    if (timestamp == NULL || out == NULL || capacity == 0U) {
        return -1;
    }

    char elapsed[21];
    char utc[32] = "";
    const char *status = "UNSYNCED";

    format_elapsed(timestamp->elapsed_ms, elapsed);

    if (timestamp->status == SAMPLE_TIME_RTC) {
        const auto &calendar = timestamp->utc;
        if (!sample_calendar_is_valid(&calendar)) {
            return -1;
        }

        int length = std::snprintf(utc, sizeof(utc), "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",
            static_cast<unsigned>(calendar.year), static_cast<unsigned>(calendar.month),
            static_cast<unsigned>(calendar.day), static_cast<unsigned>(calendar.hour),
            static_cast<unsigned>(calendar.minute), static_cast<unsigned>(calendar.second),
            static_cast<unsigned>(calendar.millisecond));
        if (length < 0 || static_cast<size_t>(length) >= sizeof(utc)) {
            return -1;
        }

        status = "RTC";
    }

    int length = snprintf(out, capacity, "%s,%s,%s", elapsed, utc, status);
    return length >= 0 && (size_t)length < capacity ? length : -1;
}

int gnss_csv_format(const log_record_t *record, char *out, size_t capacity)
{
    if (record == nullptr || record->source != LOG_SOURCE_GPS) {
        return -1;
    }

    int prefix = csv_format_timestamp(&record->timestamp, out, capacity);
    if (prefix < 0) {
        return -1;
    }

    const gnss_measurement_t &measurement = record->data.gps;
    int length = snprintf(out + prefix, capacity - (size_t)prefix,
        ",%u,%u,%ld,%ld,%ld,%ld,%u",
        measurement.fix_valid ? 1U : 0U, measurement.speed_valid ? 1U : 0U,
        (long)measurement.latitude_udeg, (long)measurement.longitude_udeg,
        (long)measurement.speed_mm_s, (long)measurement.course_mdeg,
        measurement.course_valid ? 1U : 0U);
    return length >= 0 && (size_t)length < capacity - (size_t)prefix ? prefix + length : -1;
}

int imu_csv_format(const log_record_t *record, char *out, size_t capacity){
    if (record == nullptr || record->source != LOG_SOURCE_IMU) {
        return -1;
    }

    int prefix = csv_format_timestamp(&record->timestamp, out, capacity);
    if (prefix < 0) {
        return -1;
    }

    const imu_data_t &data = record->data.imu;
    uint32_t ticks = data.ticks;
    double time = data.time;
    const char *type;
    switch (data.type) {
    	case GYROSCOPE:
    		type = "GYROSCOPE";
    		break;
    	case ACCELEROMETER:
    		type = "ACCELEROMETER";
    		break;
    	case TIMESTAMP:
    		type = "TIMESTAMP";
    		break;
    	default:
    		type = "UNKNOWN type";
    		break;
    }
    uint8_t timeslot = data.timeslot;
    int32_t x = data.data.x;
    int32_t y = data.data.y;
    int32_t z = data.data.z;

    int length = snprintf(out + prefix, capacity - (size_t)prefix, ",%lu, %f, %s, %d, %ld, %ld, %ld", (unsigned long)ticks, time, type, timeslot, (long)x, (long)y, (long)z);
    return length >= 0 && (size_t)length < capacity - (size_t)prefix ? prefix + length : -1;
}

int bms_csv_format(const log_record_t *record, char *out, size_t capacity){
    if (record == nullptr || record->source != LOG_SOURCE_BMS) {
        return -1;
    }

    int prefix = csv_format_timestamp(&record->timestamp, out, capacity);
    if (prefix < 0) {
        return -1;
    }

    const bms_status_t &status = record->data.bms.bms_status;
    bool discharge_enabled = status.discharge_enabled;
    bool charge_enabled = status.charge_enabled;
    uint8_t fault_id = status.fault;

    const bms_pack_t &pack = record->data.bms.bms_pack;
    float state_of_charge = pack.state_of_charge;
    float voltage = pack.voltage;
    float current = pack.current;

    const bms_cell_t &cell = record->data.bms.bms_cell;
    float voltage_min = cell.voltage_min;
    float voltage_max = cell.voltage_max;
    float voltage_avg = cell.voltage_avg;

    const bms_temperature_t &temperature = record->data.bms.bms_temperature;
	uint8_t temperature_min = temperature.temperature_min;
	uint8_t temperature_max = temperature.temperature_max;
	uint8_t temperature_avg = temperature.temperature_avg;
	uint8_t bms_temperature = temperature.bms_temperature;

	const bms_stats_t &stats = record->data.bms.bms_stats;
	uint32_t incomplete_messages = stats.incomplete_messages;
	uint32_t logger_queue_full = stats.logger_queue_full;

    int length = snprintf(out + prefix, capacity - (size_t)prefix,
					",%s,%s,%u,%f,%f,%f,%f,%f,%f,%u,%u,%u,%u,%lu,%lu",
					discharge_enabled ? "true" : "false", charge_enabled ? "true" : "false", fault_id,
					state_of_charge, voltage, current,
					voltage_min, voltage_max, voltage_avg,
					temperature_min, temperature_max, temperature_avg, bms_temperature,
					(unsigned long) incomplete_messages, (unsigned long) logger_queue_full
				);
    return length >= 0 && (size_t)length < capacity - (size_t)prefix ? prefix + length : -1;
}

int fcc_csv_format(const log_record_t *record, char *out, size_t capacity)
{
    if (record == nullptr || record->source != LOG_SOURCE_FCC) {
        return -1;
    }
    int prefix = csv_format_timestamp(&record->timestamp, out, capacity);
    if (prefix < 0) {
        return -1;
    }
    const auto &measurement = record->data.fcc;
    int length = snprintf(out + prefix, capacity - (size_t)prefix,
        ",%u,%ld,%ld,%ld,%ld,%ld,%ld", (unsigned)measurement.error_flag,
        (long)measurement.ambient_temperature_mc, (long)measurement.fuel_cell_voltage_mv,
        (long)measurement.hydrogen_leak_voltage_mv, (long)measurement.fuel_cell_temperature_mc,
        (long)measurement.fuel_cell_current_ma, (long)measurement.battery_voltage_mv);
    return length >= 0 && (size_t)length < capacity - (size_t)prefix ? prefix + length : -1;
}

int flowmeter_csv_format(const log_record_t *record, char *out, size_t capacity){
    if (record == nullptr || record->source != LOG_SOURCE_FLOWMETER) {
        return -1;
    }

    int prefix = csv_format_timestamp(&record->timestamp, out, capacity);
    if (prefix < 0) {
        return -1;
    }

    const flowmeter_data_t &data = record->data.flowmeter;

    int length = snprintf(out + prefix, capacity - (size_t)prefix, ", %f, %f",
    		data.current_a,
			data.voltage_bus_v);
    return length >= 0 && (size_t)length < capacity - (size_t)prefix ? prefix + length : -1;
}
