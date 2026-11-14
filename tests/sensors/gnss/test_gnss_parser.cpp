#include "sensors/gnss/gnss_parser.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <type_traits>

static_assert(!std::is_copy_constructible_v<GnssParser>);

static gnss_parse_result_t feed_text(GnssParser &parser, const char *text, gnss_sample_t &out)
{
    gnss_parse_result_t result = GNSS_PARSE_NONE;
    for (const char *p = text; *p; ++p) {
        const auto next = parser.feed(static_cast<uint8_t>(*p), out);
        if (next != GNSS_PARSE_NONE) result = next;
    }
    return result;
}

static gnss_parse_result_t feed_sentence(GnssParser &parser, const char *body, gnss_sample_t &out)
{
    char line[160];
    unsigned checksum = 0U;
    for (const char *p = body; *p; ++p) checksum ^= static_cast<unsigned char>(*p);
    std::snprintf(line, sizeof(line), "$%s*%02X\r\n", body, checksum);
    return feed_text(parser, line, out);
}

static gnss_parse_result_t feed_rmc(GnssParser &parser, const char *talker,
    const char *time, char valid, const char *date, gnss_sample_t &out)
{
    char body[128];
    const int size = std::snprintf(body, sizeof(body),
        "%sRMC,%s,%c,4807.038,N,01131.000,E,022.4,084.4,%s,003.1,W", talker, time, valid, date);
    assert(size > 0 && static_cast<size_t>(size) < sizeof(body));
    return feed_sentence(parser, body, out);
}

static void test_first_fix()
{
    GnssParser parser;
    gnss_sample_t sample;
    assert(feed_rmc(parser, "GP", "000000.123456", 'A', "010125", sample) == GNSS_PARSE_RECORD);
    assert(sample.utc_valid && sample.utc.year == 2025U && sample.utc.month == 1U);
    assert(sample.utc.day == 1U && sample.utc.hour == 0U && sample.utc.millisecond == 123U);
    assert(sample.measurement.fix_valid);
    assert(sample.measurement.latitude_udeg == 48117300);
    assert(sample.measurement.longitude_udeg == 11516666);
    assert(sample.measurement.speed_valid && sample.measurement.speed_mm_s == 11523);
    assert(sample.measurement.course_valid && sample.measurement.course_mdeg == 84400);
    // The parser does not set the RTC. The GNSS task handles that.
    assert(feed_rmc(parser, "GN", "000000.123456", 'A', "010125", sample) == GNSS_PARSE_RECORD);
    assert(sample.utc_valid && sample.utc.millisecond == 123U);
}

static void test_normalized_values()
{
    struct Case {
        const char *latitude;
        const char *longitude;
        const char *speed;
        bool fix_valid;
        bool speed_valid;
        int32_t latitude_udeg;
        int32_t longitude_udeg;
        int32_t speed_mm_s;
    };
    const Case cases[] = {
        {"4807.038", "01131.000", "022.4", true, true, -48117300, -11516666, 11523},
        {"9000.000", "18000.000", "0", true, true, -90000000, -180000000, 0},
        {"0000.000", "00000.000", "1", true, true, 0, 0, 514},
        {"0000.000000001", "00000.000000001", "0.000000001", true, true, 0, 0, 0},
        {"1259.9999", "01259.9999", "", true, false, -12999998, -12999998, 0},
        {"4807.038", "01131.000", "-1", true, false, -48117300, -11516666, 0},
        {"4807.038", "01131.000", "2147483647", true, false, -48117300, -11516666, 0},
        {"", "01131.000", "1", false, false, 0, 0, 0},
        {"4807.038", "", "1", false, false, 0, 0, 0},
        {"4860.000", "01131.000", "1", false, false, 0, 0, 0},
        {"9000.001", "01131.000", "1", false, false, 0, 0, 0},
        {"9100.000", "01131.000", "1", false, false, 0, 0, 0},
        {"4807.038", "18000.001", "1", false, false, 0, 0, 0}
    };
    GnssParser parser;
    gnss_sample_t sample;
    for (const auto &test : cases) {
        char body[128];
        std::snprintf(body, sizeof(body),
            "GNRMC,000000,A,%s,S,%s,W,%s,084.4,010125,003.1,W",
            test.latitude, test.longitude, test.speed);
        assert(feed_sentence(parser, body, sample) == GNSS_PARSE_RECORD);
        assert(sample.utc_valid);
        const auto &measurement = sample.measurement;
        assert(measurement.fix_valid == test.fix_valid);
        assert(measurement.speed_valid == test.speed_valid);
        assert(measurement.latitude_udeg == test.latitude_udeg);
        assert(measurement.longitude_udeg == test.longitude_udeg);
        assert(measurement.speed_mm_s == test.speed_mm_s);
    }
}

