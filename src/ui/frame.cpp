/**
 * Main app frame window and GUI components.
 *
 * --License Boilerplate Placeholder--
 *
 */

#include "frame.hpp"

#include <wx/colour.h>
#include <wx/grid.h>
#include <wx/numformatter.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/timer.h>
#include <wx/valnum.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>

#include "constants.hpp"
#include "deadzone.hpp"
#include "log.hpp"
#include "pipeserver.hpp"
#include "settings/settings.hpp"
#include "shell.hpp"
#include "threads.hpp"
#include "trackers.hpp"
#include "types.hpp"
#include "utility.hpp"
#include "version.hpp"
#include "win-monitor-info.hpp"

#include "ui/control-id.hpp"
#include "ui/dialog-display-edit.hpp"
#include "ui/dialog-profile-selector.hpp"
#include "ui/dialog-settings.hpp"
#include "ui/grid-group-header.hpp"

static const wxSize k_default_button_size = wxSize(110, 25);
static const wxSize k_default_button_size_2 = wxSize(150, 25);
static const wxTextValidator alphanumeric_validator(wxFILTER_ALPHANUMERIC);
static constexpr int k_max_profile_length = 30;

static bool
ParseDeadzoneDegrees(const wxString& text, double& value)
{
  const auto input = text.ToStdWstring();
  return HasDeadzoneDegreePrecision(std::wstring_view(input), wxNumberFormatter::GetDecimalSeparator()) &&
         text.ToDouble(&value) && IsValidDeadzoneDegrees(value);
}

static bool
IsUnchangedDeadzoneDegrees(const wxString& text, double previous)
{
  // Older profiles may hold a negative threshold, which is applied and shown as its magnitude.
  const double magnitude = std::abs(previous);
  return IsValidDeadzoneDegrees(magnitude) && text == wxString::Format("%g", magnitude);
}

static bool
ParseDeadzonePixels(const wxString& text, int& value)
{
  return text.ToInt(&value) && IsValidDeadzonePixels(value);
}

// static constexpr std::string_view k_version_no = "1.1.2";
static constexpr std::string_view k_version_no =
  STR(TIRMOUSE_VER_MAJOR) "." STR(TIRMOUSE_VER_MINOR) "." STR(TIRMOUSE_VER_PATCH);
static constexpr std::string_view k_build_date = __DATE__;
static const std::string k_about_message =
  fmt::format("Version No:  {}\n"
              "Build Date:  {}\n\n"
              "This is a mouse control application using head tracking.\n\n"
              "Author: George Kuegler\n"
              "E-mail: georgekuegler@gmail.com",
              k_version_no,
              k_build_date);

// colors used for testing
const wxColor yellow(255, 255, 0);
const wxColor blue(255, 181, 102);
const wxColor pink(198, 102, 255);
const wxColor green(142, 255, 102);
const wxColor orange(102, 201, 255);

namespace {
// Shows a display's number in the middle of that display, then closes itself.
class DisplayNumberOverlay : public wxFrame
{
public:
  DisplayNumberOverlay(wxWindow* parent, int number, const wxPoint& center)
    : wxFrame(parent,
              wxID_ANY,
              "",
              wxDefaultPosition,
              wxDefaultSize,
              wxBORDER_NONE | wxSTAY_ON_TOP | wxFRAME_NO_TASKBAR)
    , timer_(this)
  {
    // Move onto the target display first so that its DPI is used for sizing.
    Move(center, wxSIZE_ALLOW_MINUS_ONE);
    const int side = FromDIP(200);
    SetSize(center.x - side / 2, center.y - side / 2, side, side, wxSIZE_ALLOW_MINUS_ONE);
    SetBackgroundColour(wxColour(0, 60, 180));

    const auto label = wxString::Format("%d", number);
    Bind(wxEVT_PAINT, [this, label, side](wxPaintEvent&) {
      wxPaintDC dc(this);
      dc.SetFont(wxFont(wxFontInfo(wxSize(0, side * 3 / 4)).Bold()));
      dc.SetTextForeground(*wxWHITE);
      dc.DrawLabel(label, GetClientRect(), wxALIGN_CENTER);
    });
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { Destroy(); });

    ShowWithoutActivating();
    timer_.StartOnce(2000);
  }

private:
  wxTimer timer_;
};
} // namespace

