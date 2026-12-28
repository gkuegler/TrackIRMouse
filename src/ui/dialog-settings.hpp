/**
 * Main app frame window and GUI components.
 *
 * --License Boilerplate Placeholder--
 *
 */

#pragma once

#include <array>
#include <string>

#include <wx/statline.h>
#include <wx/spinctrl.h>
#include <wx/wx.h>

#include "hotkey.hpp"
#include "log.hpp"
#include "settings/settings.hpp"

#include "ui/dialog-utilities.hpp"
#include "ui/utilities.hpp"

class DialogSettings : public wxDialog
{
private:
  wxCheckBox* check_track_on_start;
  wxCheckBox* check_quit_on_loss;
  wxCheckBox* check_auto_retry;
  wxCheckBox* check_mouse_mode_hotkey;
  wxCheckBox* check_enable_pipe_server;
  wxChoice* choice_log_level;
  wxCheckBox* check_auto_find_dll;
  wxTextCtrl* text_dll_folder_location;
  wxChoice* choice_hotkey;
  wxCheckBox* check_hotkey_ctrl;
  wxCheckBox* check_hotkey_alt;
  wxCheckBox* check_hotkey_shift;
  wxCheckBox* check_hotkey_win;
  wxTextCtrl* text_server_name;
  wxSpinCtrl* padding_left;
  wxSpinCtrl* padding_right;
  wxSpinCtrl* padding_top;
  wxSpinCtrl* padding_bottom;

  wxString* text_server_name_validator_data;

public:
  DialogSettings(wxWindow* parent, const Settings& user_data);
  ~DialogSettings() {};
  bool HotkeyEnabled() const { return check_mouse_mode_hotkey->IsChecked(); }
  std::string HotkeyName() const;
  void ApplySettings(Settings& user_data);
};

