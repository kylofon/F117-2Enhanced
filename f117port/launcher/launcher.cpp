// launcher.cpp -- the launcher window.
#include "launcher.h"

#include <wx/artprov.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/dirdlg.h>
#include <wx/ffile.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/hyperlink.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/simplebook.h>
#include <wx/spinctrl.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/generic/statbmpg.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#ifdef __WXMSW__
#include <wx/msw/wrapcctl.h>
#include <shellapi.h>
#endif

#include <initializer_list>

#include "game.h"
#include "icon.h"
#include "keys.h"
#include "settings.h"
#include "version.h"

const char* const APP_TITLE = "F-117A Enhanced";

namespace {

const char* const WEBSITE = "https://kkania.com";
const char* const SUPPORT = "https://buymeacoffee.com/krzysztofkania";
const char* const SECTION = "Game";
const char* const MAC_FILES = "https://archive.org/details/f117a_stealth_fighter";

// The pages of the window: the launcher, then one per Game settings item.
enum { PAGE_MAIN, PAGE_OPTIONS, PAGE_GRAPHICS, PAGE_KEYS };

const int ID_OPTIONS = wxID_HIGHEST + 1, ID_GRAPHICS = wxID_HIGHEST + 2, ID_KEY_BINDINGS = wxID_HIGHEST + 3,
          ID_ABOUT = wxID_HIGHEST + 4;
// The Game settings items, greyed out while a page is open.
const int SETTINGS_ITEMS[] = {ID_OPTIONS, ID_GRAPHICS, ID_KEY_BINDINGS};

const int MIN_SCALE = 1, MAX_SCALE = 6, DEFAULT_SCALE = 3;
// The game's speed: retrace ticks (70.09 a second) a frame at least in flight (--frame-ticks; 0 = the original pacing only).
const int MAX_RENDER = 8;  // --render-scale 1..8 (Auto = 0)
const int MIN_TICKS = 0, MAX_TICKS = 20, DEFAULT_TICKS = 7;
// The window's client width in DIP: every page, or a wide one (Key bindings).
const int PAGE_WIDTH = 520, WIDE_PAGE_WIDTH = 780;

#ifdef __WXMSW__
HRESULT CALLBACK AboutCallback(HWND hwnd, UINT msg, WPARAM, LPARAM lp, LONG_PTR) {
    if (msg == TDN_HYPERLINK_CLICKED)
        ShellExecuteW(hwnd, L"open", reinterpret_cast<LPCWSTR>(lp), nullptr, nullptr, SW_SHOWNORMAL);
    return S_OK;
}
#else
// A label and a link on one line, for the portable About box.
void AddLink(wxWindow* parent, wxSizer* sizer, const wxString& label, const wxString& text, const wxString& url) {
    auto* line = new wxBoxSizer(wxHORIZONTAL);
    line->Add(new wxStaticText(parent, wxID_ANY, label + " "), 0, wxALIGN_CENTER_VERTICAL);
    line->Add(new wxHyperlinkCtrl(parent, wxID_ANY, text, url), 0, wxALIGN_CENTER_VERTICAL);
    sizer->Add(line);
}
#endif

// A small "i" icon whose hover label holds an explanation of the control beside it.
wxStaticBitmap* InfoIcon(wxWindow* parent, const wxString& text) {
    auto* icon = new wxStaticBitmap(parent, wxID_ANY, wxArtProvider::GetBitmapBundle(wxART_INFORMATION, wxART_MENU));
    icon->SetToolTip(text);
    return icon;
}

// `control` and an info icon after it, as one row.
wxSizer* WithInfo(wxWindow* control, const wxString& info) {
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(control, 0, wxALIGN_CENTER_VERTICAL);
    row->Add(InfoIcon(control->GetParent(), info), 0, wxALIGN_CENTER_VERTICAL | wxLEFT, control->FromDIP(6));
    return row;
}

// The top of a page with more than one section: its bold heading, with the page's explanation in an info icon.
void AddHeading(wxWindow* page, wxSizer* all, const wxString& heading, const wxString& info) {
    auto* title = new wxStaticText(page, wxID_ANY, heading);
    title->SetFont(page->GetFont().Bold().Scaled(1.2f));
    all->Add(WithInfo(title, info), 0, wxLEFT | wxRIGHT | wxTOP, page->FromDIP(12));
}

// A label, a text field, a Browse button and an info icon in a row of a two-column grid. Without `info` the
// icon's place is kept empty, so the fields and Browse buttons of all rows line up.
wxTextCtrl* PathRow(wxWindow* parent, wxFlexGridSizer* grid, const wxString& label, const wxString& tip,
                    wxButton** browse, const wxString& info = wxEmptyString) {
    grid->Add(new wxStaticText(parent, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto* text = new wxTextCtrl(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(parent->FromDIP(200), -1));
    text->SetToolTip(tip);
    *browse = new wxButton(parent, wxID_ANY, "B&rowse...");
    row->Add(text, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, parent->FromDIP(8));
    row->Add(*browse, 0, wxALIGN_CENTER_VERTICAL);
    wxStaticBitmap* icon = InfoIcon(parent, info);
    row->Add(icon, wxSizerFlags().CenterVertical().Border(wxLEFT, parent->FromDIP(6)).ReserveSpaceEvenIfHidden());
    if (info.empty()) icon->Hide();
    grid->Add(row, 1, wxEXPAND);
    return text;
}

}  // namespace

LauncherFrame::LauncherFrame()
    : wxFrame(nullptr, wxID_ANY, APP_TITLE, wxDefaultPosition, wxDefaultSize,
              wxDEFAULT_FRAME_STYLE & ~(wxRESIZE_BORDER | wxMAXIMIZE_BOX)) {
    SetIcons(AppIcons());
    bindings_ = keys::Load();
    edited_ = bindings_;

    // The launcher and, in its place while one is open, the Game settings pages.
    book_ = new wxSimplebook(this);
    book_->AddPage(CreateMainPage(book_), "Game");
    book_->AddPage(CreateOptionsPage(book_), "Options");
    book_->AddPage(CreateGraphicsPage(book_), "Graphics");
    book_->AddPage(CreateKeysPage(book_), "Key bindings");
    auto* all = new wxBoxSizer(wxVERTICAL);
    all->Add(book_, 1, wxEXPAND);
    SetSizer(all);
    CreateMenus();

    // Settings from the last run.
    wxString dir = settings::GetString(SECTION, "GameFolder", "");
    wxString program = settings::GetString(SECTION, "Program", "");
    folder_->ChangeValue(dir.empty() ? DefaultGameDir() : dir);
    program_->ChangeValue(program.empty() ? DefaultProgram() : program);
    aspect_->SetSelection(settings::GetInt(SECTION, "Aspect43", 1) != 0 ? 0 : 1);
    FillScales();
    scale_->SetSelection(
        wxMax(MIN_SCALE, wxMin(MAX_SCALE, settings::GetInt(SECTION, "Scale", DEFAULT_SCALE))) - MIN_SCALE);
    fullscreen_->SetValue(settings::GetInt(SECTION, "Fullscreen", 0) != 0);
    sound_->SetValue(settings::GetInt(SECTION, "Sound", 1) != 0);
    speed_->SetValue(wxMax(MIN_TICKS, wxMin(MAX_TICKS, settings::GetInt(SECTION, "FrameTicks", DEFAULT_TICKS))));
    renderScale_->SetSelection(wxMax(0, wxMin(MAX_RENDER, settings::GetInt(SECTION, "RenderScale", 0))));
    frameRate_->SetSelection(wxMax(0, wxMin(3, settings::GetInt(SECTION, "FrameRate", 0))));
    wide_->SetValue(settings::GetInt(SECTION, "Wide", 1) != 0);
    smooth_->SetValue(settings::GetInt(SECTION, "SmoothShading", 0) != 0);
    night_->SetValue(settings::GetInt(SECTION, "TrueNight", 0) != 0);
    classic_->SetValue(settings::GetInt(SECTION, "Classic", 0) != 0);
    macArt_->ChangeValue(settings::GetString(SECTION, "MacArt", ""));
    macCockpit_->SetValue(settings::GetInt(SECTION, "MacCockpit", macArt_->GetValue().empty() ? 0 : 1) != 0);
    UpdateEnhanced();
    ShowEditedKeys();
    loading_ = false;
    UpdateState();

    Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& event) {
        if (event.GetActive()) UpdateState();  // files may have been copied in meanwhile
        event.Skip();
    });
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
        if (event.GetKeyCode() == WXK_ESCAPE && !event.HasAnyModifiers() && book_->GetSelection() != PAGE_MAIN)
            ClosePage(false);  // Esc = Cancel on a settings page
        else
            event.Skip();
    });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) {
        if (book_->GetSelection() != PAGE_MAIN) ClosePage(false);  // what wasn't applied isn't kept
        Save();
        Destroy();
    });

    FitPage();
    if (!settings::RestoreWindowPosition(SECTION, this)) Centre();
}