MainWindow::MainWindow(wxPoint origin, wxSize dimensions, Settings& s)
  : settings_(s)
  , wxFrame(nullptr, wxID_ANY, "Track IR Mouse", origin, dimensions)
{
  SetupMenubar();

  //////////////////////////////////////////////////////////////////////
  //                               Panel                              //
  //////////////////////////////////////////////////////////////////////

  // clang-format off
  
  // Panels 
  auto main = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
  auto p_pnl_profile_selector = new wxPanel(main, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE);
  auto p_pnl_profile = new wxScrolledWindow(main, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE | wxVSCROLL | wxTAB_TRAVERSAL);
  //p_pnl_profile->SetBackgroundColour(orange);
  

  // Logging Window
  label_text_rich_ = new wxStaticText(main, wxID_ANY, "Log Output:");
  p_text_rich_ = new LogOutputControl(main, wxID_ANY, "", wxDefaultPosition, wxSize(300, 10), wxTE_RICH | wxTE_MULTILINE);
  p_text_rich_->SetFont(wxFont(12, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));

  // Track Controls
  auto btn_start_mouse = new wxButton(main, wxID_ANY, "Start/Restart Mouse", wxDefaultPosition, k_default_button_size_2);
  auto btn_stop_mouse = new wxButton(main, wxID_ANY, "Stop Mouse", wxDefaultPosition, k_default_button_size_2);

  // Display Graphic
  auto btn_identify = new wxButton(main, wxID_ANY, "Identify Displays", wxDefaultPosition, k_default_button_size_2);
  auto btn_toggle_graphic = new wxButton(main, wxID_ANY, "Hide Display Graphic", wxDefaultPosition, k_default_button_size_2);
  p_display_graphic_ = new PanelDisplayGraphic(main, s);

  // Profiles Controls
  auto *txtProfiles = new wxStaticText(p_pnl_profile_selector, wxID_ANY, " Active Profile: ");
  p_combo_profiles_ = new wxChoice(p_pnl_profile_selector, wxID_ANY, wxDefaultPosition, wxSize(100, 25), 0, 0, wxCB_SORT, wxDefaultValidator, "");

  // Profiles Box
  wxFloatingPointValidator<double> val_deadzone_thresh(2, &m_validator_deadzone_thresh);
  val_deadzone_thresh.SetRange(0.0, 180.0);

  wxIntegerValidator<int> val_deadzone_thresh_px(&m_validator_deadzone_thresh_px);
  val_deadzone_thresh_px.SetRange(0, kMaxDeadzonePixels);

  p_titles_map = std::make_unique<NpTitlesMap>(GetTitleIdsFromFile());
	
  p_text_name_ = new wxTextCtrl(p_pnl_profile, wxID_ANY, "Lorem Ipsum", wxDefaultPosition, wxSize(250, 20), wxTE_LEFT);
  p_text_name_->SetMaxLength(k_max_profile_length);
  p_text_profile_game_title_ = new wxTextCtrl(p_pnl_profile, wxID_ANY, "lorem", wxDefaultPosition, wxSize(200, 20), wxTE_READONLY | wxTE_LEFT);
  const int text_64_chars = p_text_name_->GetCharWidth() * 64;
  p_text_name_->SetMinSize(wxSize(text_64_chars, 20));
  p_text_profile_game_title_->SetMinSize(wxSize(text_64_chars, 20));
  p_text_profile_id_ = new wxTextCtrl(p_pnl_profile, wxID_ANY, "2201576", wxDefaultPosition, wxSize(60, 20), wxTE_LEFT, alphanumeric_validator, "");
  auto btn_pick_title = new wxButton(p_pnl_profile, wxID_ANY, "Pick Title", wxDefaultPosition, k_default_button_size, 0, wxDefaultValidator, "");
  
  const wxString deadzone_modes[] = { "None", "Degrees", "Pixels" };
  p_deadzone_mode_ = new wxRadioBox(p_pnl_profile, wxID_ANY, "Deadzone", wxDefaultPosition, wxDefaultSize, 3, deadzone_modes, 1, wxRA_SPECIFY_COLS);
  p_deadzone_thresh = new wxTextCtrl(p_pnl_profile, wxID_ANY, "0", wxDefaultPosition, wxSize(80, 20), wxTE_LEFT, val_deadzone_thresh);
  p_deadzone_thresh->SetToolTip("Degrees from 0 to 180, up to 2 decimal places.");
  p_deadzone_spin_ = new wxSpinButton(p_pnl_profile, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_VERTICAL);
  p_deadzone_spin_->SetRange(-1, 1);
  p_deadzone_spin_->SetValue(0);
  p_deadzone_thresh_px = new wxTextCtrl(p_pnl_profile, wxID_ANY, "0", wxDefaultPosition, wxSize(80, 20), wxTE_LEFT, val_deadzone_thresh_px);
  p_deadzone_thresh_px->SetToolTip("Minimum cursor movement from 0 to 16384 pixels.");
  p_deadzone_spin_px_ = new wxSpinButton(p_pnl_profile, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_VERTICAL);
  p_deadzone_spin_px_->SetRange(-1, 1);
  p_deadzone_spin_px_->SetValue(0);
  p_check_use_default_padding_ = new wxCheckBox(p_pnl_profile, wxID_ANY, "Use Default Padding", wxDefaultPosition, wxDefaultSize, wxCHK_2STATE, wxDefaultValidator, "");

  auto btn_move_edit = new wxButton(p_pnl_profile, wxID_ANY, "Edit", wxDefaultPosition, wxSize(50, 30), 0, wxDefaultValidator, "");
  auto btn_move_up = new wxButton(p_pnl_profile, wxID_ANY, "Up", wxDefaultPosition, wxSize(50, 30), 0, wxDefaultValidator, "");
  auto btn_move_down = new wxButton(p_pnl_profile, wxID_ANY, "Down", wxDefaultPosition, wxSize(50, 30), 0, wxDefaultValidator, "");
  auto btn_add_display = new wxButton(p_pnl_profile, wxID_ANY, "+", wxDefaultPosition, wxSize(50, 30), 0, wxDefaultValidator, "");
  auto btn_remove_display = new wxButton(p_pnl_profile, wxID_ANY, "-", wxDefaultPosition, wxSize(50, 30), 0, wxDefaultValidator, "");

  constexpr int kColumnWidth = 70;
  const wxString column_labels[] = { "Left", "Right", "Top", "Bottom", "Left", "Right", "Top", "Bottom" };
  p_view_mapping_data_ = new wxGrid(p_pnl_profile, wxID_ANY);
  p_view_mapping_data_->CreateGrid(0, static_cast<int>(std::size(column_labels)), wxGrid::wxGridSelectRows);
  // The table owns the provider.
  p_view_mapping_data_->GetTable()->SetAttrProvider(new GroupedHeaderAttrProvider({ "Rotation", "Padding" }, 4));
  // Resizing a column moves its group title, including the part over columns to the left.
  p_view_mapping_data_->Bind(wxEVT_GRID_COL_SIZE, [this](wxGridSizeEvent& event) {
    p_view_mapping_data_->GetGridColLabelWindow()->Refresh();
    FitDisplayGrid();
    event.Skip();
  });
  for (int column = 0; column < static_cast<int>(std::size(column_labels)); ++column) {
    p_view_mapping_data_->SetColLabelValue(column, column_labels[column]);
    p_view_mapping_data_->SetColSize(column, kColumnWidth);
  }
  p_view_mapping_data_->SetColLabelSize(2 * p_view_mapping_data_->GetCharHeight() + 10);
  p_view_mapping_data_->SetRowLabelSize(kColumnWidth);
  p_view_mapping_data_->SetCornerLabelValue("Display #");
  p_view_mapping_data_->SetDefaultCellAlignment(wxALIGN_RIGHT, wxALIGN_CENTRE);
  p_view_mapping_data_->DisableDragRowSize();

  auto txtPanelTitle = new wxStaticText(p_pnl_profile, wxID_ANY, "Profile Details");
  txtPanelTitle->SetFont(txtPanelTitle->GetFont().Underlined());
  auto txtProfileName = new wxStaticText(p_pnl_profile, wxID_ANY, "Name:");
  auto txtProfileId = new wxStaticText(p_pnl_profile, wxID_ANY, "Game ID:");
  auto txtGameTitle = new wxStaticText(p_pnl_profile, wxID_ANY, "Game Title:");
  auto txtHeaders = new wxStaticText(p_pnl_profile, wxID_ANY,
                                     "Display Mapping (rotation in degrees, padding in pixels)");

  auto zrDisplayControls = new wxBoxSizer(wxVERTICAL);
  zrDisplayControls->Add(btn_move_edit, 0, wxBOTTOM, 4);
  zrDisplayControls->Add(btn_move_up, 0, wxBOTTOM, 4);
  zrDisplayControls->Add(btn_move_down, 0, wxBOTTOM, 4);
  zrDisplayControls->Add(btn_add_display, 0, wxBOTTOM, 4);
  zrDisplayControls->Add(btn_remove_display);

  auto zrMapping = new wxBoxSizer(wxHORIZONTAL);
  zrMapping->Add(p_view_mapping_data_, 0, wxRIGHT, 8);
  zrMapping->Add(zrDisplayControls);

  auto zrTitleInfo = new wxFlexGridSizer(3, 5, 8);
  zrTitleInfo->Add(txtGameTitle);
  zrTitleInfo->Add(txtProfileId);
  zrTitleInfo->AddSpacer(1);
  zrTitleInfo->Add(p_text_profile_game_title_, 0, wxALIGN_CENTER_VERTICAL);
  zrTitleInfo->Add(p_text_profile_id_, 0, wxALIGN_CENTER_VERTICAL);
  zrTitleInfo->Add(btn_pick_title, 0, wxALIGN_CENTER_VERTICAL);

  auto zrInfo = new wxBoxSizer(wxVERTICAL);
  zrInfo->Add(txtProfileName);
  zrInfo->Add(p_text_name_, 0, wxTOP, 5);
  zrInfo->Add(zrTitleInfo, 0, wxTOP | wxEXPAND, 8);

  auto *zrProfileCmds = new wxBoxSizer(wxHORIZONTAL);
  zrProfileCmds->Add(txtProfiles, 0, wxALIGN_CENTER_VERTICAL, 0);
  zrProfileCmds->Add(p_combo_profiles_, 1, wxEXPAND | wxTOP | wxRIGHT, 1);
  auto *zrProfileSelectorBorder = new wxBoxSizer(wxVERTICAL);
  zrProfileSelectorBorder->Add(zrProfileCmds, 1, wxALL | wxEXPAND, 8);
  p_pnl_profile_selector->SetSizer(zrProfileSelectorBorder);

  // Columns: label, entry, spinner.
  auto *zrDeadzoneValues = new wxFlexGridSizer(3, 5, 0);
  zrDeadzoneValues->Add(new wxStaticText(p_pnl_profile, wxID_ANY, "Degrees:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  zrDeadzoneValues->Add(p_deadzone_thresh, 0, wxALIGN_CENTER_VERTICAL);
  zrDeadzoneValues->Add(p_deadzone_spin_, 0, wxALIGN_CENTER_VERTICAL);
  zrDeadzoneValues->Add(new wxStaticText(p_pnl_profile, wxID_ANY, "Pixels:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  zrDeadzoneValues->Add(p_deadzone_thresh_px, 0, wxALIGN_CENTER_VERTICAL);
  zrDeadzoneValues->Add(p_deadzone_spin_px_, 0, wxALIGN_CENTER_VERTICAL);

  auto *zrDeadzone = new wxBoxSizer(wxHORIZONTAL);
  zrDeadzone->Add(p_deadzone_mode_, 0, wxRIGHT, 15);
  zrDeadzone->Add(zrDeadzoneValues, 0, wxALIGN_CENTER_VERTICAL);

  auto *zrProfileOptions = new wxBoxSizer(wxVERTICAL);
  zrProfileOptions->Add(zrDeadzone);
  zrProfileOptions->Add(p_check_use_default_padding_, 0, wxTOP, 8);

  auto zrProfilePnl = new wxBoxSizer(wxVERTICAL);
  zrProfilePnl->Add(txtPanelTitle, 0, wxBOTTOM, 5);
  zrProfilePnl->Add(zrInfo, 0, wxEXPAND | wxBOTTOM, 10);
  zrProfilePnl->Add(zrProfileOptions, 0, wxBOTTOM, 10);
  zrProfilePnl->Add(txtHeaders, 0, wxBOTTOM, 5);
  zrProfilePnl->Add(zrMapping);

  auto zrProfileBorder = new wxBoxSizer(wxVERTICAL);
  zrProfileBorder->Add(zrProfilePnl, 1, wxALL | wxEXPAND, 8);
  p_pnl_profile->SetSizer(zrProfileBorder);
  p_pnl_profile->SetScrollRate(0, 10);
  FitDisplayGrid();

  // Main Panel Layout
  auto *zrTrackCmds = new wxBoxSizer(wxHORIZONTAL);
  zrTrackCmds->Add(btn_start_mouse, 0, wxALL, 0);
  zrTrackCmds->Add(btn_stop_mouse, 0, wxALL, 0);
  zrTrackCmds->AddStretchSpacer();
  zrTrackCmds->Add(btn_identify, 0, wxALL, 0);
  zrTrackCmds->Add(btn_toggle_graphic, 0, wxALL, 0);

  auto *zrLogWindow = new wxBoxSizer(wxVERTICAL);
  zrLogWindow->Add(label_text_rich_, 0, wxBOTTOM, 5);
  zrLogWindow->Add(p_text_rich_, 1, wxEXPAND, 0);

  auto *zrApp = new wxBoxSizer(wxVERTICAL);
  zrApp->Add(zrTrackCmds, 0, wxEXPAND | wxBOTTOM, 8);
  zrApp->Add(p_display_graphic_, 1, wxALL | wxEXPAND, 20);
  zrApp->Add(p_pnl_profile_selector, 0, wxEXPAND | wxBOTTOM, 8);
  zrApp->Add(p_pnl_profile, 3, wxEXPAND);

  auto *top = new wxBoxSizer(wxHORIZONTAL);
  top->Add(zrApp, 0, wxALL | wxEXPAND, BORDER_SPACING_LG );
  top->Add(zrLogWindow, 1, wxRIGHT|wxTOP|wxBOTTOM | wxEXPAND, BORDER_SPACING_LG );

  main->SetSizer(top);
  main->Fit();

  // Bind Keyboard Shortcuts
  wxAcceleratorEntry k1(wxACCEL_CTRL, WXK_CONTROL_S, wxID_SAVE);
  SetAcceleratorTable(wxAcceleratorTable(1, &k1));

  // Set Control Tooltips
  btn_start_mouse->SetToolTip(wxT("Start controlling mouse with head tracking."));
  btn_stop_mouse->SetToolTip(wxT("Stop control of the mouse."));

  // Bind Main Controls
  btn_start_mouse->Bind(wxEVT_BUTTON, &MainWindow::OnStart, this);
  btn_stop_mouse->Bind(wxEVT_BUTTON, &MainWindow::OnStop, this);
  btn_identify->SetToolTip("Briefly show each display's number on that display.");
  btn_identify->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    // Same ordering as the display graphic, so the numbers match.
    const auto monitors = WinMonitorInfo();
    int number = 0;
    for (const auto& r : monitors.rectangles) {
      new DisplayNumberOverlay(this, number++, wxPoint((r.left + r.right) / 2, (r.top + r.bottom) / 2));
    }
  });
  btn_toggle_graphic->Bind(wxEVT_BUTTON, [this, main, btn_toggle_graphic](wxCommandEvent&) {
    const bool show = !p_display_graphic_->IsShown();
    p_display_graphic_->Show(show);
    btn_toggle_graphic->SetLabel(show ? "Hide Display Graphic" : "Show Display Graphic");
    main->Layout();
  });
  
  p_combo_profiles_->Bind(wxEVT_CHOICE, &MainWindow::OnActiveProfile, this);

  // Bind Profile Info Controls
  p_text_name_->Bind(wxEVT_TEXT, &MainWindow::OnName, this);
  p_text_profile_id_->Bind(wxEVT_TEXT, &MainWindow::OnProfileID, this);
  btn_pick_title->Bind(wxEVT_BUTTON, &MainWindow::OnPickTitle, this);
  p_deadzone_mode_->Bind(wxEVT_RADIOBOX, &MainWindow::OnDeadzoneMode, this);
  p_deadzone_thresh->Bind(wxEVT_TEXT, &MainWindow::OnDeadzoneThreshold, this);
  p_deadzone_thresh_px->Bind(wxEVT_TEXT, &MainWindow::OnDeadzoneThresholdPx, this);
  p_deadzone_spin_->Bind(wxEVT_SPIN_UP, &MainWindow::OnDeadzoneSpin, this);
  p_deadzone_spin_->Bind(wxEVT_SPIN_DOWN, &MainWindow::OnDeadzoneSpin, this);
  p_deadzone_spin_px_->Bind(wxEVT_SPIN_UP, &MainWindow::OnDeadzoneSpin, this);
  p_deadzone_spin_px_->Bind(wxEVT_SPIN_DOWN, &MainWindow::OnDeadzoneSpin, this);
  p_deadzone_thresh->Bind(wxEVT_KILL_FOCUS, &MainWindow::OnDeadzoneFocusLost, this);
  p_deadzone_thresh_px->Bind(wxEVT_KILL_FOCUS, &MainWindow::OnDeadzoneFocusLost, this);
  p_check_use_default_padding_->Bind(wxEVT_CHECKBOX, &MainWindow::OnUseDefaultPadding, this);
  p_view_mapping_data_->Bind(wxEVT_GRID_CELL_CHANGED, &MainWindow::OnMappingData, this);
  // Highlight the whole row of the active cell, after the grid's own selection handling.
  const auto select_row = [this](wxGridEvent& event) {
    const int row = event.GetRow();
    CallAfter([this, row] {
      // The grid also moves its cursor while being filled, so only react to the user.
      if (p_view_mapping_data_->GetGridWindow()->HasFocus() && row >= 0 &&
          row < p_view_mapping_data_->GetNumberRows()) {
        p_view_mapping_data_->SelectRow(row);
      }
    });
    event.Skip();
  };
  p_view_mapping_data_->Bind(wxEVT_GRID_SELECT_CELL, select_row);
  p_view_mapping_data_->Bind(wxEVT_GRID_CELL_LEFT_CLICK, select_row);
  btn_move_edit->Bind(wxEVT_BUTTON, &MainWindow::OnDisplayEdit, this);
  btn_move_up->Bind(wxEVT_BUTTON, &MainWindow::OnMoveUp, this);
  btn_move_down->Bind(wxEVT_BUTTON, &MainWindow::OnMoveDown, this);
  btn_add_display->Bind(wxEVT_BUTTON, &MainWindow::OnAddDisplay, this);
  btn_remove_display->Bind(wxEVT_BUTTON, &MainWindow::OnRemoveDisplay, this);
  // clang-format on
}

MainWindow::~MainWindow() {}

void
MainWindow::SetupMenubar()
{
  wxMenu* menuFile = new wxMenu;
  // TODO: implement open file? this will require use of the registry
  // menuFile->Append(wxID_OPEN, "&Open\tCtrl-O",
  // "Open a new settings file from disk.");
  menuFile->Append(wxID_PREFERENCES, "&Edit Settings", "Edit app settings.");
  menuFile->Append(wxID_SAVE, "&Save Settings\tCtrl-S", "Save the configuration file");
  // menuFile->Append(myID_MENU_RELOAD_SETTINGS, "&Reload Settings", "Reload the settings file.");
  menuFile->AppendSeparator();
  menuFile->Append(wxID_EXIT);

  wxMenu* menuProfile = new wxMenu;
  menuProfile->Append(myID_MENU_ADD_PROFILE, "&Add Profile", "Add a new profile.");
  menuProfile->Append(myID_MENU_DUPLICATE_PROFILE, "&Duplicate Profile", "Duplicate the active profile.");
  menuProfile->Append(myID_MENU_REMOVE_PROFILE, "&Remove Profile", "Remove one or more profiles.");

  wxMenu* menuHelp = new wxMenu;
  // TODO: implement a help file
  // menuHelp->Append(wxID_HELP);
  menuHelp->Append(
    myID_MENU_VIEW_LOGFILE, "View Log", "Open the logfile with the default text editor.");
  menuHelp->Append(wxID_ABOUT);

  wxMenuBar* menuBar = new wxMenuBar;
  menuBar->Append(menuFile, "&File");
  menuBar->Append(menuProfile, "&Profile");
  menuBar->Append(menuHelp, "&Help");

  // Bind Menu Events
  Bind(wxEVT_COMMAND_MENU_SELECTED, &MainWindow::OnAbout, this, wxID_ABOUT);
  Bind(wxEVT_COMMAND_MENU_SELECTED, &MainWindow::OnExit, this, wxID_EXIT);
  // Bind(wxEVT_COMMAND_MENU_SELECTED, &MainWindow::OnOpen, this, wxID_OPEN);
  Bind(wxEVT_COMMAND_MENU_SELECTED, &MainWindow::OnSave, this, wxID_SAVE);
  // Bind(wxEVT_COMMAND_MENU_SELECTED, &MainWindow::OnReload, this, myID_MENU_RELOAD_SETTINGS);
  Bind(wxEVT_COMMAND_MENU_SELECTED, &MainWindow::OnSettings, this, wxID_PREFERENCES);
  Bind(wxEVT_COMMAND_MENU_SELECTED, &MainWindow::OnLogFile, this, myID_MENU_VIEW_LOGFILE);
  Bind(wxEVT_COMMAND_MENU_SELECTED, &MainWindow::OnAddProfile, this, myID_MENU_ADD_PROFILE);
  Bind(wxEVT_COMMAND_MENU_SELECTED, &MainWindow::OnDuplicateProfile, this, myID_MENU_DUPLICATE_PROFILE);
  Bind(wxEVT_COMMAND_MENU_SELECTED, &MainWindow::OnRemoveProfile, this, myID_MENU_REMOVE_PROFILE);

  SetMenuBar(menuBar);
  // CreateStatusBar(); // not currently using status bar
  // SetStatusText("Lorem Ipsum Status Bar Message");
}

void
MainWindow::UpdateGuiFromSettings()
{
  // Populate GUI With Settings
  PopulateComboBoxWithProfiles();
  UpdateProfilePanelFromSettings();
}

void
MainWindow::OnExit(wxCommandEvent& event)
{
  Close(true);
}

void
MainWindow::OnAbout(wxCommandEvent& event)
{
  wxMessageBox(k_about_message, "About TrackIRMouse", wxOK | wxICON_NONE);
}

void
MainWindow::OnSave(wxCommandEvent& event)
{
  p_view_mapping_data_->DisableCellEditControl();
  if (!ValidateDeadzoneInput()) {
    return;
  }
  try {
    settings_.SaveToFile();
  } catch (std::exception& ex) {
    spdlog::error("Couldn't save settings to file.\n\n{}", ex.what());
  }
}

void
MainWindow::OnReload(wxCommandEvent& event)
{
  // TODO: implement by making frame or app own a ref to settings.
  // if (!LoadSettingsFile()) {
  //   this->Close();
  // }
  // UpdateGuiFromSettings();
}

void
MainWindow::OnSettings(wxCommandEvent& event)
{

  DialogSettings dlg(this, settings_);

  // Keep the dialog open when the requested hotkey cannot be registered.
  int results;
  while (true) {
    results = dlg.ShowModal();
    if (results != wxID_OK && results != wxID_APPLY) {
      break;
    }
    if (UpdateAlternateHotkey(dlg.HotkeyEnabled(), dlg.HotkeyName())) {
      break;
    }
    wxMessageBox("The selected hotkey is invalid or unavailable. Choose another hotkey.",
                 "Hotkey unavailable", wxOK | wxICON_ERROR, this);
  }

  // Accept the changes.
  if (wxID_OK == results || wxID_APPLY == results) {
    dlg.ApplySettings(settings_);

    if (settings_.pipe_server_enabled) {
      StartPipeServer();
    } else {
      StopPipeServer();
    }
  }

  // Additionally save our new settings to disk.
  if (wxID_APPLY == results) {
    if (wxID_APPLY == results) {
      wxCommandEvent event;
      OnSave(event);
    }
  }

  // The user pressed the cancel button.
  if (wxID_CANCEL == results) {
    spdlog::debug("settings rejected");
  }
}

void
MainWindow::OnLogFile(wxCommandEvent& event)
{
  auto path = utility::GetAbsolutePathRelativeToExeFolder(LOG_FILE_NAME);

  try {
    // Open the help file with default editor.
    // Windows will prompt the user for a suitable program if not found.
    ExecuteShellCommand(GetHandle(), "open", path);
  } catch (std::runtime_error& ex) {
    spdlog::error("Couldn't open '{}':{}\n", path, ex.what());
  }
}

void
MainWindow::OnScrollAlternateHotkey(wxKeyEvent& event)
{
  if (!hotkey_alternate_mode_ || event.GetId() != hotkey_alternate_mode_->hk_id) {
    return;
  }
  SPDLOG_TRACE("hot key event");
  wxCriticalSectionLocker enter(cs_track_thread);
  if (track_thread) {
    track_thread->handler_->toggle_alternate_mode();
  }
}

void
MainWindow::StartScrollAlternateHooksAndHotkeys()
{
  Bind(wxEVT_HOTKEY, &MainWindow::OnScrollAlternateHotkey, this, HOTKEY_ID_SCROLL_ALTERNATE);
  Bind(wxEVT_HOTKEY, &MainWindow::OnScrollAlternateHotkey, this, HOTKEY_ID_SCROLL_ALTERNATE_SECOND);
  hook_window_changed_ = std::make_unique<HookWindowChanged>();
  if (!UpdateAlternateHotkey(settings_.hotkey_enabled, settings_.hotkey_name)) {
    spdlog::error("Cannot register alternate mouse mode hotkey '{}'. Choose another in Settings.",
                  settings_.hotkey_name);
  }
}

bool
MainWindow::UpdateAlternateHotkey(bool enabled, const std::string& name)
{
  if (!enabled) {
    hotkey_alternate_mode_.reset();
    registered_hotkey_name_.clear();
    return true;
  }
  const auto spec = ParseHotkey(name);
  if (!spec) {
    return false;
  }
  if (hotkey_alternate_mode_ && registered_hotkey_name_ == name) {
    return true;
  }

  // Register with the other ID first so a conflict leaves the old shortcut active.
  const int id = hotkey_alternate_mode_ && hotkey_alternate_mode_->hk_id == HOTKEY_ID_SCROLL_ALTERNATE
                   ? HOTKEY_ID_SCROLL_ALTERNATE_SECOND
                   : HOTKEY_ID_SCROLL_ALTERNATE;
  auto replacement = std::make_unique<GlobalHotkey>(GetHandle(), id, spec->modifiers, spec->key);
  if (!replacement->IsRegistered()) {
    return false;
  }
  hotkey_alternate_mode_ = std::move(replacement);
  registered_hotkey_name_ = name;
  return true;
}

void
MainWindow::StartPipeServer()
{
  wxCriticalSectionLocker enter(cs_pipe_thread);

  // Check to see if the pipe server is currently running.
  if (pipe_server_thread) {
    return;
  }

  auto name = settings_.pipe_server_name;
  pipe_server_thread = new ThreadPipeServer(this, name);
  if (pipe_server_thread->Run() != wxTHREAD_NO_ERROR) {
    spdlog::error("Can't run pipe server thread.");
    delete pipe_server_thread;
    pipe_server_thread = NULL;
  }
}

void
MainWindow::StopPipeServer()
{
  GracefullyDeleteThreadAndWait<ThreadPipeServer>(pipe_server_thread, cs_pipe_thread);
}

void
MainWindow::PopulateComboBoxWithProfiles()
{
  spdlog::trace("repopulating profiles combobox");
  p_combo_profiles_->Clear();
  for (auto& item : settings_.GetProfileNames()) {
    p_combo_profiles_->Append(item);
  }

  int index = p_combo_profiles_->FindString(settings_.GetActiveProfileRef().name);
  if (wxNOT_FOUND != index) {
    p_combo_profiles_->SetSelection(index);
    UpdateProfilePanelFromSettings();
  } else {
    wxFAIL_MSG("Unable to find profile in drop-down.");
  }
}

void
MainWindow::OnStart(wxCommandEvent& event)
{
  if (!ValidateDeadzoneInput()) {
    return;
  }
  // Note:
  // Threads run in detached mode by default.
  // After the call to wxThread::Run(), the thread pointer is "unsafe".
  // At any moment the thread may cease to exist (because it completes its work)
  // and cause NULL exceptions upon access.
  // To avoid dangling pointers, ~MyThread() will enter the critical section and
  // set track_thread to nullptr.

  GracefullyDeleteThreadAndWait<ThreadHeadTracking>(track_thread, cs_track_thread);

  try {
    // Make a copy of settings and state.
    auto s = Settings(settings_);

    // Resolve shared padding on the runtime copy, leaving profile overrides untouched.
    s.ResolveActiveProfilePadding();

    if (!s.GetActiveProfileRef().ValidateParameters()) {
      return;
    }

    if (track_thread) {
      throw std::logic_error("track thread should not exist");
    }

    track_thread = new ThreadHeadTracking(&track_thread, &cs_track_thread, this->GetHandle(), s);
  } catch (const std::runtime_error& e) {
    spdlog::error(e.what());
    return;
  }

  if (track_thread->Run() == wxTHREAD_NO_ERROR) { // returns immediately
    spdlog::info("Started Mouse.");
    // this->SetStatusText("Running");
  } else {
    spdlog::error("Can't run the tracking thread!");
    delete track_thread;
    // Don't set 'track_thread = nullptr'.
    // The thread's destructor is responsible for setting
    // it's pointer do 'nullptr'.
    return;
  }
}

void
MainWindow::OnStop(wxCommandEvent& event)
{

  GracefullyDeleteThreadAndWait<ThreadHeadTracking>(track_thread, cs_track_thread);
  return;
}

void
MainWindow::OnActiveProfile(wxCommandEvent& event)
{
  const int index = p_combo_profiles_->GetSelection();
  // TODO: make all strings utf-8 and globalization?
  // make a validator that only allows ASCII characters
  const auto name = p_combo_profiles_->GetString(index).ToStdString();
  settings_.SetActiveProfile(name);
  UpdateProfilePanelFromSettings();
}

void
MainWindow::OnAddProfile(wxCommandEvent& event)
{
  p_view_mapping_data_->DisableCellEditControl();
  wxTextEntryDialog dlg(this, "Add Profile", "Specify a Name for the New Profile");
  // dlg.SetTextValidator(wxFILTER_ALPHANUMERIC);
  dlg.SetMaxLength(k_max_profile_length);
  if (dlg.ShowModal() == wxID_OK) {
    wxString value = dlg.GetValue();
    settings_.AddProfile(std::string(value.ToStdString()));
    UpdateGuiFromSettings();
  } else {
    spdlog::debug("Add profile action canceled.");
  }
}

void
MainWindow::OnRemoveProfile(wxCommandEvent& event)
{
  p_view_mapping_data_->DisableCellEditControl();
  wxArrayString choices;
  for (auto& name : settings_.GetProfileNames()) {
    choices.Add(name);
  }

  const wxString msg = "Delete a Profile";
  const wxString msg2 = "Press OK";
  wxMultiChoiceDialog dlg(this, msg, msg2, choices, wxOK | wxCANCEL, wxDefaultPosition);

  if (wxID_OK == dlg.ShowModal()) {
    auto selections = dlg.GetSelections();
    for (auto& index : selections) {
      settings_.RemoveProfile(choices[index].ToStdString());
    }

    UpdateGuiFromSettings();
  }
}

void
MainWindow::OnDuplicateProfile(wxCommandEvent& event)
{
  p_view_mapping_data_->DisableCellEditControl();
  settings_.DuplicateActiveProfile();
  UpdateGuiFromSettings();
}

void
MainWindow::UpdateProfilePanelFromSettings()
{
  const auto& profile = settings_.GetActiveProfileRef();

  // SetValue causes an event to be sent for text control.
  // SetValue does not cause an event to be sent for checkboxes.
  // Use ChangeEvent instead.
  // We don't want to register event when we're just loading values.
  p_text_name_->ChangeValue(profile.name);
  const auto deadzone_mode = profile.GetDeadzoneMode();
  p_deadzone_mode_->SetSelection(static_cast<int>(deadzone_mode));
  p_deadzone_thresh->ChangeValue(wxString::Format("%g", std::abs(profile.deadzone_threshold)));
  p_deadzone_thresh_px->ChangeValue(wxString::Format("%d", profile.deadzone_threshold_px));
  p_deadzone_thresh->Enable(deadzone_mode == DeadzoneMode::Degrees);
  p_deadzone_spin_->Enable(deadzone_mode == DeadzoneMode::Degrees);
  p_deadzone_thresh_px->Enable(deadzone_mode == DeadzoneMode::Pixels);
  p_deadzone_spin_px_->Enable(deadzone_mode == DeadzoneMode::Pixels);
  p_check_use_default_padding_->SetValue(profile.use_default_padding);
  p_text_profile_id_->ChangeValue(wxString::Format("%d", profile.title_id));

  // get the game title from profile id
  auto* titles = p_titles_map.get();
  p_text_profile_game_title_->ChangeValue((*titles)[std::to_string(profile.title_id)]);

  const int row_count = static_cast<int>(profile.displays.size());
  const int old_row_count = p_view_mapping_data_->GetNumberRows();
  if (row_count > old_row_count) {
    p_view_mapping_data_->AppendRows(row_count - old_row_count);
  } else if (row_count < old_row_count) {
    p_view_mapping_data_->DeleteRows(row_count, old_row_count - row_count);
  }

  const auto padding_colour = profile.use_default_padding
                                ? wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT)
                                : p_view_mapping_data_->GetDefaultCellTextColour();

  for (int row = 0; row < row_count; row++) {
    auto display = profile.displays[row];
    p_view_mapping_data_->SetRowLabelValue(row, wxString::Format("%d", row));

    int column = 0;
    for (const auto& r : display.rotation.GetArray()) {
      p_view_mapping_data_->SetCellValue(row, column++, wxString::Format("%.2f", r));
    }
    for (const auto& p : display.padding.GetArray()) {
      p_view_mapping_data_->SetReadOnly(row, column, profile.use_default_padding);
      p_view_mapping_data_->SetCellTextColour(row, column, padding_colour);
      p_view_mapping_data_->SetCellValue(
        row, column++, profile.use_default_padding ? wxString("(default)") : wxString::Format("%d", p));
    }
  }
  p_view_mapping_data_->ForceRefresh();
  FitDisplayGrid();
}

void
MainWindow::FitDisplayGrid()
{
  // Clear the previous minimum so GetBestSize can shrink with the table.
  p_view_mapping_data_->SetMinSize(wxDefaultSize);
  p_view_mapping_data_->SetMinSize(p_view_mapping_data_->GetBestSize());

  // The profile panel shrinks (and scrolls) when space is short, but never grows taller than its content.
  auto* panel = p_view_mapping_data_->GetParent();
  const wxSize content = panel->GetSizer()->GetMinSize();
  const wxSize border = panel->GetWindowBorderSize();
  const int scrollbar_width = wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, panel);
  panel->SetMinSize(wxSize(std::max(800, content.x + border.x + scrollbar_width), 150));
  panel->SetMaxSize(wxSize(-1, content.y + border.y));
  panel->GetParent()->Layout();
  panel->FitInside();
}

