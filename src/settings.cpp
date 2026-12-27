/**
 * Singleton holding user & environment data
 * Loads user data from json file and environment data from registry and other
 * system calls.
 *
 * --License Boilerplate Placeholder--
 */

#include "settings.hpp"
#include "json.hpp"

#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <string>

#include "constants.hpp"
#include "log.hpp"
#include "types.hpp"
#include "utility.hpp"

// Declare json serializers.
// using RectDegreesNew = Rect<Degrees>;
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(RectDegrees, left, right, top, bottom)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(RectPixels, left, right, top, bottom)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(DisplayParameters, rotation, padding)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Profile,
                                                name,
                                                title_id,
                                                enable_deadzone,
                                                deadzone_threshold,
                                                enable_deadzone_px,
                                                deadzone_threshold_px,
                                                use_default_padding,
                                                displays)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Settings,
                                                active_profile_name,
                                                track_on_start,
                                                quit_on_loss_of_trackir,
                                                auto_retry,
                                                auto_find_track_ir_dll,
                                                track_ir_dll_folder,
                                                pipe_server_enabled,
                                                pipe_server_name,
                                                hotkey_enabled,
                                                hotkey_name,
                                                log_level,
                                                default_padding,
                                                profiles)

Settings
Settings::LoadFromFile()
{
  // TODO: handle errors for string?
  std::string path = utility::GetAbsolutePathRelativeToExeFolder(SETTINGS_FILE_NAME);
  spdlog::debug("load settings: {}", path);

  // Let any exceptions through.
  // All of the 'json' exceptions inherit from std::exception
  auto s = LoadJsonFromFileIntoObject<Settings>(path);

  return s;
}

/**
 * Save current user data to disk.
 * Builds a json object.
 * Will throw if load fails.
 */
void
Settings::SaveToFile()
{
  std::string path = utility::GetAbsolutePathRelativeToExeFolder(SETTINGS_FILE_NAME);

  // Convert settings to json.
  nlohmann::ordered_json j = *(this);

  std::ofstream f(path);

  // Using indentation of 4.
  f << j.dump(4);
}

/**
 * set the profile with the given name as active
 * assumes active profile is always present within the vector of profiles
 */
bool
Settings::SetActiveProfile(std::string name)
{
  // Check if name exists in user data.
  for (const auto& name : GetProfileNames()) {
    if (name == name) {
      active_profile_name = name;
      return true;
    }
  }
  spdlog::critical("Profile could not be found.");
  throw std::logic_error("Profile name not found in profile list.");
}

// created default profile with the given name
void
Settings::AddProfile(std::string new_profile_name = "")
{

  // Prohibit conflicting names
  for (const auto& name : GetProfileNames()) {
    if (name == new_profile_name) {
      spdlog::error("Profile name already exists, please pick another name.");
      return;
    }
  }

  Profile p; // Creat default profile

  // otherwise use default name
  if (new_profile_name != "") {
    p.name = new_profile_name;
  }
  profiles.push_back(p);

  SetActiveProfile(new_profile_name);
}

/**
 * remove profile with the given name from internal configuration
 */
void
Settings::RemoveProfile(std::string profile_name)
{
  // search for and remove desired profile
  for (int i = 0; i < profiles.size(); i++) {
    if (profile_name == profiles[i].name) {
      profiles.erase(profiles.begin() + i);
      spdlog::info("Deleted profile: {}", profile_name);
    }
  }

  // ensure at least one profile exists
  if (profiles.empty()) {
    profiles.emplace_back();
  }

  // change the active profile if the active profile was deleted
  if (active_profile_name == profile_name) {
    const auto& first = profiles[0].name;
    SetActiveProfile(first);
  }
}

// make a copy of the active profile with an arbitrary temporary name
void
Settings::DuplicateActiveProfile()
{
  auto new_profile = GetActiveProfileRef();
  new_profile.name.append("2"); // incremental profile name
  profiles.push_back(new_profile);
  active_profile_name = new_profile.name;
}

std::vector<std::string>
Settings::GetProfileNames()
{
  std::vector<std::string> profile_names;
  for (const auto& profile : profiles) {
    profile_names.push_back(profile.name);
  }
  return profile_names;
}

Profile&
Settings::GetActiveProfileRef()
{
  for (auto& profile : profiles) {
    if (profile.name == active_profile_name) {
      return profile;
    }
  }
  throw std::logic_error("Active profile name was not found in list of profiles.");
}

void
Settings::ResolveActiveProfilePadding()
{
  auto& profile = GetActiveProfileRef();

  // Validate default values.
  for (const auto padding : default_padding.GetArray()) {
    if (padding < 0) {
      throw std::runtime_error("Default display padding cannot be negative.");
    }
  }

  if (profile.use_default_padding) {
    for (auto& display : profile.displays) {
      display.padding = default_padding;
    }
  }
}

void
Settings::SetActProfDisplayMappingParam(int display_number,
                                        int param_type,
                                        int param_side,
                                        double param)
{
}

auto
Settings::SetLogLevel(std::string level_name) -> void
{
  try {
    log_level = logging::map_name_to_level.at(level_name);
    // sets global level
    spdlog::set_level(log_level);

    // Commenting this out to save for future
    // spdlog::details::registry::instance().apply_all(
    //   [](auto l) { l->set_level(); });
  } catch (std::out_of_range&) {
    spdlog::error("Log level '{}' is not valid.", level_name);
  }
}

auto
Settings::GetLogLevelString() -> std::string
{

  return logging::map_level_to_name.at(log_level);
}

auto
Profile::ValidateParameters() const -> bool
{
  // Rotational bounds should not be outside limits.
  // TODO: test and validate this
  for (int i = 0; i < displays.size(); i++) {
    for (const auto& r : displays[i].rotation.GetArray()) {
      if (r > 180.0 || r < -180.0) {
        throw std::runtime_error(
          "A rotation boundry on display '{}' is outside the allowable range of: -180° -> 180°.");
      }
    }

    for (const auto padding : displays[i].padding.GetArray()) {
      if (padding < 0) {
        spdlog::error("Display padding cannot be negative on display #{}", i);
        return false;
      }
    }
  }
  // see if any rectangles overlap
  // visualization: https://silentmatt.com/rectangle-intersection/
  for (int i = 0; i < displays.size(); i++) {
    int j = i;
    while (++j < displays.size()) {
      Degrees A_left = displays[i].rotation.left;
      Degrees A_right = displays[i].rotation.right;
      Degrees A_top = displays[i].rotation.top;
      Degrees A_bottom = displays[i].rotation.bottom;
      Degrees B_left = displays[j].rotation.left;
      Degrees B_right = displays[j].rotation.right;
      Degrees B_top = displays[j].rotation.top;
      Degrees B_bottom = displays[j].rotation.bottom;
      if (A_left < B_right && A_right > B_left && A_top > B_bottom && A_bottom < B_top) {
        spdlog::error("Overlapping rotational bounds between display #{} and #{}", i, j);
        return false;
      }
    }
  }
  spdlog::trace("user input validated");
  return true;
}