wxWindow* LauncherFrame::CreateMainPage(wxWindow* parent) {
    auto* page = new wxPanel(parent);
    const int margin = FromDIP(12), gap = FromDIP(8), small = FromDIP(4);

    // Game files
    auto* filesBox = new wxStaticBoxSizer(wxVERTICAL, page, "Game files");
    wxWindow* fb = filesBox->GetStaticBox();
    auto* filesGrid = new wxFlexGridSizer(2, gap, gap);
    filesGrid->AddGrowableCol(1);
    wxButton* browseFolder = nullptr;
    wxButton* browseProgram = nullptr;
    folder_ = PathRow(fb, filesGrid, "&Folder:",
                      "The folder with the original game's files (F117.COM, START.EXE, VGAME.EXE and the rest).",
                      &browseFolder,
                      "The game saves its pilot roster and preferences in this folder, so it must be writable "
                      "(not under Program Files).");
    program_ = PathRow(fb, filesGrid, "&Program:", "f117-enhanced, the game.", &browseProgram);
    // Used only by the Mac cockpit (Game settings > Graphics), greyed out otherwise.
    macArt_ = PathRow(fb, filesGrid, "&Mac art:",
                      "Your own copy of the Mac release: its StuffIt archive (e.g. f117a_stealth_fighter.sit), "
                      "or a folder made from it with tools/mac_art.py (see the README).",
                      &macBrowse_, wxString::FromUTF8("Used by the Mac cockpit (Game settings > Graphics…)."));
    macLabel_ = static_cast<wxStaticText*>(filesGrid->GetItem(filesGrid->GetItemCount() - 2)->GetWindow());
    auto* statusRow = new wxBoxSizer(wxHORIZONTAL);
    // The generic control: the native one gets no mouse clicks on Windows.
    statusIcon_ = new wxGenericStaticBitmap(fb, wxID_ANY, wxArtProvider::GetBitmapBundle(wxART_WARNING, wxART_MENU));
    statusIcon_->Bind(wxEVT_LEFT_UP, [this](wxMouseEvent&) {
        if (macWrong_) wxLaunchDefaultBrowser(MAC_FILES);
    });
    statusNote_ = new wxStaticText(fb, wxID_ANY, wxEmptyString);
    statusRow->Add(statusIcon_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, small);
    statusRow->Add(statusNote_, 1, wxALIGN_CENTER_VERTICAL);
    filesBox->Add(filesGrid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, gap);
    filesBox->Add(statusRow, 0, wxEXPAND | wxALL, gap);
    for (wxTextCtrl* field : {folder_, program_, macArt_})
        field->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
            if (!loading_) UpdateState();
        });
    browseFolder->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { BrowseFolder(); });
    browseProgram->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { BrowseProgram(); });
    macBrowse_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { BrowseMacArt(); });

    // Buttons
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    play_ = new wxButton(page, wxID_ANY, "&Play");
    auto* close = new wxButton(page, wxID_CLOSE, "Close");
    buttons->AddStretchSpacer();
    buttons->Add(play_, 0, wxRIGHT, gap);
    buttons->Add(close);
    play_->SetDefault();
    play_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Play(); });
    close->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Close(); });

    auto* all = new wxBoxSizer(wxVERTICAL);
    all->Add(filesBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    all->Add(buttons, 0, wxEXPAND | wxALL, margin);
    page->SetSizer(all);
    return page;
}