int
MainWindow::GetSelectedDisplayRow() const
{
  const auto rows = p_view_mapping_data_->GetSelectedRows();
  return rows.empty() ? wxNOT_FOUND : rows[0];
}

void
MainWindow::OnName(wxCommandEvent& event)
{
  const auto text = p_text_name_->GetLineText(0).ToStdString();
  auto& profile = settings_.GetActiveProfileRef();
  profile.name = text;
  settings_.active_profile_name = text;
  UpdateGuiFromSettings();
}

void
MainWindow::OnProfileID(wxCommandEvent& event)
{
  // from txt entry inheritted
  const auto number = p_text_profile_id_->GetValue();
  long value;
  if (!number.ToLong(&value)) { // wxWidgets has odd conversions
    spdlog::error("Couldn't convert value to integer.");
    return;
  };
  auto& profile = settings_.GetActiveProfileRef();
  profile.title_id = static_cast<int>(value);
  UpdateProfilePanelFromSettings();
}

void
MainWindow::OnPickTitle(wxCommandEvent& event)
{
  // A defaut map should have been provided at load time
  // if the map failed to load from file.
  wxASSERT((*p_titles_map).empty() == false);

  auto titles = SortGameTitles(p_titles_map);

  auto& profile = settings_.GetActiveProfileRef();

  DialogProfileIdSelector dlg(this, profile.title_id, titles);

  if (dlg.ShowModal() == wxID_OK) {
    profile.title_id = dlg.GetSelectedProfileId();
    UpdateProfilePanelFromSettings();
  }
  return;
}

