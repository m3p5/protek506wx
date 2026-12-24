// ============================================================
//  Protek506Logger — MainFrame.cpp
// ============================================================
#include "MainFrame.h"

#include "Version.h"

#include <wx/aboutdlg.h>
#include <wx/colour.h>
#include <wx/datetime.h>
#include <wx/fileconf.h>
#include <wx/filename.h>
#include <wx/font.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/stdpaths.h>

static const int TIMER_MS = 1000;
static const wxString kNoPortsLabel = "(no ports found)";

wxBEGIN_EVENT_TABLE(MainFrame, wxFrame)
    EVT_BUTTON(ID_CONNECT,       MainFrame::OnConnect)
    EVT_BUTTON(ID_DISCONNECT,    MainFrame::OnDisconnect)
    EVT_BUTTON(ID_TOGGLE_LOG,    MainFrame::OnToggleLog)
    EVT_BUTTON(ID_CHOOSE_FILE,   MainFrame::OnChooseLogFile)
    EVT_BUTTON(ID_CLEAR_LOG,     MainFrame::OnClearLog)
    EVT_BUTTON(ID_REFRESH_PORTS, MainFrame::OnRefreshPorts)
    EVT_BUTTON(ID_TOGGLE_STATS,  MainFrame::OnToggleStats)
    EVT_MENU(wxID_EXIT,          MainFrame::OnExit)
    EVT_MENU(wxID_ABOUT,         MainFrame::OnAbout)
    EVT_CLOSE(                   MainFrame::OnClose)
    EVT_TIMER(ID_TIMER,          MainFrame::OnTimer)
wxEND_EVENT_TABLE()

static wxColour AccentGreen()
{
    return wxSystemSettings::GetAppearance().IsDark()
        ? wxColour(80, 220, 120) : wxColour(0, 128, 0);
}

static wxColour AccentRed()
{
    return wxSystemSettings::GetAppearance().IsDark()
        ? wxColour(255, 110, 110) : wxColour(180, 0, 0);
}

static wxColour AccentBlue()
{
    return wxSystemSettings::GetAppearance().IsDark()
        ? wxColour(140, 170, 255) : wxColour(60, 60, 180);
}

static wxColour ReadingGreen()
{
    return wxSystemSettings::GetAppearance().IsDark()
        ? wxColour(90, 230, 110) : wxColour(20, 160, 20);
}

static wxColour OverloadOrange()
{
    return wxSystemSettings::GetAppearance().IsDark()
        ? wxColour(255, 180, 70) : wxColour(200, 120, 0);
}

static wxColour LogicBlue()
{
    return wxSystemSettings::GetAppearance().IsDark()
        ? wxColour(90, 180, 255) : wxColour(0, 120, 200);
}

MainFrame::MainFrame(const wxString& title)
    : wxFrame(nullptr, wxID_ANY, title, wxDefaultPosition, wxSize(860, 640))
    , m_timer(this, ID_TIMER)
{
    BuildMenuBar();
    BuildUI();
    Bind(EVT_DMM_READING, &MainFrame::OnDmmReading, this);
    Bind(EVT_DMM_ERROR, &MainFrame::OnDmmError, this);
    Bind(EVT_DMM_CONNECTED, &MainFrame::OnDmmConnected, this);
    Bind(EVT_DMM_STATUS, &MainFrame::OnDmmStatus, this);
    SetMinSize(wxSize(720, 560));
    Centre();
    m_timer.Start(TIMER_MS);
    UpdatePortList();
    LoadSettings();
    UpdateConnectEnable();
    UpdateStatusBar();
}

MainFrame::~MainFrame()
{
    StopReaderThread();
    m_logger.Close();
}

void MainFrame::SizeButtonToLabel(wxButton* button)
{
    if (!button) return;
    const wxSize extent = button->GetTextExtent(button->GetLabel());
    const int padX = FromDIP(24);
    const int padY = FromDIP(10);
    button->SetMinSize(wxSize(extent.x + padX, extent.y + padY));
}

void MainFrame::ApplyThemeColors()
{
    if (m_btnConnect)    m_btnConnect->SetForegroundColour(AccentGreen());
    if (m_btnDisconnect) m_btnDisconnect->SetForegroundColour(AccentRed());
    if (m_btnToggleLog)
        m_btnToggleLog->SetForegroundColour(m_logging ? AccentRed() : AccentGreen());
    if (m_lblMode)       m_lblMode->SetForegroundColour(AccentBlue());
    if (m_lblReading)    m_lblReading->SetForegroundColour(ReadingGreen());
}