DialogSettings::DialogSettings(wxWindow* parent, const Settings& user_data)
  : wxDialog(parent, wxID_ANY, "Track IR - Settings")
{
  auto buttons = new PanelEndModalDialogButtons(this, this);
  buttons->AddButton("Okay", wxID_OK);
  buttons->AddButton("Okay && Save", wxID_APPLY);
  buttons->AddButton("Cancel", wxID_CANCEL);

  auto label_start_up_settings = new wxStaticText(this, wxID_ANY, "Startup Behavior  ");
  auto label_basic_settings = new wxStaticText(this, wxID_ANY, "Basic Settings  ");
  auto label_advanced_settings = new wxStaticText(this, wxID_ANY, "Advanced Settings  ");
  auto label_default_padding =
    new wxStaticText(this, wxID_ANY, "Default Display Edge Padding (pixels)");
  auto label_pipeserver =
    new wxStaticText(this, wxID_ANY, "A change to this requires an application restart.");

  auto static_line =
    new wxStaticLine(this, wxID_ANY, wxDefaultPosition, wxSize(100, 2), wxLI_HORIZONTAL);
  auto static_line_2 =
    new wxStaticLine(this, wxID_ANY, wxDefaultPosition, wxSize(100, 2), wxLI_HORIZONTAL);
  auto static_line_3 =
    new wxStaticLine(this, wxID_ANY, wxDefaultPosition, wxSize(100, 2), wxLI_HORIZONTAL);
  auto static_line_4 =
    new wxStaticLine(this, wxID_ANY, wxDefaultPosition, wxSize(100, 2), wxLI_HORIZONTAL);

  check_track_on_start = new wxCheckBox(this, wxID_ANY, "Start mouse control when app starts");

  check_quit_on_loss =
    new wxCheckBox(this, wxID_ANY, "Quit app when connection is lost to NP TrackIR");
  check_quit_on_loss->Enable(false);

  check_auto_retry = new wxCheckBox(this, wxID_ANY, "Auto retry to connect with NPTrackIR device.");

  check_mouse_mode_hotkey =
    new wxCheckBox(this, wxID_ANY, "Enable alternate mouse modes with hotkey:");

  check_enable_pipe_server = new wxCheckBox(this,
                                            wxID_ANY,
                                            "Enable commands through pipe server named "
                                            "'\\\\.\\pipe\\");
  choice_hotkey = new wxChoice(this, wxID_ANY);
  for (const auto& named : GetValidHotkeys()) {
    choice_hotkey->Append(named.name);
  }
  check_hotkey_ctrl = new wxCheckBox(this, wxID_ANY, "Ctrl");
  check_hotkey_alt = new wxCheckBox(this, wxID_ANY, "Alt");
  check_hotkey_shift = new wxCheckBox(this, wxID_ANY, "Shift");
  check_hotkey_win = new wxCheckBox(this, wxID_ANY, "Win");
  if (const auto spec = ParseHotkey(user_data.hotkey_name)) {
    choice_hotkey->SetStringSelection(spec->key_name);
    check_hotkey_ctrl->SetValue((spec->modifiers & MOD_CONTROL) != 0);
    check_hotkey_alt->SetValue((spec->modifiers & MOD_ALT) != 0);
    check_hotkey_shift->SetValue((spec->modifiers & MOD_SHIFT) != 0);
    check_hotkey_win->SetValue((spec->modifiers & MOD_WIN) != 0);
  }
  // TODO: add validator
  text_server_name =
    new wxTextCtrl(this,
                   wxID_ANY,
                   user_data.pipe_server_name,
                   wxDefaultPosition,
                   wxSize(150, 20),
                   wxTE_LEFT,
                   wxTextValidator(wxFILTER_ALPHA, text_server_name_validator_data));

  constexpr int k_max_padding_pixels = 32767;
  padding_left =
    new wxSpinCtrl(this,
                   wxID_ANY,
                   "",
                   wxDefaultPosition,
                   wxDefaultSize,
                   wxSP_ARROW_KEYS,
                   0,
                   k_max_padding_pixels,
                   user_data.default_padding.left);
  padding_right =
    new wxSpinCtrl(this,
                   wxID_ANY,
                   "",
                   wxDefaultPosition,
                   wxDefaultSize,
                   wxSP_ARROW_KEYS,
                   0,
                   k_max_padding_pixels,
                   user_data.default_padding.right);
  padding_top =
    new wxSpinCtrl(this,
                   wxID_ANY,
                   "",
                   wxDefaultPosition,
                   wxDefaultSize,
                   wxSP_ARROW_KEYS,
                   0,
                   k_max_padding_pixels,
                   user_data.default_padding.top);
  padding_bottom =
    new wxSpinCtrl(this,
                   wxID_ANY,
                   "",
                   wxDefaultPosition,
                   wxDefaultSize,
                   wxSP_ARROW_KEYS,
                   0,
                   k_max_padding_pixels,
                   user_data.default_padding.bottom);

  // ADVANCED SETTINGS

  auto label_log_level = new wxStaticText(this, wxID_ANY, "Log Level:  ");
  choice_log_level = new wxChoice(this,
                                  wxID_ANY,
                                  wxDefaultPosition,
                                  wxSize(100, 25),
                                  utility::BuildWxArrayString(logging::log_levels));

  check_auto_find_dll =
    new wxCheckBox(this, wxID_ANY, "Look up 'NPClient64.dll' location from registry.");
  check_auto_find_dll->SetValue(true);
  check_auto_find_dll->Enable(false);

  auto label_auto_find =
    new wxStaticText(this,
                     wxID_ANY,
                     "Uncheck this option to manually specify the folder where 'NPClient64.dll' "
                     "is installed.\n"
                     "This option is default enabled when Natural Point TrackIR 5 is installed "
                     "normally.\n"
                     "This feature is primarily aimed at users who wish to spoof the dll and "
                     "provide their own data source.");

  auto label_dll_folder_location =
    new wxStaticText(this, wxID_ANY, "Manual Folder Location of 'NPClient64.dll':");

  text_dll_folder_location =
    new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(300, 20), wxTE_LEFT);
  check_auto_find_dll->Enable(false);

  // Set Defaults
  check_auto_find_dll->SetValue(user_data.auto_find_track_ir_dll);
  check_track_on_start->SetValue(user_data.track_on_start);
  // check_quit_on_loss->SetValue(user_data.quit_on_loss_of_trackir);
  check_auto_retry->SetValue(user_data.auto_retry);
  check_mouse_mode_hotkey->SetValue(user_data.hotkey_enabled);
  check_enable_pipe_server->SetValue(user_data.pipe_server_enabled);
  choice_log_level->SetSelection(static_cast<int>(user_data.log_level));
  // check_auto_find_dll->SetValue(user_data.auto_find_track_ir_dll);
  // text_dll_folder_location->SetValue(user_data.track_ir_dll_folder);

  constexpr int SPACE_SM = 6;
  constexpr int BIG_SPACE = 12;
  constexpr int BORDER_SPACE = 12;
  const int CTRL_FIRST = wxLEFT | wxALIGN_LEFT;
  const int CTRL_NOT_FIRST = wxLEFT | wxTOP | wxALIGN_LEFT;

  // Static Line Titles
  auto label_sizer_1 = new wxBoxSizer(wxHORIZONTAL);
  label_sizer_1->Add(label_start_up_settings, 0, wxALIGN_CENTER_VERTICAL, 0);
  label_sizer_1->Add(static_line, 1, wxALIGN_CENTER_VERTICAL, 0);

  auto label_sizer_2 = new wxBoxSizer(wxHORIZONTAL);
  label_sizer_2->Add(label_basic_settings, 0, wxALIGN_CENTER_VERTICAL, 0);
  label_sizer_2->Add(static_line_2, 1, wxALIGN_CENTER_VERTICAL, 0);

  auto label_sizer_3 = new wxBoxSizer(wxHORIZONTAL);
  label_sizer_3->Add(label_advanced_settings, 0, wxALL | wxALIGN_CENTER_VERTICAL, 0);
  label_sizer_3->Add(static_line_3, 1, wxALL | wxALIGN_CENTER_VERTICAL, 0);

  auto label_sizer_4 = new wxBoxSizer(wxHORIZONTAL);
  label_sizer_4->Add(label_default_padding, 0, wxALIGN_CENTER_VERTICAL, 0);
  label_sizer_4->Add(static_line_4, 1, wxALIGN_CENTER_VERTICAL, 0);

  // Horizontal Sub-Sizers
  auto log_levels_sizer = new wxBoxSizer(wxHORIZONTAL);
  log_levels_sizer->Add(label_log_level, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, SPACE_SM);
  log_levels_sizer->Add(choice_log_level, 0, wxALL | wxALIGN_CENTER_VERTICAL, 0);

  auto hotkey_sizer = new wxBoxSizer(wxHORIZONTAL);
  hotkey_sizer->Add(check_mouse_mode_hotkey, 0, wxALIGN_CENTER_VERTICAL);
  hotkey_sizer->Add(check_hotkey_ctrl, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, SPACE_SM);
  hotkey_sizer->Add(check_hotkey_alt, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, SPACE_SM);
  hotkey_sizer->Add(check_hotkey_shift, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, SPACE_SM);
  hotkey_sizer->Add(check_hotkey_win, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, SPACE_SM);
  hotkey_sizer->Add(choice_hotkey, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, SPACE_SM);

  auto pipeserver_sizer = new wxBoxSizer(wxHORIZONTAL);
  pipeserver_sizer->Add(check_enable_pipe_server, 0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL, 0);
  pipeserver_sizer->Add(text_server_name, 0, wxLEFT);

  auto default_padding_sizer = new wxFlexGridSizer(2, 5, 5);
  default_padding_sizer->Add(new wxStaticText(this, wxID_ANY, "Left:"));
  default_padding_sizer->Add(padding_left);
  default_padding_sizer->Add(new wxStaticText(this, wxID_ANY, "Right:"));
  default_padding_sizer->Add(padding_right);
  default_padding_sizer->Add(new wxStaticText(this, wxID_ANY, "Top:"));
  default_padding_sizer->Add(padding_top);
  default_padding_sizer->Add(new wxStaticText(this, wxID_ANY, "Bottom:"));
  default_padding_sizer->Add(padding_bottom);

  // Main Layout
  auto sizer = new wxBoxSizer(wxVERTICAL);
  // start up settings
  sizer->Add(label_sizer_1, 0, wxEXPAND | wxBOTTOM, BIG_SPACE);
  sizer->Add(check_track_on_start, 0, CTRL_FIRST, SPACE_SM);
  sizer->Add(check_quit_on_loss, 0, CTRL_NOT_FIRST, SPACE_SM);
  sizer->Add(check_auto_retry, 0, CTRL_NOT_FIRST, SPACE_SM);
  // basic settings
  sizer->Add(label_sizer_2, 0, wxEXPAND | wxTOP | wxBOTTOM, BIG_SPACE);
  sizer->Add(hotkey_sizer, 0, wxLEFT, SPACE_SM);
  sizer->Add(pipeserver_sizer, 0, wxLEFT | wxTOP, SPACE_SM);
  sizer->Add(label_pipeserver, 0, wxLEFT | wxTOP, SPACE_SM);

  sizer->Add(label_sizer_4, 0, wxEXPAND | wxTOP | wxBOTTOM, BIG_SPACE);
  sizer->Add(default_padding_sizer, 0, wxLEFT | wxBOTTOM, SPACE_SM);

  // advanced settings
  sizer->Add(label_sizer_3, 0, wxEXPAND | wxTOP | wxBOTTOM, BIG_SPACE);
  sizer->Add(log_levels_sizer, 0, wxTOP | wxBOTTOM, SPACE_SM);
  sizer->Add(check_auto_find_dll, 0, CTRL_NOT_FIRST, SPACE_SM);
  sizer->Add(label_auto_find, 0, CTRL_NOT_FIRST, SPACE_SM);
  sizer->Add(label_dll_folder_location, 0, wxALL | wxALIGN_LEFT, SPACE_SM);
  sizer->Add(text_dll_folder_location, 0, wxALL | wxEXPAND, SPACE_SM);

  auto* top_sizer = new wxBoxSizer(wxVERTICAL);
  top_sizer->Add(sizer, 0, wxALL | wxEXPAND, BORDER_SPACE);
  top_sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, BORDER_SPACE);

  // this->SetSizer(top_sizer);
  SetSizer(top_sizer);

  // Fit the frame around the size of my controls.
  top_sizer->Fit(this);

  this->CenterOnParent();
}