void
MainWindow::OnDeadzoneMode(wxCommandEvent& event)
{
  const auto mode = static_cast<DeadzoneMode>(p_deadzone_mode_->GetSelection());
  settings_.GetActiveProfileRef().SetDeadzoneMode(mode);
  p_deadzone_thresh->Enable(mode == DeadzoneMode::Degrees);
  p_deadzone_spin_->Enable(mode == DeadzoneMode::Degrees);
  p_deadzone_thresh_px->Enable(mode == DeadzoneMode::Pixels);
  p_deadzone_spin_px_->Enable(mode == DeadzoneMode::Pixels);
}

void
MainWindow::OnDeadzoneThreshold(wxCommandEvent& event)
{
  double value;
  if (ParseDeadzoneDegrees(p_deadzone_thresh->GetValue(), value)) {
    settings_.GetActiveProfileRef().deadzone_threshold = value;
  }
}

void
MainWindow::OnDeadzoneThresholdPx(wxCommandEvent& event)
{
  int value;
  if (ParseDeadzonePixels(p_deadzone_thresh_px->GetValue(), value)) {
    settings_.GetActiveProfileRef().deadzone_threshold_px = value;
  }
}

void
MainWindow::OnDeadzoneSpin(wxSpinEvent& event)
{
  event.Veto();
  const int direction = event.GetEventType() == wxEVT_SPIN_UP ? 1 : -1;
  auto& profile = settings_.GetActiveProfileRef();
  if (event.GetEventObject() == p_deadzone_spin_) {
    double value;
    if (!ParseDeadzoneDegrees(p_deadzone_thresh->GetValue(), value)) {
      value = std::abs(profile.deadzone_threshold);
    }
    if (!IsValidDeadzoneDegrees(value)) {
      spdlog::error("Deadzone degrees must be between 0 and 180 before using the spinner.");
      return;
    }
    p_deadzone_thresh->SetValue(wxString::Format("%.2f", StepDeadzoneDegrees(value, direction)));
  } else {
    int value;
    if (!ParseDeadzonePixels(p_deadzone_thresh_px->GetValue(), value)) {
      spdlog::error("Deadzone pixels must be an integer from 0 to 16384 before using the spinner.");
      return;
    }
    p_deadzone_thresh_px->SetValue(wxString::Format("%d", StepDeadzonePixels(value, direction)));
  }
}