wxWindow* LauncherFrame::CreateOptionsPage(wxWindow* parent) {
    auto* page = new wxPanel(parent);
    const int margin = FromDIP(12), gap = FromDIP(8);

    auto* optionsBox = new wxStaticBoxSizer(wxVERTICAL, page, "Options");
    wxWindow* ob = optionsBox->GetStaticBox();
    auto* grid = new wxFlexGridSizer(2, gap, gap);
    grid->Add(new wxStaticText(ob, wxID_ANY, "Game &speed:"), 0, wxALIGN_CENTER_VERTICAL);
    auto* speedRow = new wxBoxSizer(wxHORIZONTAL);
    speed_ = new wxSpinCtrl(ob, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(FromDIP(64), -1),
                            wxSP_ARROW_KEYS, MIN_TICKS, MAX_TICKS, DEFAULT_TICKS);
    speed_->SetToolTip("Retrace ticks (70 a second) each frame takes at least in flight.");
    speedRow->Add(speed_, 0, wxALIGN_CENTER_VERTICAL);
    speedRow->Add(InfoIcon(ob, "The game's speed and sound, and Classic (all the enhancements off)."), 0, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(6));
    grid->Add(speedRow, 0, wxALIGN_CENTER_VERTICAL);
    optionsBox->Add(grid, 0, wxLEFT | wxRIGHT | wxTOP, gap);
    sound_ = new wxCheckBox(ob, wxID_ANY, "S&ound");
    sound_->SetToolTip("AdLib music and effects; off runs the game silently. Whatever sound device the game's "
                       "setup chose is played as AdLib in this version.");
    optionsBox->Add(sound_, 0, wxLEFT | wxRIGHT | wxTOP, gap);
    classic_ = new wxCheckBox(ob, wxID_ANY, "&Classic (all enhancements off)");
    classic_->SetToolTip("Plays exactly like the original 320x200 game, whatever the Enhanced options on the "
                         "Graphics page say.");
    optionsBox->Add(classic_, 0, wxALL, gap);
    classic_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { UpdateEnhanced(); });

    auto* all = new wxBoxSizer(wxVERTICAL);
    all->Add(optionsBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    all->Add(PageButtons(page, "Keep these options and go back.", "Go back without changing the options."), 0,
             wxEXPAND | wxALL, margin);
    page->SetSizer(all);
    return page;
}