std::string
DialogSettings::HotkeyName() const
{
  if (choice_hotkey->GetSelection() == wxNOT_FOUND) {
    return {};
  }
  std::string name;
  if (check_hotkey_ctrl->IsChecked()) name += "Ctrl+";
  if (check_hotkey_alt->IsChecked()) name += "Alt+";
  if (check_hotkey_shift->IsChecked()) name += "Shift+";
  if (check_hotkey_win->IsChecked()) name += "Win+";
  return name + choice_hotkey->GetStringSelection().ToStdString();
}

void
DialogSettings::ApplySettings(Settings& user_data)
{
  user_data.auto_find_track_ir_dll = check_auto_find_dll->IsChecked();
  user_data.track_on_start = check_track_on_start->IsChecked();
  user_data.quit_on_loss_of_trackir = check_quit_on_loss->IsChecked();
  user_data.auto_retry = check_auto_retry->IsChecked();
  user_data.hotkey_enabled = HotkeyEnabled();
  if (!HotkeyName().empty()) {
    user_data.hotkey_name = HotkeyName();
  }
  user_data.pipe_server_enabled = check_enable_pipe_server->IsChecked();
  user_data.pipe_server_name = text_server_name->GetValue().ToStdString();
  user_data.default_padding = {
    padding_left->GetValue(),
    padding_right->GetValue(),
    padding_top->GetValue(),
    padding_bottom->GetValue(),
  };
  const int log_level_idx = choice_log_level->GetSelection();
  const auto level_name = choice_log_level->GetString(log_level_idx).ToStdString();
  user_data.SetLogLevel(level_name);

  user_data.auto_find_track_ir_dll = check_auto_find_dll->IsChecked();
  user_data.track_ir_dll_folder = text_dll_folder_location->GetValue().ToStdString();
}