void
MainWindow::OnDeadzoneFocusLost(wxFocusEvent& event)
{
  const auto& profile = settings_.GetActiveProfileRef();
  double degrees;
  int pixels;
  if (event.GetEventObject() == p_deadzone_thresh &&
      !ParseDeadzoneDegrees(p_deadzone_thresh->GetValue(), degrees) &&
      !IsUnchangedDeadzoneDegrees(p_deadzone_thresh->GetValue(), profile.deadzone_threshold)) {
    spdlog::error("Deadzone degrees must be between 0 and 180 with at most two decimal places; restoring the previous value.");
    p_deadzone_thresh->ChangeValue(wxString::Format("%g", std::abs(profile.deadzone_threshold)));
  } else if (event.GetEventObject() == p_deadzone_thresh_px &&
             !ParseDeadzonePixels(p_deadzone_thresh_px->GetValue(), pixels)) {
    spdlog::error("Deadzone pixels must be an integer from 0 to 16384; restoring the previous value.");
    p_deadzone_thresh_px->ChangeValue(wxString::Format("%d", profile.deadzone_threshold_px));
  }
  event.Skip();
}

bool
MainWindow::ValidateDeadzoneInput()
{
  const auto& profile = settings_.GetActiveProfileRef();
  const auto mode = profile.GetDeadzoneMode();
  double degrees;
  int pixels;
  if (mode == DeadzoneMode::Degrees &&
      !ParseDeadzoneDegrees(p_deadzone_thresh->GetValue(), degrees) &&
      !IsUnchangedDeadzoneDegrees(p_deadzone_thresh->GetValue(), profile.deadzone_threshold)) {
    wxMessageBox("Deadzone degrees must be between 0 and 180 with at most two decimal places.",
                 "Invalid deadzone", wxOK | wxICON_ERROR, this);
    p_deadzone_thresh->SetFocus();
    return false;
  }
  if (mode == DeadzoneMode::Pixels &&
      !ParseDeadzonePixels(p_deadzone_thresh_px->GetValue(), pixels)) {
    wxMessageBox("Deadzone pixels must be an integer from 0 to 16384.",
                 "Invalid deadzone", wxOK | wxICON_ERROR, this);
    p_deadzone_thresh_px->SetFocus();
    return false;
  }
  return true;
}