wxWindow* LauncherFrame::CreateGraphicsPage(wxWindow* parent) {
    auto* page = new wxPanel(parent);
    const int margin = FromDIP(12), gap = FromDIP(8);

    // The window
    auto* windowBox = new wxStaticBoxSizer(wxVERTICAL, page, "Window");
    wxWindow* wb = windowBox->GetStaticBox();
    auto* grid = new wxFlexGridSizer(2, gap, gap);
    grid->Add(new wxStaticText(wb, wxID_ANY, "&Aspect:"), 0, wxALIGN_CENTER_VERTICAL);
    aspect_ = new wxChoice(wb, wxID_ANY);
    aspect_->Append("4:3 (as on a VGA monitor)");
    aspect_->Append("1:1 (square pixels)");
    aspect_->SetToolTip("4:3 stretches the 320x200 picture to a 4:3 area like the monitors of 1991; 1:1 shows "
                        "it with square pixels.");
    grid->Add(aspect_, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(new wxStaticText(wb, wxID_ANY, "&Window size:"), 0, wxALIGN_CENTER_VERTICAL);
    scale_ = new wxChoice(wb, wxID_ANY);
    scale_->SetToolTip("The window's size when the game starts. Alt+Enter switches to full screen.");
    grid->Add(scale_, 0, wxALIGN_CENTER_VERTICAL);
    windowBox->Add(grid, 0, wxLEFT | wxRIGHT | wxTOP, gap);
    fullscreen_ = new wxCheckBox(wb, wxID_ANY, "Start in f&ull screen");
    fullscreen_->SetToolTip("Alt+Enter switches between full screen and a window in the game.");
    windowBox->Add(fullscreen_, 0, wxALL, gap);
    aspect_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { FillScales(); });

    // What this version adds to the picture, off with Classic (Options)
    auto* enhBox = new wxStaticBoxSizer(wxVERTICAL, page, "Enhanced");
    wxWindow* eb = enhBox->GetStaticBox();
    auto* enhGrid = new wxFlexGridSizer(2, gap, gap);
    renderLabel_ = new wxStaticText(eb, wxID_ANY, "&Render scale:");
    enhGrid->Add(renderLabel_, 0, wxALIGN_CENTER_VERTICAL);
    renderScale_ = new wxChoice(eb, wxID_ANY);
    renderScale_->Append("Auto");
    for (int n = 1; n <= MAX_RENDER; ++n) renderScale_->Append(wxString::Format("%d" L"×", n));
    renderScale_->SetToolTip("How many times finer than the original 320x200 the 3D view and the displays are drawn; "
                             "Auto picks it from the window size.");
    enhGrid->Add(renderScale_, 0, wxALIGN_CENTER_VERTICAL);
    frameLabel_ = new wxStaticText(eb, wxID_ANY, "Frame ra&te:");
    enhGrid->Add(frameLabel_, 0, wxALIGN_CENTER_VERTICAL);
    frameRate_ = new wxChoice(eb, wxID_ANY);
    frameRate_->Append("Monitor");
    frameRate_->Append("60");
    frameRate_->Append("30");
    frameRate_->Append("Off");
    frameRate_->SetToolTip("How many pictures a second the game draws: Monitor follows the screen's refresh; 60 and 30 "
                           "draw at that rate; Off draws one picture per game step.");
    enhGrid->Add(frameRate_, 0, wxALIGN_CENTER_VERTICAL);
    enhBox->Add(enhGrid, 0, wxLEFT | wxRIGHT | wxTOP, gap);
    wide_ = new wxCheckBox(eb, wxID_ANY, "Wi&de view");
    wide_->SetToolTip("Shows more of the world to the left and right of the original 4:3 picture on a wider window.");
    enhBox->Add(wide_, 0, wxLEFT | wxRIGHT | wxTOP, gap);
    smooth_ = new wxCheckBox(eb, wxID_ANY, "Smooth distance &shading");
    smooth_->SetToolTip("Fades objects and ground into the distance smoothly instead of in the original's steps.");
    enhBox->Add(smooth_, 0, wxLEFT | wxRIGHT | wxTOP, gap);
    night_ = new wxCheckBox(eb, wxID_ANY, "True &night");
    night_->SetToolTip("Makes night flights really dark: a near black sky and ground and objects fading into the dark with distance.");
    enhBox->Add(night_, 0, wxLEFT | wxRIGHT | wxTOP, gap);
    macCockpit_ = new wxCheckBox(eb, wxID_ANY, "Mac &cockpit");
    macCockpit_->SetToolTip("The cockpit and side views of the Mac release, from the Mac art file chosen in the launcher's Game files.");
    enhBox->Add(macCockpit_, 0, wxALL, gap);
    macCockpit_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { UpdateEnhanced(); });

    auto* all = new wxBoxSizer(wxVERTICAL);
    AddHeading(page, all, "Graphics", "The game's window and picture; Classic (Options) turns the Enhanced ones off.");
    all->Add(windowBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    all->Add(enhBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    all->Add(PageButtons(page, "Keep these options and go back.", "Go back without changing the options."), 0,
             wxEXPAND | wxALL, margin);
    page->SetSizer(all);
    return page;
}

wxWindow* LauncherFrame::CreateKeysPage(wxWindow* parent) {
    auto* page = new wxPanel(parent);
    const int margin = FromDIP(12), gap = FromDIP(8), small = FromDIP(4);

    // A tab per group, the actions in two columns of label and key button that share the width.
    keyButtons_.resize(keys::ACTION_COUNT);
    auto* tabs = new wxNotebook(page, wxID_ANY);
    for (int g = 0; g < keys::GROUP_COUNT; ++g) {
        std::vector<int> mine;
        for (int i = 0; i < keys::ACTION_COUNT; ++i)
            if (keys::ACTIONS[i].group == g) mine.push_back(i);
        auto* tab = new wxPanel(tabs);
        auto* columns = new wxBoxSizer(wxHORIZONTAL);
        const int rows = static_cast<int>(mine.size() + 1) / 2;
        for (int c = 0; c < 2; ++c) {
            auto* grid = new wxFlexGridSizer(2, small, gap);
            grid->AddGrowableCol(1);
            for (int r = 0; r < rows; ++r) {
                const int at = r + c * rows;
                if (at >= static_cast<int>(mine.size())) break;
                const int i = mine[at];
                grid->Add(new wxStaticText(tab, wxID_ANY, keys::ACTIONS[i].label), 0, wxALIGN_CENTER_VERTICAL);
                auto* button = new wxButton(tab, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(FromDIP(120), -1));
                button->Bind(wxEVT_BUTTON, [this, i](wxCommandEvent&) { ChangeKey(i); });
                grid->Add(button, 0, wxALIGN_CENTER_VERTICAL | wxEXPAND);
                keyButtons_[i] = button;
            }
            columns->Add(grid, 1, c ? wxLEFT : 0, margin);
        }
        auto* tabSizer = new wxBoxSizer(wxVERTICAL);
        tabSizer->Add(columns, 0, wxEXPAND | wxALL, gap);
        tab->SetSizer(tabSizer);
        tabs->AddPage(tab, keys::GROUP_TITLES[g]);
    }

    auto* fixedBox = new wxStaticBoxSizer(wxVERTICAL, page, "Keys that keep their job");
    wxWindow* xb = fixedBox->GetStaticBox();
    auto* fixedGrid = new wxFlexGridSizer(2, small, FromDIP(16));
    for (int i = 0; i < keys::FIXED_COUNT; ++i) {
        fixedGrid->Add(new wxStaticText(xb, wxID_ANY, keys::FIXED[i].keys));
        fixedGrid->Add(new wxStaticText(xb, wxID_ANY, keys::FIXED[i].what));
    }
    fixedBox->Add(fixedGrid, 0, wxALL, gap);

    auto* defaults = new wxButton(page, wxID_ANY, "&Default");
    defaults->SetToolTip("Put every key back as the game has it.");
    defaults->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        edited_ = keys::Defaults();
        ShowEditedKeys();
    });

    auto* all = new wxBoxSizer(wxVERTICAL);
    AddHeading(page, all, "Key bindings",
               "Click a key to change it, then press the new key. Changed keys are shown in bold.");
    all->Add(tabs, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    all->Add(fixedBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    all->Add(PageButtons(page, "Keep these keys and go back.", "Go back without changing the keys.", defaults), 0,
             wxEXPAND | wxALL, margin);
    page->SetSizer(all);
    return page;
}

// Apply and Cancel at the bottom of a settings page, with `defaults` (if any) on the left.
wxSizer* LauncherFrame::PageButtons(wxWindow* page, const wxString& applyTip, const wxString& cancelTip,
                                    wxButton* defaults) {
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* apply = new wxButton(page, wxID_APPLY, "&Apply");
    apply->SetToolTip(applyTip);
    auto* cancel = new wxButton(page, wxID_CANCEL, "Cancel");
    cancel->SetToolTip(cancelTip);
    if (defaults) buttons->Add(defaults);
    buttons->AddStretchSpacer();
    buttons->Add(apply, 0, wxRIGHT, FromDIP(8));
    buttons->Add(cancel);
    apply->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ClosePage(true); });
    cancel->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ClosePage(false); });
    return buttons;
}

