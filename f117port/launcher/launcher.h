// launcher.h -- the launcher window: choose the game folder, program and Mac art, then Play. Each Game settings
// item (Options, Graphics, Key bindings) shows its page in the window in place of the launcher.
#pragma once

#include <wx/frame.h>

#include <vector>

#include "game.h"
#include "keys.h"

class wxButton;
class wxCheckBox;
class wxChoice;
class wxSimplebook;
class wxSpinCtrl;
class wxGenericStaticBitmap;
class wxStaticText;
class wxTextCtrl;

extern const char* const APP_TITLE;

class LauncherFrame : public wxFrame {
public:
    LauncherFrame();
    // Headless check (--print-command FILE): writes the program and its arguments, one per line, as Play would run them.
    bool PrintCommand(const wxString& path) const;

private:
    wxWindow* CreateMainPage(wxWindow* parent);
    wxWindow* CreateKeysPage(wxWindow* parent);
    void CreateMenus();
#ifdef __WXMSW__
    WXLRESULT MSWWindowProc(WXUINT msg, WXWPARAM wParam, WXLPARAM lParam) override;
#endif

    // Checks the folder and the program and enables Play to match.
    void UpdateState();
    // Relabels the window sizes for the chosen aspect.
    void FillScales();
    void BrowseFolder();
    void BrowseProgram();
    void BrowseMacArt();
    GameOptions Options() const;
    void Play();
    void About();
    void Save();
    // Greys the Enhanced options out while Classic is checked.
    void UpdateEnhanced();

    void FitPage();
    int FitWidth(wxWindow* page, bool wide) const;
    int StatusWidth() const;
    // A Game settings page in place of the launcher; Apply keeps and saves its values, Cancel puts them back.
    wxWindow* CreateOptionsPage(wxWindow* parent);
    wxWindow* CreateGraphicsPage(wxWindow* parent);
    wxSizer* PageButtons(wxWindow* page, const wxString& applyTip, const wxString& cancelTip,
                         wxButton* defaults = nullptr);
    void OpenPage(int page);
    void ClosePage(bool apply);
    void Remember();
    void Restore();
    wxWindow* FirstControl(int page) const;
    // Key bindings: a new key for action i, the buttons from edited_.
    void ChangeKey(int action);
    void ShowEditedKeys();

    wxSimplebook* book_ = nullptr;
    wxTextCtrl* folder_ = nullptr;
    wxTextCtrl* program_ = nullptr;
    wxGenericStaticBitmap* statusIcon_ = nullptr;  // a click opens MAC_FILES when the Mac art is what is missing
    bool macWrong_ = false;
    wxStaticText* statusNote_ = nullptr;
    wxChoice* aspect_ = nullptr;
    wxChoice* scale_ = nullptr;
    wxCheckBox* fullscreen_ = nullptr;
    wxCheckBox* sound_ = nullptr;
    wxSpinCtrl* speed_ = nullptr;
    wxStaticText* renderLabel_ = nullptr;
    wxChoice* renderScale_ = nullptr;
    wxStaticText* frameLabel_ = nullptr;
    wxChoice* frameRate_ = nullptr;
    wxCheckBox* wide_ = nullptr;
    wxCheckBox* smooth_ = nullptr;
    wxCheckBox* night_ = nullptr;
    wxCheckBox* classic_ = nullptr;
    wxCheckBox* macCockpit_ = nullptr;
    wxString macKey_, macResult_;  // the last archive checked (path, size, time, program) and what was missing
    wxString MissingMacArt();
    wxStaticText* macLabel_ = nullptr;
    wxTextCtrl* macArt_ = nullptr;
    wxButton* macBrowse_ = nullptr;
    wxButton* play_ = nullptr;
    // The settings pages' values when the page shown was opened.
    struct {
        int aspect = 0, scale = 0, speed = 0, renderScale = 0, frameRate = 0;
        bool fullscreen = false, sound = true, wide = true, smooth = false, night = false, macCockpit = false,
             classic = false;
    } saved_;
    // The Key bindings page: one button per action.
    std::vector<wxButton*> keyButtons_;
    keys::Bindings bindings_;  // the game's keys, saved with the other options
    keys::Bindings edited_;    // on the Key bindings page
    bool loading_ = true;  // no edits are recorded while the window is built
};