void
MainWindow::OnUseDefaultPadding(wxCommandEvent& event)
{
  auto& profile = settings_.GetActiveProfileRef();
  profile.use_default_padding = p_check_use_default_padding_->IsChecked();
  UpdateProfilePanelFromSettings();
}

void
MainWindow::OnMappingData(wxGridEvent& event)
{
  auto& profile = settings_.GetActiveProfileRef();

  const int row = event.GetRow();
  const int column = event.GetCol();
  if (row < 0 || row >= static_cast<int>(profile.displays.size())) {
    return;
  }
  const wxString value = p_view_mapping_data_->GetCellValue(row, column);

  // Vetoing restores the previous cell value.
  if (column < 4) {
    double number; // wxWidgets has odd string conversion procedures
    if (!value.ToDouble(&number)) {
      spdlog::error("Value could not be converted to a number.");
      event.Veto();
      return;
    }
    // TODO: use a wxValidator
    // this will prevent the value from sticking in the box on non valid
    // input make numbers only allowed too. validate input
    if (number > 180.0) {
      spdlog::error("Value can't be greater than 180. This is a limitation of the "
                    "TrackIR software.");
      event.Veto();
      return;
    }
    if (number < -180.0) {
      spdlog::error("Value can't be less than -180. This is a limitation of "
                    "the TrackIR "
                    "software.");
      event.Veto();
      return;
    }
    profile.displays[row].rotation[column] = number;
  } else {       // padding value selected
    long number; // wxWidgets has odd string conversion procedures
    if (!value.ToLong(&number)) {
      wxLogError("Value could not be converted to a number.");
      event.Veto();
      return;
    }
    if (number < 0) {
      spdlog::error("Padding value can't be negative.");
      event.Veto();
      return;
    }
    profile.displays[row].padding[column - 4] = static_cast<int>(number);
  }

  UpdateProfilePanelFromSettings();
  p_display_graphic_->Refresh();
  p_display_graphic_->Update();
}

