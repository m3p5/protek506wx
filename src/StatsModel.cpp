// ============================================================
//  Protek506Logger — StatsModel.cpp
// ============================================================
#include "StatsModel.h"

bool StatsModel::IsStatMode(const std::string& modeName)
{
    return modeName == "DC"  || modeName == "AC"  ||
           modeName == "RES" || modeName == "TEMP" ||
           modeName == "CAP" || modeName == "IND";
}

std::string StatsModel::MakeContext(const std::string& modeName, const std::string& units)
{
    return modeName + "|" + units;
}

void StatsModel::Start(const std::string& modeName, const std::string& units)
{
    m_running = true;
    m_context = MakeContext(modeName, units);
    m_count   = 0;
    m_sum     = 0.0;
    m_min     = 0.0;
    m_max     = 0.0;
}

void StatsModel::Stop()
{
    m_running = false;
}

void StatsModel::Reset()
{
    m_running = false;
    m_count   = 0;
    m_sum     = 0.0;
    m_min     = 0.0;
    m_max     = 0.0;
    m_context.clear();
}

StatsSnapshot StatsModel::Snapshot() const
{
    StatsSnapshot s;
    s.running   = m_running;
    s.hasValues = m_count > 0;
    s.minValue  = m_min;
    s.maxValue  = m_max;
    s.count     = m_count;
    s.avgValue  = (m_count > 0) ? (m_sum / static_cast<double>(m_count)) : 0.0;
    return s;
}

bool StatsModel::Observe(const DmmReading& reading)
{
    if (!reading.valid)
        return false;

    const bool isStat = IsStatMode(reading.modeName);
    if (!isStat)
    {
        if (!m_running && m_count == 0)
            return false;
        const bool changed = m_running || m_count > 0;
        Reset();
        return changed;
    }

    if (!m_running)
        return false;

    // Overload and other non-numeric tokens clear units on the wire.
    // Keep the stats context so a brief OL does not abort the run.
    if (!reading.hasNumericValue)
        return false;

    const std::string ctx = MakeContext(reading.modeName, reading.units);
    if (ctx != m_context)
    {
        Reset();
        return true;
    }

    const double dval = reading.numericValue;
    if (m_count == 0)
    {
        m_min = dval;
        m_max = dval;
    }
    else
    {
        if (dval < m_min) m_min = dval;
        if (dval > m_max) m_max = dval;
    }
    m_sum += dval;
    ++m_count;
    return true;
}
