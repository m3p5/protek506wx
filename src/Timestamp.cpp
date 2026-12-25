// ============================================================
//  Protek506Logger — Timestamp.cpp
// ============================================================
#include "Timestamp.h"

#include <ctime>

WallTimestamp MakeWallTimestamp(std::chrono::system_clock::time_point tp)
{
    using namespace std::chrono;

    const auto msTotal = duration_cast<milliseconds>(tp.time_since_epoch()).count();
    const int tenth = static_cast<int>((msTotal / 100) % 10);

    const std::time_t t = system_clock::to_time_t(tp);
    std::tm local {};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif

    char dateBuf[16];
    char timeBuf[16];
    std::strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%d", &local);
    std::strftime(timeBuf, sizeof(timeBuf), "%H:%M:%S", &local);

    WallTimestamp out;
    out.date = dateBuf;
    out.time = std::string(timeBuf) + "." + std::to_string(tenth);
    return out;
}