void
MainWindow::OnAddDisplay(wxCommandEvent& event)
{
  auto& profile = settings_.GetActiveProfileRef();
  profile.displays.emplace_back();
  UpdateProfilePanelFromSettings();
  p_display_graphic_->Refresh();
  p_display_graphic_->Update();
}

void
MainWindow::OnRemoveDisplay(wxCommandEvent& event)
{
  auto& profile = settings_.GetActiveProfileRef();
  const auto index = GetSelectedDisplayRow();
  if (wxNOT_FOUND != index) {
    profile.displays.erase(profile.displays.begin() + index);
    p_view_mapping_data_->ClearSelection();
    UpdateProfilePanelFromSettings();
    p_display_graphic_->Refresh();
    p_display_graphic_->Update();
  } else {
    spdlog::warn("row not selected");
  }
}

void
MainWindow::OnMoveUp(wxCommandEvent& event)
{
  auto& profile = settings_.GetActiveProfileRef();
  const auto index = GetSelectedDisplayRow();
  if (wxNOT_FOUND == index) {
    spdlog::warn("row not selected");
  } else if (0 == index) {
    spdlog::warn("row is already at top");
    return; // selection is at the top. do nothing
  } else {
    std::swap(profile.displays[index], profile.displays[index - 1]);
    UpdateProfilePanelFromSettings();

    // Keep the moved display selected.
    p_view_mapping_data_->SetGridCursor(index - 1, 0);
    p_view_mapping_data_->SelectRow(index - 1);
    p_display_graphic_->Refresh();
    p_display_graphic_->Update();
  }
}