void LauncherFrame::CreateMenus() {
    auto* file = new wxMenu;
    file->Append(wxID_EXIT, "E&xit\tAlt+F4");
    auto* settingsMenu = new wxMenu;
    settingsMenu->Append(ID_OPTIONS, wxString::FromUTF8("&Options…"));
    settingsMenu->Append(ID_GRAPHICS, wxString::FromUTF8("&Graphics…"));
    settingsMenu->Append(ID_KEY_BINDINGS, wxString::FromUTF8("&Key bindings…"));

    auto* bar = new wxMenuBar;
    bar->Append(file, "&File");
    bar->Append(settingsMenu, "&Game settings");
#ifndef __WXMSW__
    auto* about = new wxMenu;
    about->Append(ID_ABOUT, wxString::FromUTF8("&About ") + APP_TITLE + wxString::FromUTF8("…"));
    bar->Append(about, "A&bout");
#endif
    SetMenuBar(bar);
#ifdef __WXMSW__
    // A top-level About item that acts straight away, which wxWidgets menus
    // can't express; MSWWindowProc handles its command.
    const HMENU native = static_cast<HMENU>(bar->GetHMenu());
    AppendMenuW(native, MF_STRING, ID_ABOUT, L"A&bout");
    DrawMenuBar(static_cast<HWND>(GetHWND()));
#endif

    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Close(); }, wxID_EXIT);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { OpenPage(PAGE_OPTIONS); }, ID_OPTIONS);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { OpenPage(PAGE_GRAPHICS); }, ID_GRAPHICS);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { OpenPage(PAGE_KEYS); }, ID_KEY_BINDINGS);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { About(); }, ID_ABOUT);
}

#ifdef __WXMSW__
WXLRESULT LauncherFrame::MSWWindowProc(WXUINT msg, WXWPARAM wParam, WXLPARAM lParam) {
    if (msg == WM_COMMAND && LOWORD(wParam) == ID_ABOUT && lParam == 0) {
        CallAfter([this] { About(); });
        return 0;
    }
    return wxFrame::MSWWindowProc(msg, wParam, lParam);
}
#endif

void LauncherFrame::FillScales() {
    const int pick = scale_->GetSelection();
    const int h = aspect_->GetSelection() == 1 ? 200 : 240;
    scale_->Clear();
    for (int s = MIN_SCALE; s <= MAX_SCALE; ++s) scale_->Append(wxString::Format(L"%d × %d", 320 * s, h * s));
    scale_->SetSelection(pick >= 0 ? pick : DEFAULT_SCALE - MIN_SCALE);
}

void LauncherFrame::UpdateEnhanced() {
    const bool on = !classic_->GetValue();
    for (wxWindow* w : std::initializer_list<wxWindow*>{renderLabel_, renderScale_, frameLabel_, frameRate_, wide_, smooth_, night_, macCockpit_})
        w->Enable(on);
    const bool mac = on && macCockpit_->GetValue();
    for (wxWindow* w : std::initializer_list<wxWindow*>{macLabel_, macArt_, macBrowse_}) w->Enable(mac);
    if (!loading_) UpdateState();
}

