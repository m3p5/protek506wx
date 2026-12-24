#pragma once
// ============================================================
//  Protek506Logger — StatsModel.h
//  MAX/AVG/MIN accumulation independent of the GUI.
// ============================================================
#include "DmmParser.h"

#include <string>

struct StatsSnapshot
{
    bool   running   = false;
    bool   hasValues = false;
    double minValue  = 0.0;
    double maxValue  = 0.0;
    double avgValue  = 0.0;
    long   count     = 0;
};

class StatsModel
{
public:
    static bool IsStatMode(const std::string& modeName);

    void Start(const std::string& modeName, const std::string& units);
    void Stop();
    void Reset();

    // Observe a parsed reading.  Overload / non-numeric values leave an
    // active run intact.  A numeric mode or units change stops the run.
    // Returns true if the snapshot changed.
    bool Observe(const DmmReading& reading);

    bool Running() const { return m_running; }
    StatsSnapshot Snapshot() const;
    const std::string& Context() const { return m_context; }

private:
    static std::string MakeContext(const std::string& modeName, const std::string& units);

    bool        m_running = false;
    double      m_min     = 0.0;
    double      m_max     = 0.0;
    double      m_sum     = 0.0;
    long        m_count   = 0;
    std::string m_context;
};
