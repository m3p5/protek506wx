#pragma once
// ============================================================
//  Protek506Logger — ReaderThread.h
//  wxThread that polls the Protek 506 and posts events to
//  the main frame whenever a valid reading arrives.
// ============================================================
#include "DmmParser.h"
#include "Events.h"
#include "SerialPort.h"

#include <atomic>
#include <wx/thread.h>
#include <wx/wx.h>

class ReaderThread : public wxThread
{
public:
    ReaderThread(wxEvtHandler* sink,
                 const std::string& port,
                 int pollDelayMs = 250);
    ~ReaderThread() override;

    void RequestStop();

    long TimeoutCount() const { return m_timeoutCount.load(); }
    long ParseFailCount() const { return m_parseFailCount.load(); }
    long SerialErrorCount() const { return m_serialErrorCount.load(); }

protected:
    ExitCode Entry() override;

private:
    wxEvtHandler*     m_sink;
    std::string       m_port;
    int               m_pollDelayMs;
    SerialPort        m_serial;
    DmmParser         m_parser;
    std::atomic<bool> m_stop;
    std::atomic<long> m_timeoutCount;
    std::atomic<long> m_parseFailCount;
    std::atomic<long> m_serialErrorCount;

    void PostReading(const DmmReading& r);
    void PostError(const wxString& msg);
    void PostConnected();
    void PostStatus(const wxString& msg);
};