static void test_course()
{
    struct Case { const char *course; bool valid; int32_t mdeg; };
    const Case cases[] = {
        {"084.4", true, 84400}, {"0", true, 0}, {"360", true, 0},
        {"360.0000", true, 0}, {"359.9999", true, 359999},
        {"0.0001", true, 0}, {"0.000000001", true, 0},
        {"", false, 0}, {"-0.001", false, 0},
        {"360.0001", false, 0}, {"361", false, 0}, {"2147483647", false, 0}
    };
    GnssParser parser;
    gnss_sample_t sample;
    for (const auto &test : cases) {
        char body[128];
        std::snprintf(body, sizeof(body),
            "GNRMC,000000,A,4807.038,N,01131.000,E,022.4,%s,010125,003.1,W", test.course);
        assert(feed_sentence(parser, body, sample) == GNSS_PARSE_RECORD);
        assert(sample.utc_valid && sample.measurement.fix_valid && sample.measurement.speed_valid);
        assert(sample.measurement.speed_mm_s == 11523);
        assert(sample.measurement.course_valid == test.valid);
        assert(sample.measurement.course_mdeg == test.mdeg);
    }
    assert(feed_rmc(parser, "GN", "000000", 'V', "010125", sample) == GNSS_PARSE_RECORD);
    assert(!sample.measurement.course_valid && sample.measurement.course_mdeg == 0);
    assert(!sample.measurement.speed_valid && sample.measurement.speed_mm_s == 0);
}

static void test_invalid_time()
{
    const char *dates[] = {"310226", "290225", "000125", "011325", "010125",
                          "010125", "010125", "", "010180", "311299"};
    const char *times[] = {"000000", "000000", "000000", "000000", "240000",
                          "006000", "000060", "000000", "000000", "000000"};
    GnssParser parser;
    gnss_sample_t sample;
    for (size_t i = 0U; i < sizeof(dates) / sizeof(dates[0]); ++i) {
        assert(feed_rmc(parser, "GN", times[i], 'A', dates[i], sample) == GNSS_PARSE_RECORD);
        assert(!sample.utc_valid && sample.utc.year == 0U);
    }
    assert(feed_rmc(parser, "GP", "000000", 'V', "010125", sample) == GNSS_PARSE_RECORD);
    assert(!sample.utc_valid && !sample.measurement.fix_valid);
}

static void test_damaged_sentences()
{
    GnssParser parser;
    gnss_sample_t sample{};
    sample.utc.year = 2099U;
    assert(feed_text(parser, "$GPRMC,000000,A\r\n", sample) == GNSS_PARSE_INVALID);
    assert(sample.utc.year == 2099U);
    assert(feed_text(parser, "$GPRMC,broken*00\r\n", sample) == GNSS_PARSE_INVALID);
    assert(feed_sentence(parser, "GPRMC,broken", sample) == GNSS_PARSE_INVALID);
    assert(feed_sentence(parser, "GPTXT,01,01,02,example", sample) == GNSS_PARSE_NONE);
}

static void test_recovery()
{
    GnssParser parser;
    gnss_sample_t sample;
    assert(parser.feed('$', sample) == GNSS_PARSE_NONE);
    for (size_t i = 1U; i < GnssParser::LineCapacity - 1U; ++i) {
        assert(parser.feed('X', sample) == GNSS_PARSE_NONE);
    }
    assert(parser.feed('X', sample) == GNSS_PARSE_OVERLONG);
    assert(feed_text(parser, "$partial", sample) == GNSS_PARSE_NONE);
    assert(parser.feed(0x80U, sample) == GNSS_PARSE_INVALID);
    assert(feed_text(parser, "$partial", sample) == GNSS_PARSE_NONE);
    parser.reset();
    assert(feed_text(parser, "suffix\r\n", sample) == GNSS_PARSE_NONE);
    assert(feed_rmc(parser, "GN", "000000", 'A', "010125", sample) == GNSS_PARSE_RECORD);
}

int main(int argc, char **argv)
{
    assert(argc >= 2);
    if (std::strcmp(argv[1], "first_fix") == 0) test_first_fix();
    else if (std::strcmp(argv[1], "normalized_values") == 0) test_normalized_values();
    else if (std::strcmp(argv[1], "course") == 0) test_course();
    else if (std::strcmp(argv[1], "invalid_time") == 0) test_invalid_time();
    else if (std::strcmp(argv[1], "damaged_sentences") == 0) test_damaged_sentences();
    else if (std::strcmp(argv[1], "recovery") == 0) test_recovery();
    else if (std::strcmp(argv[1], "date") == 0) {
        assert(argc == 5);
        GnssParser parser;
        gnss_sample_t sample;
        assert(feed_rmc(parser, "GN", argv[3], 'A', argv[2], sample) == GNSS_PARSE_RECORD);
        assert(sample.utc_valid);
        const auto &utc = sample.utc;
        char text[32];
        std::snprintf(text, sizeof(text), "%04u-%02u-%02uT%02u:%02u:%02u.%03u",
            static_cast<unsigned>(utc.year), static_cast<unsigned>(utc.month),
            static_cast<unsigned>(utc.day), static_cast<unsigned>(utc.hour),
            static_cast<unsigned>(utc.minute), static_cast<unsigned>(utc.second),
            static_cast<unsigned>(utc.millisecond));
        assert(std::strcmp(text, argv[4]) == 0);
    } else return 1;
    std::printf("PASS: %s\n", argv[1]);
}