void
MainWindow::OnMoveDown(wxCommandEvent& event)
{
  auto& profile = settings_.GetActiveProfileRef();
  const auto index = GetSelectedDisplayRow();
  if (wxNOT_FOUND == index) {
    spdlog::warn("row not selected");
  } else if ((p_view_mapping_data_->GetNumberRows() - 1) == index) {
    spdlog::warn("row is already at bottom");
    return; // selection is at the bottom. do nothing
  } else {
    std::swap(profile.displays[index], profile.displays[index + 1]);
    UpdateProfilePanelFromSettings();

    // Keep the moved display selected.
    p_view_mapping_data_->SetGridCursor(index + 1, 0);
    p_view_mapping_data_->SelectRow(index + 1);
    p_display_graphic_->Refresh();
    p_display_graphic_->Update();
  }
}

void
MainWindow::OnDisplayEdit(wxCommandEvent& event)
{
  const auto index = GetSelectedDisplayRow();
  if (wxNOT_FOUND == index) {
    spdlog::warn("row not selected");
    return;
  }

  auto& display = settings_.GetActiveProfileRef().displays[index];

  DialogDisplayEdit dlg(this, display);

  if (dlg.ShowModal() == wxID_OK) {
    dlg.ApplyChanges(display);

    // Update the GUI.
    UpdateProfilePanelFromSettings();
    p_display_graphic_->Refresh();
    p_display_graphic_->Update();
  } else {
    spdlog::debug("settings rejected");
  }
}