// What the Mac cockpit misses, empty = ready. A folder (tools/mac_art.py) needs the four pictures the game reads
// (src/enhanced/macart.c); an archive or resource fork is checked by the game itself (--mac-art-test), once per file.
wxString LauncherFrame::MissingMacArt() {
    const wxString path = macArt_->GetValue().Strip(wxString::both);
    if (path.empty()) return "Mac cockpit: choose the Mac release's .sit archive.";
    if (wxFileName::DirExists(path)) {
        for (const char* name : {"CockpitOff", "LeftCock", "RightCock", "RearCock"}) {
            const wxString file = wxString(name) + ".mpic";
            if (!wxFileName::FileExists(wxFileName(path, file).GetFullPath()))
                return wxString::Format("Mac cockpit: %s is missing in the folder.", file);
        }
        return "";
    }
    if (!wxFileName::FileExists(path)) return "Mac cockpit: the Mac art file isn't there.";
    const wxFileName fn(path);
    const wxString program = program_->GetValue();
    const wxString key = path + "|" + fn.GetSize().ToString() + "|" + fn.GetModificationTime().FormatISOCombined() + "|" + program;
    if (key != macKey_) {
        macKey_ = key;
        wxBusyCursor busy;
        const wxString argv0 = program, a1 = "--mac-art", a3 = "--mac-art-test";
        const wchar_t* argv[] = {argv0.wc_str(), a1.wc_str(), path.wc_str(), a3.wc_str(), nullptr};
        const long rc = wxExecute(argv, wxEXEC_SYNC | wxEXEC_HIDE_CONSOLE | wxEXEC_NODISABLE);
        macResult_ = rc == 0 ? wxString()
                             : wxString("Mac cockpit: no Mac cockpit pictures in this file (choose the full game's .sit, not an update).");
    }
    return macResult_;
}

void LauncherFrame::UpdateState() {
    const wxString dir = folder_->GetValue(), program = program_->GetValue();
    const bool exists = wxFileName::FileExists(program);
    const bool dos = exists && IsDosProgram(program);
    const bool haveProgram = exists && !dos;
    const wxString missing = MissingGameFile(dir);
    const wxString macMissing =
        haveProgram && missing.empty() && !classic_->GetValue() && macCockpit_->GetValue() ? MissingMacArt() : wxString();
    wxString note;
    if (!missing.empty())
        note = wxString::Format("This folder needs the game's files: %s is missing.", missing);
    else if (dos)
        note = wxString::Format("%s is the original DOS game, not the port: choose f117-enhanced.exe.",
                                wxFileName(program).GetFullName());
    else if (!haveProgram)
        note = wxString::Format("%s isn't there.", wxFileName(program).GetFullName());
    else if (!macMissing.empty())
        note = macMissing;
    else
        note = "Found the game's files.";
    const bool ok = haveProgram && missing.empty() && macMissing.empty();
    statusIcon_->Show(!ok);
    macWrong_ = !macMissing.empty();
    statusIcon_->SetCursor(macWrong_ ? wxCursor(wxCURSOR_HAND) : wxNullCursor);
    statusIcon_->SetToolTip(macWrong_ ? "Get the Mac release at the Internet Archive" : "");
    statusNote_->SetLabel(note);
    statusNote_->Wrap(StatusWidth());  // a long note takes more lines, not a wider window
    play_->Enable(ok);
    play_->GetParent()->Layout();
    if (book_->GetSelection() == PAGE_MAIN) FitPage();
}

void LauncherFrame::BrowseFolder() {
    wxDirDialog dialog(this, "Choose the folder with the game's files", folder_->GetValue(),
                       wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) folder_->SetValue(dialog.GetPath());  // raises wxEVT_TEXT
}

void LauncherFrame::BrowseMacArt() {
    wxFileName current(macArt_->GetValue());
    wxFileDialog dialog(this, "Choose the Mac release's StuffIt archive (e.g. f117a_stealth_fighter.sit)", current.GetPath(),
                        current.GetFullName(), "StuffIt archives (*.sit)|*.sit|All files (*.*)|*.*",
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) macArt_->SetValue(dialog.GetPath());  // raises wxEVT_TEXT
}

void LauncherFrame::BrowseProgram() {
    wxFileName current(program_->GetValue());
#ifdef __WXMSW__
    const char* const filter = "Programs (*.exe)|*.exe|All files (*.*)|*.*";
#else
    const char* const filter = "All files|*";
#endif
    wxFileDialog dialog(this, "Choose f117-enhanced", current.GetPath(), current.GetFullName(), filter,
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) program_->SetValue(dialog.GetPath());  // raises wxEVT_TEXT
}

GameOptions LauncherFrame::Options() const {
    GameOptions options;
    options.program = wxFileName(program_->GetValue()).GetFullPath();
    options.gameDir = wxFileName(folder_->GetValue()).GetFullPath();
    options.aspect43 = aspect_->GetSelection() != 1;
    options.scale = scale_->GetSelection() + MIN_SCALE;
    options.fullscreen = fullscreen_->GetValue();
    options.sound = sound_->GetValue();
    options.frameTicks = speed_->GetValue();
    options.classic = classic_->GetValue();
    options.renderScale = renderScale_->GetSelection();
    options.frameRate = frameRate_->GetSelection();
    options.wide = wide_->GetValue();
    options.smoothShading = smooth_->GetValue();
    options.trueNight = night_->GetValue();
    if (macCockpit_->GetValue()) {
        const wxString mac = macArt_->GetValue().Strip(wxString::both);
        if (!mac.empty()) options.macArt = wxFileName::DirExists(mac) ? wxFileName::DirName(mac).GetPath() : wxFileName(mac).GetFullPath();
    }
    options.keys = keys::Argument(bindings_);
    return options;
}

