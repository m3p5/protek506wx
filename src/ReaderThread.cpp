// ============================================================
//  Protek506Logger — ReaderThread.cpp
// ============================================================
#include "ReaderThread.h"

#include "ConnectionMonitor.h"
#include "Timestamp.h"

#include <algorithm>
#include <chrono>

wxDEFINE_EVENT(EVT_DMM_READING, DmmReadingEvent);
wxDEFINE_EVENT(EVT_DMM_ERROR, wxCommandEvent);
wxDEFINE_EVENT(EVT_DMM_CONNECTED, wxCommandEvent);
wxDEFINE_EVENT(EVT_DMM_STATUS, wxCommandEvent);

namespace {
constexpr int kFrameTimeoutMs = 12000;
// One full frame timeout is 12 s, which covers IND OL (~6.1 s) and
// CAP OL (~8.8 s).  The waiting status appears only after that interval.
constexpr int kWatchdogLimit = 1;
}

ReaderThread::ReaderThread(wxEvtHandler* sink,
                           const std::string& port,
                           int pollDelayMs)
    : wxThread(wxTHREAD_JOINABLE)
    , m_sink(sink)
    , m_port(port)
    , m_pollDelayMs(pollDelayMs)
    , m_stop(false)
    , m_timeoutCount(0)
    , m_parseFailCount(0)
    , m_serialErrorCount(0)
{
}

ReaderThread::~ReaderThread() {}

void ReaderThread::RequestStop()
{
    m_stop.store(true);
    m_serial.Interrupt();
}

wxThread::ExitCode ReaderThread::Entry()
{
    if (!m_serial.Open(m_port, 1200, 7, 2, 'N', kFrameTimeoutMs))
    {
        ++m_serialErrorCount;
        PostError(wxString::Format("Cannot open port %s: %s",
                                   m_port, m_serial.LastError()));
        return (ExitCode)1;
    }

    PostConnected();

    ConnectionMonitor monitor(kWatchdogLimit);

    while (!m_stop.load() && !TestDestroy())
    {
        const auto cycleStart = std::chrono::steady_clock::now();

        // Capacitance / inductance / frequency can take several seconds.
        // If a previous read timed out mid-frame, keep waiting instead of
        // sending another trigger that would desynchronise the meter.
        if (!m_serial.HasPendingBytes())
        {
            if (m_serial.WriteByte('\n') != 1)
            {
                ++m_serialErrorCount;
                PostError(wxString::Format("Serial write error: %s",
                    m_serial.LastError().empty() ? "short write" : m_serial.LastError()));
                break;
            }
        }

        std::string line = m_serial.ReadLine('\r', 256);

        if (m_stop.load() || m_serial.Interrupted())
            break;

        if (!m_serial.LastError().empty())
        {
            ++m_serialErrorCount;
            monitor.Observe(LinkObservation::SerialError);
            PostError(wxString::Format("Serial read error: %s", m_serial.LastError()));
            break;
        }

        LinkAction action = LinkAction::None;
        if (!line.empty())
        {
            DmmReading r = m_parser.Parse(line);
            if (r.valid)
            {
                action = monitor.Observe(LinkObservation::ValidReading);
                PostReading(r);
            }
            else
            {
                ++m_parseFailCount;
                action = monitor.Observe(LinkObservation::ParseFail);
            }
        }
        else
        {
            ++m_timeoutCount;
            action = monitor.Observe(LinkObservation::Timeout);
        }

        if (action == LinkAction::WarnWaiting)
        {
            PostStatus("Connected - waiting for meter data...");
        }

        // Inter-sample delay is measured from the start of this poll cycle
        // so the configured interval is the time between trigger starts.
        while (!m_stop.load() && !TestDestroy())
        {
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - cycleStart).count();
            if (elapsed >= m_pollDelayMs)
                break;
            const int slice = static_cast<int>(
                std::min<long long>(10, m_pollDelayMs - elapsed));
            wxThread::Sleep(slice > 0 ? slice : 1);
        }
    }

    m_serial.Close();
    return (ExitCode)0;
}

void ReaderThread::PostReading(const DmmReading& r)
{
    if (!m_sink) return;
    const WallTimestamp ts = MakeWallTimestamp();
    auto* evt = new DmmReadingEvent(EVT_DMM_READING);
    evt->reading = r;
    evt->date = ts.date;
    evt->time = ts.time;
    wxQueueEvent(m_sink, evt);
}

void ReaderThread::PostError(const wxString& msg)
{
    if (!m_sink) return;
    auto* evt = new wxCommandEvent(EVT_DMM_ERROR);
    evt->SetString(msg);
    wxQueueEvent(m_sink, evt);
}

void ReaderThread::PostConnected()
{
    if (!m_sink) return;
    auto* evt = new wxCommandEvent(EVT_DMM_CONNECTED);
    evt->SetString(m_port);
    wxQueueEvent(m_sink, evt);
}

void ReaderThread::PostStatus(const wxString& msg)
{
    if (!m_sink) return;
    auto* evt = new wxCommandEvent(EVT_DMM_STATUS);
    evt->SetString(msg);
    wxQueueEvent(m_sink, evt);
}
