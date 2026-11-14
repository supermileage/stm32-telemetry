#include "sensors/fcc/fcc_parser.hpp"
#include "logging/record.h"

#include <cassert>
#include <cstdio>
#include <type_traits>

static constexpr uint8_t packet[] = {3U, 51U, 90U, 30U, 136U, 0U, 250U, 120U};
static_assert(!std::is_copy_constructible_v<FccParser>);
static_assert(std::is_trivially_copyable_v<log_record_t>);

static void burst(FccParser &parser, uint32_t start, std::size_t count,
                  fcc_measurement_t &out)
{
    for (std::size_t i = 0; i < count; ++i) {
        assert(parser.feed(packet[i % sizeof(packet)], start + static_cast<uint32_t>(i), out)
               == FccParseResult::None);
    }
}

static void synchronize(FccParser &parser, fcc_measurement_t &out)
{
    // Begin with a partial burst, as when powering up mid-packet.
    burst(parser, 0U, 3U, out);
    assert(parser.poll(22U, out) == FccParseResult::None);
}

static void test_decoder()
{
    fcc_measurement_t out{};
    out.error_flag = 99U;
    assert(!fcc_decode_packet(nullptr, 8U, out));
    assert(!fcc_decode_packet(packet, 7U, out));
    assert(!fcc_decode_packet(packet, 9U, out));
    assert(out.error_flag == 99U);
    assert(fcc_decode_packet(packet, 8U, out));
    assert(out.error_flag == 3U);
    assert(out.ambient_temperature_mc == 25500);
    assert(out.fuel_cell_voltage_mv == 29970);
    assert(out.hydrogen_leak_voltage_mv == 3000);
    assert(out.fuel_cell_temperature_mc == 68000);
    assert(out.fuel_cell_current_ma == 50000);
    assert(out.battery_voltage_mv == 12000);

    const uint8_t extremes[] = {255U, 255U, 255U, 255U, 255U, 255U, 255U, 255U};
    assert(fcc_decode_packet(extremes, 8U, out));
    assert(out.error_flag == 255U);
    assert(out.ambient_temperature_mc == 127500);
    assert(out.fuel_cell_voltage_mv == 84915);
    assert(out.hydrogen_leak_voltage_mv == 25500);
    assert(out.fuel_cell_temperature_mc == 127500);
    assert(out.fuel_cell_current_ma == 13107000);
    assert(out.battery_voltage_mv == 25500);
    const uint8_t byte_order[] = {0U, 0U, 0U, 0U, 0U, 1U, 2U, 0U};
    assert(fcc_decode_packet(byte_order, 8U, out));
    assert(out.fuel_cell_current_ma == 51600);
    assert(out.error_flag == 0U && out.ambient_temperature_mc == 0);
    assert(out.fuel_cell_voltage_mv == 0 && out.hydrogen_leak_voltage_mv == 0);
    assert(out.fuel_cell_temperature_mc == 0 && out.battery_voltage_mv == 0);
}

static void test_framing()
{
    FccParser parser(20U);
    fcc_measurement_t out{};
    out.error_flag = 99U;
    assert(parser.poll(100U, out) == FccParseResult::None);
    synchronize(parser, out);
    assert(out.error_flag == 99U);
    burst(parser, 500U, 8U, out);
    assert(parser.poll(526U, out) == FccParseResult::None);
    assert(out.error_flag == 99U);
    assert(parser.poll(527U, out) == FccParseResult::Record);
    assert(out.error_flag == 3U);
    assert(parser.poll(600U, out) == FccParseResult::None);

    const std::size_t lengths[] = {1U, 7U, 9U, 16U, 300U};
    for (const std::size_t length : lengths) {
        out.error_flag = 99U;
        burst(parser, 1000U, length, out);
        assert(parser.poll(1400U, out) == FccParseResult::Invalid);
        assert(out.error_flag == 99U);
        burst(parser, 1500U, 8U, out);
        assert(parser.poll(1527U, out) == FccParseResult::Record);
        // Reset the timeline and prove resynchronization after errors/reset.
        parser.reset();
        synchronize(parser, out);
    }
}

static void test_feed_boundary_and_wrap()
{
    FccParser parser(20U);
    fcc_measurement_t out{};
    synchronize(parser, out);
    burst(parser, 500U, 8U, out);
    // No poll between packets: the new byte completes the prior packet.
    assert(parser.feed(packet[0], 1000U, out) == FccParseResult::Record);
    for (std::size_t i = 1U; i < 8U; ++i) {
        assert(parser.feed(packet[i], 1000U + static_cast<uint32_t>(i), out)
               == FccParseResult::None);
    }
    assert(parser.poll(1027U, out) == FccParseResult::Record);

    parser.reset();
    synchronize(parser, out);
    burst(parser, UINT32_MAX - 3U, 8U, out);
    assert(parser.poll(22U, out) == FccParseResult::None);
    assert(parser.poll(23U, out) == FccParseResult::Record);
    parser.reset();
    burst(parser, 500U, 8U, out);
    assert(parser.poll(527U, out) == FccParseResult::None);
    FccParser invalid(0U);
    assert(invalid.feed(0U, 0U, out) == FccParseResult::Invalid);
    assert(invalid.poll(20U, out) == FccParseResult::Invalid);
}

int main()
{
    test_decoder();
    test_framing();
    test_feed_boundary_and_wrap();
    std::puts("FCC decoder, fixed units, burst framing, recovery, and wrap tests passed.");
}