bool LauncherFrame::PrintCommand(const wxString& path) const {
    wxFFile out(path, "wb");
    if (!out.IsOpened()) return false;
    for (const wxString& a : GameArguments(Options())) out.Write(a + wxString(wxUniChar(10)), wxConvUTF8);
    return true;
}

void LauncherFrame::Play() {
    Save();
    const GameOptions options = Options();
    wxString error;
    if (!LaunchGame(options, error)) wxMessageBox(error, APP_TITLE, wxOK | wxICON_ERROR, this);
}

void LauncherFrame::Save() {
    // A folder or program left at its default is stored empty, so it follows the launcher if it moves.
    const wxString dir = folder_->GetValue(), program = program_->GetValue();
    settings::SetString(SECTION, "GameFolder",
                        wxFileName(dir).SameAs(wxFileName(DefaultGameDir())) ? wxString() : dir);
    settings::SetString(SECTION, "Program",
                        wxFileName(program).SameAs(wxFileName(DefaultProgram())) ? wxString() : program);
    settings::SetInt(SECTION, "Aspect43", aspect_->GetSelection() != 1 ? 1 : 0);
    settings::SetInt(SECTION, "Scale", scale_->GetSelection() + MIN_SCALE);
    settings::SetInt(SECTION, "Fullscreen", fullscreen_->GetValue() ? 1 : 0);
    settings::SetInt(SECTION, "Sound", sound_->GetValue() ? 1 : 0);
    settings::SetInt(SECTION, "FrameTicks", speed_->GetValue());
    settings::SetInt(SECTION, "RenderScale", renderScale_->GetSelection());
    settings::SetInt(SECTION, "FrameRate", frameRate_->GetSelection());
    settings::SetInt(SECTION, "Wide", wide_->GetValue() ? 1 : 0);
    settings::SetInt(SECTION, "SmoothShading", smooth_->GetValue() ? 1 : 0);
    settings::SetInt(SECTION, "TrueNight", night_->GetValue() ? 1 : 0);
    settings::SetInt(SECTION, "Classic", classic_->GetValue() ? 1 : 0);
    settings::SetString(SECTION, "MacArt", macArt_->GetValue().Strip(wxString::both));
    settings::SetInt(SECTION, "MacCockpit", macCockpit_->GetValue() ? 1 : 0);
    settings::SaveWindowPosition(SECTION, this);
}

// The window's client width for a page: PAGE_WIDTH, or WIDE_PAGE_WIDTH for a wide one; the page's own if it
// needs more.
int LauncherFrame::FitWidth(wxWindow* page, bool wide) const {
    return wxMax(FromDIP(wide ? WIDE_PAGE_WIDTH : PAGE_WIDTH), page->GetBestSize().x);
}

// The status note's width on the main page: the window's less the margins, the Game files box and the icon.
int LauncherFrame::StatusWidth() const {
    return FromDIP(PAGE_WIDTH - 2 * 12 - 2 * 8 - 12 - 16 - 4);
}

// The window takes the width of FitWidth and the height of the page shown (the book on its own would take the
// largest page's), so switching pages keeps the width and only the height changes.
void LauncherFrame::FitPage() {
    wxWindow* page = book_->GetCurrentPage();
    SetClientSize(FitWidth(page, book_->GetSelection() == PAGE_KEYS), page->GetBestSize().y);
}

void LauncherFrame::ShowEditedKeys() {
    for (int i = 0; i < keys::ACTION_COUNT; ++i) {
        const wxString name = keys::Name(edited_[i]);
        // Buttons treat '&' as a mnemonic marker.
        wxString label = name;
        label.Replace("&", "&&");
        keyButtons_[i]->SetLabel(label);
        keyButtons_[i]->SetToolTip(wxString::Format("%s: %s. Click to change it.", keys::ACTIONS[i].label, name));
        // A key that differs from the game's own stands out.
        wxFont font = keyButtons_[i]->GetParent()->GetFont();
        if (edited_[i] != keys::ACTIONS[i].def) font.MakeBold();
        keyButtons_[i]->SetFont(font);
    }
    book_->GetPage(PAGE_KEYS)->Layout();
}

// The settings pages' values when a page opens, for Cancel.
void LauncherFrame::Remember() {
    saved_.aspect = aspect_->GetSelection();
    saved_.scale = scale_->GetSelection();
    saved_.speed = speed_->GetValue();
    saved_.fullscreen = fullscreen_->GetValue();
    saved_.sound = sound_->GetValue();
    saved_.renderScale = renderScale_->GetSelection();
    saved_.frameRate = frameRate_->GetSelection();
    saved_.wide = wide_->GetValue();
    saved_.smooth = smooth_->GetValue();
    saved_.night = night_->GetValue();
    saved_.macCockpit = macCockpit_->GetValue();
    saved_.classic = classic_->GetValue();
}

void LauncherFrame::Restore() {
    aspect_->SetSelection(saved_.aspect);
    FillScales();
    scale_->SetSelection(saved_.scale);
    speed_->SetValue(saved_.speed);
    fullscreen_->SetValue(saved_.fullscreen);
    sound_->SetValue(saved_.sound);
    renderScale_->SetSelection(saved_.renderScale);
    frameRate_->SetSelection(saved_.frameRate);
    wide_->SetValue(saved_.wide);
    smooth_->SetValue(saved_.smooth);
    night_->SetValue(saved_.night);
    macCockpit_->SetValue(saved_.macCockpit);
    classic_->SetValue(saved_.classic);
    UpdateEnhanced();
}

