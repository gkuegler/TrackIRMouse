#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <string>

#include "log.hpp"
#include "types.hpp"

// TODO: Move global to types?
struct DisplayParameters
{
  RectDegrees rotation;
  RectPixels padding;
};

enum class DeadzoneMode { None, Degrees, Pixels };

struct Profile
{
  std::string name = "(empty)";
  int title_id = 0;
  bool enable_deadzone = false;
  Degrees deadzone_threshold = 0.0;
  bool enable_deadzone_px = false;
  Pixels deadzone_threshold_px = 0;
  bool use_default_padding = true;
  std::vector<DisplayParameters> displays = { DisplayParameters() };

  DeadzoneMode GetDeadzoneMode() const
  {
    return enable_deadzone ? DeadzoneMode::Degrees
                           : (enable_deadzone_px ? DeadzoneMode::Pixels : DeadzoneMode::None);
  }
  void SetDeadzoneMode(DeadzoneMode mode)
  {
    enable_deadzone = mode == DeadzoneMode::Degrees;
    enable_deadzone_px = mode == DeadzoneMode::Pixels;
  }
  bool ValidateParameters() const;
};

class Settings
{
public:
  static constexpr int CURRENT_SCHEMA_VERSION = 1;

  std::string active_profile_name = Profile().name; // use default profile name
  bool track_on_start = false;
  bool auto_retry = false;
  bool auto_find_track_ir_dll = true;
  std::string track_ir_dll_folder = "";
  bool pipe_server_enabled = false;
  std::string pipe_server_name = "trackirmouse";
  bool hotkey_enabled = false;
  std::string hotkey_name = "F18";
  spdlog::level::level_enum log_level = spdlog::level::info;

  RectPixels default_padding = { 0, 0, 0, 0 };
  // invariant: the active profile member should always exist in the profiles
  // list
  std::vector<Profile> profiles = { Profile() };

public:
  Settings() = default; // create with default values

  auto SaveToFile() -> void;
  auto SaveToFile(const std::filesystem::path& path) -> void;
  static auto LoadFromFile() -> Settings;
  static auto LoadFromFile(const std::filesystem::path& path) -> Settings;

  // getter interface
  auto GetActiveProfileRef() -> Profile&;
  auto ResolveActiveProfilePadding() -> void;
  auto GetProfileNames() -> std::vector<std::string>;

  // setter interface
  auto SetActiveProfile(std::string profile_name) -> bool;
  auto SetActProfDisplayMappingParam(int display_number,
                                     int param_type,
                                     int param_side,
                                     double param) -> void;
  auto AddProfile(std::string new_profile_name) -> void;
  auto RemoveProfile(std::string profile_name) -> void;
  auto DuplicateActiveProfile() -> void;

  auto SetLogLevel(std::string level) -> void;
  auto GetLogLevelString() const -> std::string;
};
