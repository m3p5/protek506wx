#pragma once
// ============================================================
//  Protek506Logger — ConnectionMonitor.h
//  Distinguishes slow/missing meter replies from a real I/O fault.
// ============================================================

enum class LinkObservation
{
    ValidReading,
    Timeout,
    ParseFail,
    SerialError
};

enum class LinkAction
{
    None,
    WarnWaiting,
    FatalDisconnect
};

class ConnectionMonitor
{
public:
    explicit ConnectionMonitor(int warnAfterMisses = 5);

    LinkAction Observe(LinkObservation observation);
    void Reset();

    int ConsecutiveMisses() const { return m_misses; }
    bool WarningActive() const { return m_warning; }

private:
    int  m_warnAfter;
    int  m_misses;
    bool m_warning;
};
