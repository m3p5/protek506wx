#pragma once

#include "DmmParser.h"

#include <wx/event.h>
#include <string>

class DmmReadingEvent : public wxEvent
{
public:
    DmmReadingEvent(wxEventType type = wxEVT_NULL, int id = 0)
        : wxEvent(id, type)
    {
    }

    DmmReadingEvent(const DmmReadingEvent& other)
        : wxEvent(other)
        , reading(other.reading)
        , date(other.date)
        , time(other.time)
    {
    }

    wxEvent* Clone() const override { return new DmmReadingEvent(*this); }

    DmmReading  reading;
    std::string date;
    std::string time;
};

wxDECLARE_EVENT(EVT_DMM_READING, DmmReadingEvent);
wxDECLARE_EVENT(EVT_DMM_ERROR, wxCommandEvent);
wxDECLARE_EVENT(EVT_DMM_CONNECTED, wxCommandEvent);
wxDECLARE_EVENT(EVT_DMM_STATUS, wxCommandEvent);
