// ============================================================
//  Protek506Logger — App.cpp
// ============================================================
#include "App.h"
#include "MainFrame.h"

#include <wx/stdpaths.h>

wxIMPLEMENT_APP(Protek506App);

bool Protek506App::OnInit()
{
    if (!wxApp::OnInit())
        return false;

    SetAppName("Protek506Logger");
    SetAppDisplayName("Protek 506 Logger");
    SetVendorName("OpenSource");

#ifdef __UNIX__
    // Match the documented Linux location: ~/.config/Protek506Logger/
    wxStandardPaths::Get().SetFileLayout(wxStandardPaths::FileLayout_XDG);
#endif

#if defined(__WXMSW__) && wxCHECK_VERSION(3, 3, 0)
    MSWEnableDarkMode(wxApp::DarkMode_Auto);
#endif

    MainFrame* frame = new MainFrame("Protek 506 DMM Logger");
    frame->Show(true);
    return true;
}

int Protek506App::OnExit()
{
    return wxApp::OnExit();
}
