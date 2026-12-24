#pragma once
// ============================================================
//  Protek506Logger — MainFrame.h
//  Primary application window.
// ============================================================
#include "CsvLogger.h"
#include "Events.h"
#include "ReaderThread.h"
#include "StatsModel.h"

#include <memory>
#include <wx/aboutdlg.h>
#include <wx/choice.h>
#include <wx/fileconf.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/listctrl.h>
#include <wx/spinctrl.h>
#include <wx/statline.h>
#include <wx/stdpaths.h>
#include <wx/wx.h>

class MainFrame : public wxFrame
{
public:
    explicit MainFrame(const wxString& title);
    ~MainFrame() override;

private:
    void BuildUI();
    void BuildMenuBar();
    void UpdatePortList();
    void ApplyThemeColors();
    void SizeButtonToLabel(wxButton* button);

    void SetConnected(bool connected);
    void SetConnecting(bool connecting);
    void UpdateStatusBar();
    void UpdateConnectEnable();

    void OnConnect(wxCommandEvent& evt);
    void OnDisconnect(wxCommandEvent& evt);
    void OnToggleLog(wxCommandEvent& evt);
    void OnChooseLogFile(wxCommandEvent& evt);
    void OnClearLog(wxCommandEvent& evt);
    void OnRefreshPorts(wxCommandEvent& evt);
    void OnAbout(wxCommandEvent& evt);
    void OnExit(wxCommandEvent& evt);
    void OnClose(wxCloseEvent& evt);
    void OnDmmReading(DmmReadingEvent& evt);
    void OnDmmError(wxCommandEvent& evt);
    void OnDmmConnected(wxCommandEvent& evt);
    void OnDmmStatus(wxCommandEvent& evt);
    void OnTimer(wxTimerEvent& evt);

    void AppendLogRow(const wxString& date, const wxString& time,
                      const wxString& mode, const wxString& reading,
                      const wxString& units, const wxString& rawLine);
    void DisplayReading(const DmmReading& reading);
    void StopReaderThread();
    void OnToggleStats(wxCommandEvent& evt);
    void UpdateStatsDisplay();
    void RefreshStatsVisibility(bool isStat);

    void SaveSettings();
    void LoadSettings();
    static wxString IniPath();
    static wxString DefaultLogPath();
    wxString SelectedDevice() const;

    wxChoice*      m_portChoice       = nullptr;
    wxButton*      m_btnRefresh       = nullptr;
    wxButton*      m_btnConnect       = nullptr;
    wxButton*      m_btnDisconnect    = nullptr;
    wxSpinCtrl*    m_spinDelay        = nullptr;

    wxStaticText*  m_lblMode          = nullptr;
    wxStaticText*  m_lblReading       = nullptr;

    wxSizer*       m_readingRow       = nullptr;
    wxBoxSizer*    m_statsSizer       = nullptr;
    wxButton*      m_btnStats         = nullptr;
    wxStaticText*  m_lblMaxVal        = nullptr;
    wxStaticText*  m_lblAvgVal        = nullptr;
    wxStaticText*  m_lblMinVal        = nullptr;

    wxButton*      m_btnToggleLog     = nullptr;
    wxButton*      m_btnChooseFile    = nullptr;
    wxButton*      m_btnClearLog      = nullptr;
    wxTextCtrl*    m_txtLogFile       = nullptr;
    wxListCtrl*    m_listLog          = nullptr;

    wxStatusBar*   m_statusBar        = nullptr;
    wxTimer        m_timer;

    std::unique_ptr<ReaderThread> m_thread;
    CsvLogger      m_logger;
    StatsModel     m_stats;
    bool           m_connected        = false;
    bool           m_connecting       = false;
    bool           m_logging          = false;
    long           m_readingCount     = 0;
    wxString       m_lastNumericMode;
    wxString       m_lastNumericUnits;

    wxDECLARE_EVENT_TABLE();
};

enum
{
    ID_CONNECT      = wxID_HIGHEST + 1,
    ID_DISCONNECT,
    ID_TOGGLE_LOG,
    ID_CHOOSE_FILE,
    ID_CLEAR_LOG,
    ID_REFRESH_PORTS,
    ID_TIMER,
    ID_TOGGLE_STATS,
};