void MainFrame::BuildUI()
{
    m_statusBar = CreateStatusBar(3);
    int widths[] = { -1, 180, 160 };
    m_statusBar->SetStatusWidths(3, widths);

    wxPanel*    root      = new wxPanel(this);
    wxBoxSizer* rootSizer = new wxBoxSizer(wxVERTICAL);

    {
        wxStaticBox*      box   = new wxStaticBox(root, wxID_ANY, "Serial Port");
        wxStaticBoxSizer* sizer = new wxStaticBoxSizer(box, wxHORIZONTAL);

        sizer->Add(new wxStaticText(box, wxID_ANY, "Port:"),
                   0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

        m_portChoice = new wxChoice(box, wxID_ANY);
        m_portChoice->SetMinSize(wxSize(FromDIP(280), -1));
        sizer->Add(m_portChoice, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

        m_btnRefresh = new wxButton(box, ID_REFRESH_PORTS, "Refresh");
        SizeButtonToLabel(m_btnRefresh);
        sizer->Add(m_btnRefresh, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);

        sizer->Add(new wxStaticText(box, wxID_ANY, "Poll (ms):"),
                   0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

        m_spinDelay = new wxSpinCtrl(box, wxID_ANY, "250",
                                     wxDefaultPosition, wxDefaultSize,
                                     wxSP_ARROW_KEYS, 250, 60000, 250);
        sizer->Add(m_spinDelay, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);

        m_btnConnect = new wxButton(box, ID_CONNECT, "Connect");
        SizeButtonToLabel(m_btnConnect);
        sizer->Add(m_btnConnect, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

        m_btnDisconnect = new wxButton(box, ID_DISCONNECT, "Disconnect");
        SizeButtonToLabel(m_btnDisconnect);
        m_btnDisconnect->Enable(false);
        sizer->Add(m_btnDisconnect, 0, wxALIGN_CENTER_VERTICAL);

        rootSizer->Add(sizer, 0, wxEXPAND | wxALL, 8);
    }

    {
        wxStaticBox*      box   = new wxStaticBox(root, wxID_ANY, "Live Reading");
        wxStaticBoxSizer* sizer = new wxStaticBoxSizer(box, wxHORIZONTAL);

        m_statsSizer = new wxBoxSizer(wxVERTICAL);

        m_btnStats = new wxButton(box, ID_TOGGLE_STATS, "Start");
        SizeButtonToLabel(m_btnStats);
        m_statsSizer->Add(m_btnStats, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 6);

        {
            wxFont lf(14, wxFONTFAMILY_DEFAULT,
                      wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD);
            wxFont vf(14, wxFONTFAMILY_TELETYPE,
                      wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL);

            auto addRow = [&](const char* label, wxStaticText*& valOut) {
                wxBoxSizer* row = new wxBoxSizer(wxHORIZONTAL);
                wxStaticText* l = new wxStaticText(box, wxID_ANY, label);
                l->SetFont(lf);
                const wxSize lab = l->GetTextExtent(label);
                l->SetMinSize(wxSize(lab.x + FromDIP(8), -1));
                valOut = new wxStaticText(box, wxID_ANY, "---");
                valOut->SetFont(vf);
                valOut->SetMinSize(wxSize(valOut->GetTextExtent("-000.000").x + FromDIP(8), -1));
                row->Add(l,      0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
                row->Add(valOut, 0, wxALIGN_CENTER_VERTICAL);
                m_statsSizer->Add(row, 0, wxEXPAND | wxBOTTOM, 3);
            };

            addRow("Maximum", m_lblMaxVal);
            addRow("Average", m_lblAvgVal);
            addRow("Minimum", m_lblMinVal);
        }

        m_readingRow = sizer;
        sizer->Add(m_statsSizer, 0, wxALIGN_TOP | wxLEFT | wxTOP, 8);
        sizer->Show(m_statsSizer, false);

        wxBoxSizer* rightCol = new wxBoxSizer(wxVERTICAL);

        m_lblMode = new wxStaticText(box, wxID_ANY, "---",
                                     wxDefaultPosition, wxDefaultSize,
                                     wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE);
        m_lblMode->SetFont(wxFont(16, wxFONTFAMILY_DEFAULT,
                                  wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
        rightCol->Add(m_lblMode, 0, wxEXPAND | wxTOP | wxLEFT | wxRIGHT, 6);

        m_lblReading = new wxStaticText(box, wxID_ANY, "----",
                wxDefaultPosition, wxDefaultSize,
                wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE);
        m_lblReading->SetFont(wxFont(72, wxFONTFAMILY_TELETYPE,
                         wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
        rightCol->Add(m_lblReading, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

        sizer->Add(rightCol, 1, wxEXPAND);
        rootSizer->Add(sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
    }

    {
        wxStaticBox*      box   = new wxStaticBox(root, wxID_ANY, "CSV Logging");
        wxStaticBoxSizer* sizer = new wxStaticBoxSizer(box, wxHORIZONTAL);

        sizer->Add(new wxStaticText(box, wxID_ANY, "File:"),
                   0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

        m_txtLogFile = new wxTextCtrl(box, wxID_ANY, DefaultLogPath(),
                                      wxDefaultPosition, wxDefaultSize,
                                      wxTE_READONLY);
        sizer->Add(m_txtLogFile, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

        m_btnChooseFile = new wxButton(box, ID_CHOOSE_FILE, "Browse...");
        SizeButtonToLabel(m_btnChooseFile);
        sizer->Add(m_btnChooseFile, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);

        m_btnToggleLog = new wxButton(box, ID_TOGGLE_LOG, "Start Logging");
        SizeButtonToLabel(m_btnToggleLog);
        sizer->Add(m_btnToggleLog, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

        m_btnClearLog = new wxButton(box, ID_CLEAR_LOG, "Clear Table");
        SizeButtonToLabel(m_btnClearLog);
        sizer->Add(m_btnClearLog, 0, wxALIGN_CENTER_VERTICAL);

        rootSizer->Add(sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
    }

    {
        wxStaticText* lbl = new wxStaticText(root, wxID_ANY, "Reading Log");
        wxFont f = lbl->GetFont();
        f.SetWeight(wxFONTWEIGHT_BOLD);
        lbl->SetFont(f);
        rootSizer->Add(lbl, 0, wxLEFT | wxRIGHT | wxTOP, 8);

        wxPanel* tablePanel = new wxPanel(root, wxID_ANY,
                                          wxDefaultPosition, wxDefaultSize,
                                          wxBORDER_SUNKEN);

        m_listLog = new wxListCtrl(tablePanel, wxID_ANY,
                                   wxDefaultPosition, wxDefaultSize,
                                   wxLC_REPORT | wxLC_HRULES | wxLC_VRULES |
                                   wxBORDER_NONE);

        m_listLog->InsertColumn(0, "#",       wxLIST_FORMAT_RIGHT,  50);
        m_listLog->InsertColumn(1, "Date",    wxLIST_FORMAT_LEFT,  100);
        m_listLog->InsertColumn(2, "Time",    wxLIST_FORMAT_LEFT,  115);
        m_listLog->InsertColumn(3, "Mode",    wxLIST_FORMAT_LEFT,   70);
        m_listLog->InsertColumn(4, "Reading", wxLIST_FORMAT_RIGHT, 110);
        m_listLog->InsertColumn(5, "Units",   wxLIST_FORMAT_LEFT,   90);
        m_listLog->InsertColumn(6, "Raw",     wxLIST_FORMAT_LEFT,  180);

        wxBoxSizer* ps = new wxBoxSizer(wxVERTICAL);
        ps->Add(m_listLog, 1, wxEXPAND | wxALL, 2);
        tablePanel->SetSizer(ps);

        rootSizer->Add(tablePanel, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
    }

    root->SetSizer(rootSizer);
    rootSizer->Fit(root);
    ApplyThemeColors();
}

void MainFrame::UpdatePortList()
{
    m_portChoice->Clear();
    auto ports = SerialPort::ListPorts();
    if (ports.empty())
    {
        m_portChoice->Append(kNoPortsLabel);
        m_portChoice->SetSelection(0);
        UpdateConnectEnable();
        return;
    }
    for (auto& p : ports)
    {
        wxString label = wxString::FromUTF8(p.device.c_str());
        wxString extra;
        if (!p.description.empty() && p.description != p.device &&
            label.Find(wxString::FromUTF8(p.description.c_str())) == wxNOT_FOUND)
            extra = wxString::FromUTF8(p.description.c_str());
        else if (!p.manufacturer.empty())
            extra = wxString::FromUTF8(p.manufacturer.c_str());
        if (!extra.empty())
            label += " - " + extra;
        m_portChoice->Append(label,
            new wxStringClientData(wxString::FromUTF8(p.device.c_str())));
    }
    m_portChoice->SetSelection(0);
    UpdateConnectEnable();
}

wxString MainFrame::SelectedDevice() const
{
    const int sel = m_portChoice->GetSelection();
    if (sel == wxNOT_FOUND) return wxString();
    auto* cd = dynamic_cast<wxStringClientData*>(m_portChoice->GetClientObject(sel));
    if (!cd) return wxString();
    return cd->GetData();
}

void MainFrame::UpdateConnectEnable()
{
    const bool havePort = !SelectedDevice().IsEmpty();
    m_btnConnect->Enable(!m_connected && !m_connecting && havePort);
}

void MainFrame::OnRefreshPorts(wxCommandEvent&)
{
    UpdatePortList();
}

void MainFrame::OnConnect(wxCommandEvent&)
{
    const wxString device = SelectedDevice();
    if (device.IsEmpty())
    {
        wxMessageBox("Please select a serial port first.",
                     "No Port Selected", wxOK | wxICON_WARNING, this);
        return;
    }

    const int pollMs = m_spinDelay->GetValue();
    if (m_thread) StopReaderThread();

    m_thread = std::make_unique<ReaderThread>(this, device.ToStdString(), pollMs);
    if (m_thread->Create() != wxTHREAD_NO_ERROR)
    {
        wxMessageBox("Cannot create reader thread.",
                     "Thread Error", wxOK | wxICON_ERROR, this);
        m_thread.reset();
        return;
    }
    if (m_thread->Run() != wxTHREAD_NO_ERROR)
    {
        wxMessageBox("Cannot start reader thread.",
                     "Thread Error", wxOK | wxICON_ERROR, this);
        m_thread.reset();
        return;
    }

    SetConnecting(true);
    m_statusBar->SetStatusText("Connecting to " + device + "...", 1);
}

void MainFrame::OnDisconnect(wxCommandEvent&)
{
    StopReaderThread();
    SetConnecting(false);
    SetConnected(false);
    m_statusBar->SetStatusText("Disconnected", 1);
}

void MainFrame::StopReaderThread()
{
    if (!m_thread) return;
    m_thread->RequestStop();
    m_thread->Wait();
    m_thread.reset();
}

void MainFrame::SetConnecting(bool connecting)
{
    m_connecting = connecting;
    m_btnConnect->Enable(false);
    m_btnDisconnect->Enable(connecting || m_connected);
    m_portChoice->Enable(!connecting && !m_connected);
    m_btnRefresh->Enable(!connecting && !m_connected);
    m_spinDelay->Enable(!connecting && !m_connected);
    if (!connecting)
        UpdateConnectEnable();
}

void MainFrame::SetConnected(bool connected)
{
    m_connected = connected;
    m_connecting = false;
    m_btnDisconnect->Enable(connected);
    m_portChoice->Enable(!connected);
    m_btnRefresh->Enable(!connected);
    m_spinDelay->Enable(!connected);
    UpdateConnectEnable();
}

void MainFrame::OnDmmConnected(wxCommandEvent& evt)
{
    SetConnected(true);
    m_statusBar->SetStatusText("Connected to " + evt.GetString(), 1);
}

void MainFrame::OnToggleLog(wxCommandEvent&)
{
    if (!m_logging)
    {
        wxString path = m_txtLogFile->GetValue();
        if (path.IsEmpty()) path = DefaultLogPath();

        if (!m_logger.Open(std::string(path.utf8_str())))
        {
            wxMessageBox(
                wxString::Format("Cannot open log file:\n%s\n\n%s",
                    path, m_logger.LastError()),
                "Log Error", wxICON_ERROR | wxOK, this);
            return;
        }

        m_logging      = true;
        m_readingCount = 0;
        m_btnToggleLog->SetLabel("Stop Logging");
        SizeButtonToLabel(m_btnToggleLog);
        m_btnToggleLog->SetForegroundColour(AccentRed());
        m_btnChooseFile->Enable(false);
        m_statusBar->SetStatusText(
            "Logging -> " + wxFileName(path).GetFullName(), 2);
    }
    else
    {
        m_logger.Close();
        m_logging = false;
        m_btnToggleLog->SetLabel("Start Logging");
        SizeButtonToLabel(m_btnToggleLog);
        m_btnToggleLog->SetForegroundColour(AccentGreen());
        m_btnChooseFile->Enable(true);
        m_statusBar->SetStatusText("", 2);
    }
}

void MainFrame::OnChooseLogFile(wxCommandEvent&)
{
    wxFileDialog dlg(this, "Choose CSV log file",
                     wxFileName(DefaultLogPath()).GetPath(),
                     "Protek-506-log.csv",
                     "CSV files (*.csv)|*.csv|All files (*.*)|*.*",
                     wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() == wxID_OK)
    {
        m_txtLogFile->SetValue(dlg.GetPath());
        SaveSettings();
    }
}

void MainFrame::OnClearLog(wxCommandEvent&)
{
    m_listLog->DeleteAllItems();
    m_readingCount = 0;
    UpdateStatusBar();
}

void MainFrame::OnDmmReading(DmmReadingEvent& evt)
{
    const DmmReading& r = evt.reading;
    if (!r.valid) return;

    if (!m_connected)
        SetConnected(true);

    DisplayReading(r);

    if (m_connected)
        m_statusBar->SetStatusText("Connected", 1);

    if (!m_logging || !m_logger.IsOpen()) return;

    const wxString date    = wxString::FromUTF8(evt.date.c_str());
    const wxString time    = wxString::FromUTF8(evt.time.c_str());
    const wxString mode    = wxString::FromUTF8(r.modeName.c_str());
    const wxString value   = wxString::FromUTF8(r.rawValue.c_str());
    const wxString units   = wxString::FromUTF8(r.units.c_str());
    const wxString rawLine = wxString::FromUTF8(r.rawLine.c_str());

    if (!m_logger.Write(evt.date, evt.time, r.modeName, r.rawValue, r.units, r.rawLine))
    {
        m_logging = false;
        wxString err = m_logger.LastError();
        CallAfter([this, err]() {
            if (!IsBeingDeleted())
                wxMessageBox("CSV write error:\n\n" + err +
                             "\n\nLogging stopped.",
                             "Log Write Error", wxICON_ERROR | wxOK, this);
        });
        return;
    }

    AppendLogRow(date, time, mode, value, units, rawLine);
    ++m_readingCount;
    UpdateStatusBar();
}

void MainFrame::OnDmmStatus(wxCommandEvent& evt)
{
    if (m_connected)
        m_statusBar->SetStatusText(evt.GetString(), 1);
}

void MainFrame::OnDmmError(wxCommandEvent& evt)
{
    wxString msg = evt.GetString();
    m_statusBar->SetStatusText("Error: " + msg, 1);

    CallAfter([this, msg]() {
        if (IsBeingDeleted()) return;
        StopReaderThread();
        SetConnecting(false);
        SetConnected(false);
        m_lblMode->SetLabel("ERROR");
        m_lblMode->SetForegroundColour(AccentRed());
        m_lblReading->SetLabel("----");
        wxMessageBox("Connection error:\n\n" + msg +
                     "\n\nCheck cable, port, and meter RS232 mode.",
                     "DMM Connection Error", wxICON_ERROR | wxOK, this);
    });
}

void MainFrame::DisplayReading(const DmmReading& reading)
{
    const wxString modeName = wxString::FromUTF8(reading.modeName.c_str());
    const wxString value    = wxString::FromUTF8(reading.rawValue.c_str());
    const wxString units    = wxString::FromUTF8(reading.units.c_str());

    if (reading.hasNumericValue)
    {
        m_lastNumericMode  = modeName;
        m_lastNumericUnits = units;
    }

    wxString friendly = modeName;
    if      (modeName == "DC")    friendly = "DC Voltage / Current";
    else if (modeName == "AC")    friendly = "AC Voltage / Current";
    else if (modeName == "RES")   friendly = "Resistance";
    else if (modeName == "FREQ")  friendly = "Frequency";
    else if (modeName == "CAP")   friendly = "Capacitance";
    else if (modeName == "IND")   friendly = "Inductance";
    else if (modeName == "TEMP")  friendly = "Temperature";
    else if (modeName == "DIODE") friendly = "Diode";
    else if (modeName == "CONT")  friendly = "Continuity";
    else if (modeName == "LOGIC") friendly = "Logic Level";

    m_lblMode->SetLabel(friendly);

    wxString display = value.IsEmpty() ? wxString("----") : value;
    if (!units.IsEmpty())
        display += " " + units;
    m_lblReading->SetLabel(display);

    wxColour col = ReadingGreen();
    if (reading.isOverload || reading.isOpen) col = OverloadOrange();
    else if (reading.isShort)                 col = AccentRed();
    else if (reading.isLogicHigh || reading.isLogicLow || reading.isLogicUndef)
        col = LogicBlue();
    m_lblReading->SetForegroundColour(col);
    m_lblMode->SetForegroundColour(AccentBlue());

    const bool isStat = StatsModel::IsStatMode(reading.modeName);
    RefreshStatsVisibility(isStat);

    if (m_stats.Observe(reading))
        UpdateStatsDisplay();
    if (!m_stats.Running())
        m_btnStats->SetLabel("Start");
}

void MainFrame::RefreshStatsVisibility(bool isStat)
{
    if (m_readingRow->IsShown(m_statsSizer) == isStat)
        return;

    m_readingRow->Show(m_statsSizer, isStat);
    wxWindow* root = m_lblReading->GetParent()->GetParent();
    root->Layout();
    root->Refresh();
}

void MainFrame::OnToggleStats(wxCommandEvent&)
{
    if (!m_stats.Running())
    {
        const wxString mode  = m_lastNumericMode;
        const wxString units = m_lastNumericUnits;
        m_stats.Start(std::string(mode.utf8_str()), std::string(units.utf8_str()));
        m_lblMaxVal->SetLabel("---");
        m_lblAvgVal->SetLabel("---");
        m_lblMinVal->SetLabel("---");
        m_btnStats->SetLabel("Stop");
        SizeButtonToLabel(m_btnStats);
    }
    else
    {
        m_stats.Stop();
        m_btnStats->SetLabel("Start");
        SizeButtonToLabel(m_btnStats);
    }
}

void MainFrame::UpdateStatsDisplay()
{
    const StatsSnapshot s = m_stats.Snapshot();
    if (!s.hasValues)
    {
        if (!s.running)
        {
            m_lblMaxVal->SetLabel("---");
            m_lblAvgVal->SetLabel("---");
            m_lblMinVal->SetLabel("---");
        }
        return;
    }
    m_lblMaxVal->SetLabel(wxString::Format("%.6g", s.maxValue));
    m_lblAvgVal->SetLabel(wxString::Format("%.3f", s.avgValue));
    m_lblMinVal->SetLabel(wxString::Format("%.6g", s.minValue));
}

void MainFrame::AppendLogRow(const wxString& date, const wxString& time,
                              const wxString& mode, const wxString& reading,
                              const wxString& units, const wxString& rawLine)
{
    long row = m_listLog->GetItemCount();
    if (row >= 5000)
    {
        m_listLog->DeleteItem(0);
        row = m_listLog->GetItemCount();
    }

    long idx = m_listLog->InsertItem(row,
                   wxString::Format("%ld", m_readingCount + 1));
    if (idx < 0) return;

    m_listLog->SetItem(idx, 1, date);
    m_listLog->SetItem(idx, 2, time);
    m_listLog->SetItem(idx, 3, mode);
    m_listLog->SetItem(idx, 4, reading);
    m_listLog->SetItem(idx, 5, units);
    m_listLog->SetItem(idx, 6, rawLine);

    wxColour base   = wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX);
    wxColour text   = wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOXTEXT);
    wxColour accent = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW);

    auto blend = [](wxColour a, wxColour b, double t) -> wxColour {
        return wxColour(
            static_cast<unsigned char>(a.Red()   * (1-t) + b.Red()   * t),
            static_cast<unsigned char>(a.Green() * (1-t) + b.Green() * t),
            static_cast<unsigned char>(a.Blue()  * (1-t) + b.Blue()  * t));
    };
    wxColour stripe = blend(base, accent, 0.35);
    m_listLog->SetItemBackgroundColour(idx, (idx % 2 == 0) ? stripe : base);
    m_listLog->SetItemTextColour(idx, text);
    m_listLog->EnsureVisible(idx);
}

void MainFrame::UpdateStatusBar()
{
    m_statusBar->SetStatusText(
        wxString::Format("Readings: %ld", m_readingCount), 0);
}

void MainFrame::OnTimer(wxTimerEvent&)
{
    UpdateStatusBar();
    if (m_logging && m_logger.IsOpen())
        m_statusBar->SetStatusText(
            wxString::Format("Logging (%ld rows) -> %s",
                m_logger.RowCount(),
                wxFileName(m_txtLogFile->GetValue()).GetFullName()), 2);
}

/*static*/ wxString MainFrame::IniPath()
{
    wxFileName ini;
    ini.AssignDir(wxStandardPaths::Get().GetUserConfigDir());
    ini.AppendDir("Protek506Logger");
    ini.SetFullName("Protek506Logger.ini");
    if (!ini.DirExists())
        wxFileName::Mkdir(ini.GetPath(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
    return ini.GetFullPath();
}

/*static*/ wxString MainFrame::DefaultLogPath()
{
    wxString dir = wxStandardPaths::Get().GetUserDir(wxStandardPaths::Dir_Documents);
    if (dir.IsEmpty())
        dir = wxStandardPaths::Get().GetUserConfigDir();
    wxFileName path(dir, "Protek-506-log.csv");
    return path.GetFullPath();
}

void MainFrame::SaveSettings()
{
    wxFileConfig cfg("Protek506Logger", wxEmptyString, IniPath(),
                     wxEmptyString, wxCONFIG_USE_LOCAL_FILE);
    const wxString device = SelectedDevice();
    if (!device.IsEmpty())
        cfg.Write("/Serial/LastPort", device);
    cfg.Write("/Logging/LastFile", m_txtLogFile->GetValue());
    cfg.Flush();
}

void MainFrame::LoadSettings()
{
    wxFileConfig cfg("Protek506Logger", wxEmptyString, IniPath(),
                     wxEmptyString, wxCONFIG_USE_LOCAL_FILE);

    wxString lastPort;
    if (cfg.Read("/Serial/LastPort", &lastPort) && !lastPort.IsEmpty())
    {
        for (unsigned i = 0; i < m_portChoice->GetCount(); ++i)
        {
            auto* cd = dynamic_cast<wxStringClientData*>(
                           m_portChoice->GetClientObject(i));
            wxString dev = cd ? cd->GetData() : wxString();
            if (dev == lastPort) { m_portChoice->SetSelection(i); break; }
        }
    }
    wxString lastFile;
    if (cfg.Read("/Logging/LastFile", &lastFile) && !lastFile.IsEmpty())
        m_txtLogFile->SetValue(lastFile);
    UpdateConnectEnable();
}

void MainFrame::OnAbout(wxCommandEvent&)
{
    wxAboutDialogInfo info;
    info.SetName("Protek 506 DMM Logger");
    info.SetVersion(PROTEK506_VERSION_STRING);
    info.SetDescription(
        "Cross-platform data logger for the Protek 506\n"
        "Digital Multimeter (DMM).\n\n"
        "Enable RS232 on meter:\n"
        "       MENU -> RS232 -> Enter");
    info.SetCopyright("(C) 2025-2026");
    info.AddDeveloper("m3p5 - C++ with wxWidgets");
    wxAboutBox(info, this);
}

void MainFrame::OnExit(wxCommandEvent&) { Close(true); }

void MainFrame::OnClose(wxCloseEvent& evt)
{
    SaveSettings();
    StopReaderThread();
    if (m_logging) m_logger.Close();
    evt.Skip();
}

void MainFrame::BuildMenuBar()
{
    wxMenuBar* bar = new wxMenuBar;

#ifndef __WXMAC__
    wxMenu* fileMenu = new wxMenu;
    fileMenu->Append(wxID_EXIT, "E&xit\tCtrl+Q");
    bar->Append(fileMenu, "&File");
#endif

    wxMenu* helpMenu = new wxMenu;
    helpMenu->Append(wxID_ABOUT, "&About...");
    bar->Append(helpMenu, "&Help");

    SetMenuBar(bar);
}