wxWindow* LauncherFrame::FirstControl(int page) const {
    if (page == PAGE_KEYS) return keyButtons_.front();
    if (page == PAGE_GRAPHICS) return aspect_;
    return speed_;
}

void LauncherFrame::OpenPage(int page) {
    if (book_->GetSelection() != PAGE_MAIN) return;
    Remember();
    if (page == PAGE_KEYS) {
        edited_ = bindings_;
        ShowEditedKeys();
    }
    book_->ChangeSelection(page);
    FitPage();
    for (int id : SETTINGS_ITEMS) GetMenuBar()->Enable(id, false);
    SetDefaultItem(book_->GetPage(page)->FindWindow(wxID_APPLY));
    FirstControl(page)->SetFocus();
}

void LauncherFrame::ClosePage(bool apply) {
    const int page = book_->GetSelection();
    if (page == PAGE_MAIN) return;
    if (!apply) {
        Restore();
    } else if (page == PAGE_KEYS) {
        bindings_ = edited_;
        keys::Save(bindings_);
    } else {
        Save();
    }
    book_->ChangeSelection(PAGE_MAIN);
    FitPage();
    for (int id : SETTINGS_ITEMS) GetMenuBar()->Enable(id, true);
    SetDefaultItem(play_);
    play_->SetFocus();
}

void LauncherFrame::ChangeKey(int action) {
    const wxString label = keys::ACTIONS[action].label;
    const int key = keys::AskKey(this, label);
    if (key < 0 || key == edited_[action]) return;
    if (key != 0) {
        for (int other = 0; other < keys::ACTION_COUNT; ++other) {
            if (other == action || edited_[other] != key) continue;
            const wxString question = wxString::Format(
                "%s is already the key for %s.\n\nUse it for %s instead? %s will have no key.", keys::Name(key),
                keys::ACTIONS[other].label, label, keys::ACTIONS[other].label);
            if (wxMessageBox(question, "Key bindings", wxYES_NO | wxICON_QUESTION, this) != wxYES) return;
            edited_[other] = 0;
        }
    }
    edited_[action] = key;
    ShowEditedKeys();
}

void LauncherFrame::About() {
    const wxString title = wxString("About ") + APP_TITLE;
    const wxString heading = wxString(APP_TITLE) + " " + APP_VERSION_TEXT;
    const wxString blurb = "Starts f117-enhanced, the SDL3 port of F-117A Nighthawk Stealth Fighter 2.0 (MicroProse, 1991), with higher resolution and the Enhanced options.";
#ifdef __WXMSW__
    // The Windows task dialog.
    const wxString content = wxString::Format(
        "%s\n\n"
        "Author: Krzysztof Kania\n"
        "Website: <a href=\"%s\">kkania.com</a>\n"
        "Support: <a href=\"%s\">buymeacoffee.com/krzysztofkania</a>",
        blurb, WEBSITE, SUPPORT);
    wxIcon icon;
    icon.CopyFromBitmap(AppBitmap(FromDIP(32)));
    TASKDIALOGCONFIG dialog{};
    dialog.cbSize = sizeof dialog;
    dialog.hwndParent = static_cast<HWND>(GetHWND());
    dialog.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_USE_HICON_MAIN | TDF_ALLOW_DIALOG_CANCELLATION |
                     TDF_POSITION_RELATIVE_TO_WINDOW;
    dialog.dwCommonButtons = TDCBF_OK_BUTTON;
    dialog.pszWindowTitle = title.wc_str();
    dialog.hMainIcon = static_cast<HICON>(icon.GetHICON());
    dialog.pszMainInstruction = heading.wc_str();
    dialog.pszContent = content.wc_str();
    dialog.pfCallback = AboutCallback;
    TaskDialogIndirect(&dialog, nullptr, nullptr, nullptr);
#else
    wxDialog dialog(this, wxID_ANY, title);
    auto* body = new wxBoxSizer(wxHORIZONTAL);
    body->Add(new wxStaticBitmap(&dialog, wxID_ANY, AppBitmap(dialog.FromDIP(48))), 0, wxALL, dialog.FromDIP(12));

    auto* text = new wxBoxSizer(wxVERTICAL);
    auto* headingText = new wxStaticText(&dialog, wxID_ANY, heading);
    headingText->SetFont(dialog.GetFont().Bold().Scaled(1.3f));
    text->Add(headingText, 0, wxBOTTOM, dialog.FromDIP(8));
    text->Add(new wxStaticText(&dialog, wxID_ANY, blurb), 0, wxBOTTOM, dialog.FromDIP(12));
    text->Add(new wxStaticText(&dialog, wxID_ANY, "Author: Krzysztof Kania"));
    AddLink(&dialog, text, "Website:", "kkania.com", WEBSITE);
    AddLink(&dialog, text, "Support:", "buymeacoffee.com/krzysztofkania", SUPPORT);
    body->Add(text, 1, wxTOP | wxRIGHT | wxBOTTOM, dialog.FromDIP(12));

    auto* all = new wxBoxSizer(wxVERTICAL);
    all->Add(body, 1, wxEXPAND);
    all->Add(dialog.CreateStdDialogButtonSizer(wxOK), 0, wxEXPAND | wxALL, dialog.FromDIP(8));
    dialog.SetSizerAndFit(all);
    dialog.CentreOnParent();
    dialog.ShowModal();
#endif
}
