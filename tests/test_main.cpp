// Unit tests for DmmParser, CsvLogger, StatsModel, and timestamps.
#include "CsvLogger.h"
#include "DmmParser.h"
#include "StatsModel.h"
#include "Timestamp.h"

#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

static int g_fails = 0;

#define CHECK(cond)                                                                      \
    do                                                                                   \
    {                                                                                    \
        if (!(cond))                                                                     \
        {                                                                                \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " #cond << "\n"; \
            ++g_fails;                                                                   \
        }                                                                                \
    } while (0)

#define CHECK_EQ(a, b)                                                                   \
    do                                                                                   \
    {                                                                                    \
        const auto _va = (a);                                                            \
        const auto _vb = (b);                                                            \
        if (!(_va == _vb))                                                               \
        {                                                                                \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " #a " == " #b    \
                      << "  (" << _va << " vs " << _vb << ")\n";                         \
            ++g_fails;                                                                   \
        }                                                                                \
    } while (0)

static bool Near(double a, double b)
{
    return std::fabs(a - b) < 1e-9;
}

static void TestManualTable()
{
    DmmParser p;

    struct Row
    {
        const char* line;
        const char* mode;
        const char* value;
        const char* units;
        DmmValueKind kind;
        bool numeric;
        double number;
    };

    // Lines reconstructed from manual page 45, with the spaces the meter
    // uses in captured logs ("AC 120.7 V").  Overload is "0L".
    const Row rows[] = {
        { "DC 3.999 V",      "DC",    "3.999",  "V",          DmmValueKind::Numeric,    true,  3.999 },
        { "DC -3.999 V",     "DC",    "-3.999", "V",          DmmValueKind::Numeric,    true, -3.999 },
        { "DC 0L",           "DC",    "OL",     "",           DmmValueKind::Overload,   false, 0.0 },
        { "AC 3.999 V",      "AC",    "3.999",  "V",          DmmValueKind::Numeric,    true,  3.999 },
        { "AC 0L",           "AC",    "OL",     "",           DmmValueKind::Overload,   false, 0.0 },
        { "DC 399.9 mV",     "DC",    "399.9",  "mV",         DmmValueKind::Numeric,    true,  399.9 },
        { "DC -399.9 mV",    "DC",    "-399.9", "mV",         DmmValueKind::Numeric,    true, -399.9 },
        { "AC 399.9 mV",     "AC",    "399.9",  "mV",         DmmValueKind::Numeric,    true,  399.9 },
        { "DC 399.9 uA",     "DC",    "399.9",  "\xc2\xb5""A", DmmValueKind::Numeric,   true,  399.9 },
        { "DC -399.9 uA",    "DC",    "-399.9", "\xc2\xb5""A", DmmValueKind::Numeric,   true, -399.9 },
        { "AC 399.9 uA",     "AC",    "399.9",  "\xc2\xb5""A", DmmValueKind::Numeric,   true,  399.9 },
        { "DC 399.9 mA",     "DC",    "399.9",  "mA",         DmmValueKind::Numeric,    true,  399.9 },
        { "DC -399.9 mA",    "DC",    "-399.9", "mA",         DmmValueKind::Numeric,    true, -399.9 },
        { "AC 399.9 mA",     "AC",    "399.9",  "mA",         DmmValueKind::Numeric,    true,  399.9 },
        { "DC 39.999 A",     "DC",    "39.999", "A",          DmmValueKind::Numeric,    true,  39.999 },
        { "DC -39.999 A",    "DC",    "-39.999","A",          DmmValueKind::Numeric,    true, -39.999 },
        { "AC 39.999 A",     "AC",    "39.999", "A",          DmmValueKind::Numeric,    true,  39.999 },
        { "RES 3.999 MOHM",  "RES",   "3.999",  "M\xce\xa9",  DmmValueKind::Numeric,    true,  3.999 },
        { "RES 399.99 OHM",  "RES",   "399.99", "\xce\xa9",   DmmValueKind::Numeric,    true,  399.99 },
        { "RES 0L",          "RES",   "OL",     "",           DmmValueKind::Overload,   false, 0.0 },
        { "BUZ SHORT",       "CONT",  "SHORT",  "",           DmmValueKind::Short,      false, 0.0 },
        { "BUZ OPEN",        "CONT",  "OPEN",   "",           DmmValueKind::Open,       false, 0.0 },
        { "DIO OPEN",        "DIODE", "OPEN",   "",           DmmValueKind::Open,       false, 0.0 },
        { "DIO SHORT",       "DIODE", "SHORT",  "",           DmmValueKind::Short,      false, 0.0 },
        { "DIO GOOD",        "DIODE", "GOOD",   "",           DmmValueKind::Good,       false, 0.0 },
        { "LOG LOW",         "LOGIC", "Low",    "",           DmmValueKind::LogicLow,   false, 0.0 },
        { "LOG HIGH",        "LOGIC", "High",   "",           DmmValueKind::LogicHigh,  false, 0.0 },
        { "LOG UNDET",       "LOGIC", "----",   "",           DmmValueKind::LogicUndef, false, 0.0 },
        { "FR 9.9999 MHz",   "FREQ",  "9.9999", "MHz",        DmmValueKind::Numeric,    true,  9.9999 },
        { "FR 9.9999 KHz",   "FREQ",  "9.9999", "KHz",        DmmValueKind::Numeric,    true,  9.9999 },
        { "CAP 99.999 uF",   "CAP",   "99.999", "\xc2\xb5""F", DmmValueKind::Numeric,   true,  99.999 },
        { "CAP 0L",          "CAP",   "OL",     "",           DmmValueKind::Overload,   false, 0.0 },
        { "IND 99.999 H",    "IND",   "99.999", "H",          DmmValueKind::Numeric,    true,  99.999 },
        { "IND 0L",          "IND",   "OL",     "",           DmmValueKind::Overload,   false, 0.0 },
        { "TEMP 0025 ^C",    "TEMP",  "0025",   "\xc2\xb0""C", DmmValueKind::Numeric,   true,  25.0 },
        { "TEMP -0025 ^C",   "TEMP",  "-0025",  "\xc2\xb0""C", DmmValueKind::Numeric,   true, -25.0 },
    };

    CHECK_EQ(static_cast<int>(sizeof(rows) / sizeof(rows[0])), 36);

    for (const Row& row : rows)
    {
        DmmReading r = p.Parse(row.line);
        CHECK(r.valid);
        CHECK_EQ(r.modeName, std::string(row.mode));
        CHECK_EQ(r.rawValue, std::string(row.value));
        CHECK_EQ(r.units, std::string(row.units));
        CHECK(r.valueKind == row.kind);
        CHECK(r.hasNumericValue == row.numeric);
        if (row.numeric)
            CHECK(Near(r.numericValue, row.number));
        if (row.kind == DmmValueKind::Overload)
            CHECK(r.isOverload);
    }
}

static void TestParserExtras()
{
    DmmParser p;

    DmmReading ol = p.Parse("DC OL");
    CHECK(ol.valid && ol.isOverload && ol.rawValue == "OL");

    DmmReading kohm = p.Parse("RES 1.234 KOHM");
    CHECK(kohm.valid && kohm.units == "k\xce\xa9");

    DmmReading fallback = p.Parse("RES 3.999 MOH");
    CHECK(fallback.valid && fallback.units == "M\xce\xa9");

    DmmReading undef = p.Parse("LOG UNDEF");
    CHECK(undef.valid && undef.isLogicUndef);

    DmmReading dashes = p.Parse("LOG ----");
    CHECK(dashes.valid && dashes.isLogicUndef);

    DmmReading glued = p.Parse("RES3.999 MOHM");
    CHECK(glued.valid && glued.hasNumericValue && Near(glued.numericValue, 3.999));

    DmmReading tenths = p.Parse("TEMP 0802 5 C");
    CHECK(tenths.valid && tenths.hasNumericValue && Near(tenths.numericValue, 802.5));

    CHECK(!p.Parse("").valid);
    CHECK(!p.Parse("DC").valid);
    CHECK(!p.Parse("XX 1.0 V").valid);
    CHECK(!p.Parse("DC 12abc V").hasNumericValue);

    double v = 0.0;
    CHECK(DmmParser::ParseStrictNumber(" -0025 ", v) && Near(v, -25.0));
    CHECK(!DmmParser::ParseStrictNumber("12abc", v));
    CHECK(!DmmParser::ParseStrictNumber("1.2.3", v));
    CHECK(!DmmParser::ParseStrictNumber("", v));
}

static void TestStatsKeepsRunOnOverload()
{
    DmmParser p;
    StatsModel stats;

    DmmReading a = p.Parse("DC 1.000 V");
    DmmReading b = p.Parse("DC 3.000 V");
    DmmReading ol = p.Parse("DC 0L");
    DmmReading c = p.Parse("DC 2.000 V");

    stats.Start("DC", "V");
    stats.Observe(a);
    stats.Observe(b);
    CHECK(stats.Running());
    stats.Observe(ol);
    CHECK(stats.Running());
    CHECK_EQ(stats.Snapshot().count, 2L);
    stats.Observe(c);
    CHECK(stats.Running());
    CHECK_EQ(stats.Snapshot().count, 3L);
    CHECK(Near(stats.Snapshot().minValue, 1.0));
    CHECK(Near(stats.Snapshot().maxValue, 3.0));

    DmmReading mv = p.Parse("DC 100.0 mV");
    stats.Observe(mv);
    CHECK(!stats.Running());
}

static void TestCsvLogger()
{
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "protek506_csv_tests";
    fs::create_directories(dir);
#ifdef _WIN32
    const fs::path file = dir / L"utf8_\u03a9.csv";
#else
    const fs::path file = dir / "utf8_\xce\xa9.csv";
#endif
    fs::remove(file);

    CsvLogger log;
    CHECK(log.Open(file.u8string()));
    CHECK(log.Write("2026-12-24", "12:00:00.1", "DC", "1.0", "V", "DC 1.0 V"));
    CHECK_EQ(log.RowCount(), 1L);
    log.Close();

    {
        std::ifstream in(file, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
        CHECK(bytes.size() >= 3);
        CHECK(static_cast<unsigned char>(bytes[0]) == 0xEF);
        CHECK(static_cast<unsigned char>(bytes[1]) == 0xBB);
        CHECK(static_cast<unsigned char>(bytes[2]) == 0xBF);
        CHECK(bytes.find("date,time,mode,reading,units,raw") != std::string::npos);
    }

    // Append to a file that lacks a trailing newline.
    {
        std::ofstream out(file, std::ios::binary | std::ios::app);
        out << "2026-12-24,12:00:00.2,DC,1.1,V,DC 1.1 V";
    }
    CHECK(log.Open(file.u8string()));
    CHECK(log.Write("2026-12-24", "12:00:00.3", "DC", "1.2", "V", "DC 1.2 V"));
    log.Close();

    {
        std::ifstream in(file);
        std::string content((std::istreambuf_iterator<char>(in)),
                            std::istreambuf_iterator<char>());
        CHECK(content.find("DC 1.1 V\n2026-12-24,12:00:00.3") != std::string::npos);
    }

    CsvLogger bad;
    CHECK(!bad.Open((dir / "missing" / "nope.csv").u8string()));
    CHECK(!bad.Write("d", "t", "m", "r", "u"));

    std::error_code ec;
    fs::remove_all(dir, ec);
}

static void TestTimestamp()
{
    using namespace std::chrono;
    // 2026-12-24 00:00:00 UTC is timezone-dependent; just check format shape
    // and that date/time come from the same time_point.
    const auto tp = system_clock::now();
    const WallTimestamp ts = MakeWallTimestamp(tp);
    CHECK_EQ(ts.date.size(), 10u);
    CHECK(ts.date[4] == '-' && ts.date[7] == '-');
    CHECK(ts.time.size() >= 10);
    CHECK(ts.time[2] == ':' && ts.time[5] == ':');
    CHECK(ts.time.find('.') != std::string::npos);
}

int main()
{
    try
    {
        std::cerr << "Running parser table tests\n" << std::flush;
        TestManualTable();
        std::cerr << "Running parser extra tests\n" << std::flush;
        TestParserExtras();
        std::cerr << "Running stats tests\n" << std::flush;
        TestStatsKeepsRunOnOverload();
        std::cerr << "Running CSV tests\n" << std::flush;
        TestCsvLogger();
        std::cerr << "Running timestamp tests\n" << std::flush;
        TestTimestamp();
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Unhandled exception: " << ex.what() << "\n";
        return 1;
    }

    if (g_fails)
    {
        std::cerr << g_fails << " check(s) failed\n";
        return 1;
    }
    std::cout << "All Protek506 tests passed\n";
    return 0;
}
