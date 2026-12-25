#pragma once
// ============================================================
//  Protek506Logger — Timestamp.h
//  Date and time derived from a single system_clock sample.
// ============================================================
#include <chrono>
#include <string>

struct WallTimestamp
{
    std::string date;   // YYYY-MM-DD
    std::string time;   // HH:MM:SS.t  (tenths of a second)
};

WallTimestamp MakeWallTimestamp(
    std::chrono::system_clock::time_point tp = std::chrono::system_clock::now());
