// ============================================================
//  Protek506Logger — ConnectionMonitor.cpp
// ============================================================
#include "ConnectionMonitor.h"

ConnectionMonitor::ConnectionMonitor(int warnAfterMisses)
    : m_warnAfter(warnAfterMisses > 0 ? warnAfterMisses : 5)
    , m_misses(0)
    , m_warning(false)
{
}

void ConnectionMonitor::Reset()
{
    m_misses = 0;
    m_warning = false;
}

LinkAction ConnectionMonitor::Observe(LinkObservation observation)
{
    if (observation == LinkObservation::SerialError)
        return LinkAction::FatalDisconnect;

    if (observation == LinkObservation::ValidReading)
    {
        const bool hadWarning = m_warning;
        Reset();
        return hadWarning ? LinkAction::None : LinkAction::None;
    }

    ++m_misses;
    if (m_misses >= m_warnAfter)
    {
        m_warning = true;
        return LinkAction::WarnWaiting;
    }
    return LinkAction::None;
}
