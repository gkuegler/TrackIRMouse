#include "settings/schema.hpp"

#include "json.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <string>
#include <system_error>
#include <utility>

#include "log.hpp"
#include "windows-wrapper.hpp"

#include <process.h>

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

namespace settings_schema {
namespace {

using SettingsJson = nlohmann::json;

class TemporaryFileCleanup
{
public:
  explicit TemporaryFileCleanup(std::filesystem::path path)
    : path_(std::move(path))
  {}

  ~TemporaryFileCleanup()
  {
    std::error_code error;
    std::filesystem::remove(path_, error);
  }

  auto Release() -> void { path_.clear(); }

private:
  std::filesystem::path path_;
};

auto
FindTemporaryPath(const std::filesystem::path& path) -> std::filesystem::path
{
  static std::atomic<unsigned long long> counter = 0;
  for (;;) {
    auto temporary = path;
    temporary += ".tmp." + std::to_string(_getpid()) + "." +
                 std::to_string(counter.fetch_add(1));
    if (!std::filesystem::exists(temporary)) {
      return temporary;
    }
  }
}

auto
FindBackupPath(const std::filesystem::path& path) -> std::filesystem::path
{
  for (unsigned int suffix = 0;; ++suffix) {
    auto backup = path;
    backup += ".bak";
    if (suffix != 0) {
      backup += "." + std::to_string(suffix);
    }
    if (!std::filesystem::exists(backup)) {
      return backup;
    }
  }
}

auto
ConvertLegacyRectangle(SettingsJson& parent, const char* field, const std::string& location) -> void
{
  auto it = parent.find(field);
  if (it == parent.end() || it->is_object()) {
    return;
  }
  if (!it->is_array() || it->size() != 4) {
    throw std::runtime_error("Invalid legacy rectangle at " + location + ".");
  }
  for (const auto& coordinate : *it) {
    if (!coordinate.is_number()) {
      throw std::runtime_error("Non-numeric legacy rectangle coordinate at " + location + ".");
    }
  }

  *it = SettingsJson{ { "left", (*it)[0] },
                      { "right", (*it)[1] },
                      { "top", (*it)[2] },
                      { "bottom", (*it)[3] } };
}

auto
MigrateSchema0To1(SettingsJson& document) -> void
{
  ConvertLegacyRectangle(document, "default_padding", "default_padding");

  auto profiles = document.find("profiles");
  if (profiles == document.end()) {
    return;
  }
  if (!profiles->is_array()) {
    throw std::runtime_error("Invalid legacy profiles: expected an array.");
  }
  for (std::size_t profile_index = 0; profile_index < profiles->size(); ++profile_index) {
    auto& profile = (*profiles)[profile_index];
    if (!profile.is_object()) {
      throw std::runtime_error("Invalid legacy profile at index " +
                               std::to_string(profile_index) + ".");
    }
    auto displays = profile.find("displays");
    if (displays == profile.end()) {
      continue;
    }
    if (!displays->is_array()) {
      throw std::runtime_error("Invalid legacy displays in profile " +
                               std::to_string(profile_index) + ".");
    }
    for (std::size_t display_index = 0; display_index < displays->size(); ++display_index) {
      auto& display = (*displays)[display_index];
      if (!display.is_object()) {
        throw std::runtime_error("Invalid legacy display at profile " +
                                 std::to_string(profile_index) + ", display " +
                                 std::to_string(display_index) + ".");
      }
      const auto location = "profiles[" + std::to_string(profile_index) + "].displays[" +
                            std::to_string(display_index) + "]";
      ConvertLegacyRectangle(display, "padding", location + ".padding");
      ConvertLegacyRectangle(display, "rotation", location + ".rotation");
    }
  }
}

auto
HasLegacyRectangles(const SettingsJson& document) -> bool
{
  auto is_array_field = [](const SettingsJson& object, const char* key) {
    const auto it = object.find(key);
    return it != object.end() && it->is_array();
  };
  if (is_array_field(document, "default_padding")) {
    return true;
  }
  const auto profiles = document.find("profiles");
  if (profiles == document.end() || !profiles->is_array()) {
    return false;
  }
  for (const auto& profile : *profiles) {
    if (!profile.is_object()) {
      continue;
    }
    const auto displays = profile.find("displays");
    if (displays == profile.end() || !displays->is_array()) {
      continue;
    }
    for (const auto& display : *displays) {
      if (display.is_object() &&
          (is_array_field(display, "padding") || is_array_field(display, "rotation"))) {
        return true;
      }
    }
  }
  return false;
}

auto
ReadSchemaVersion(SettingsJson& document, bool& needs_write) -> int
{
  if (!document.is_object()) {
    throw std::runtime_error("Settings JSON must be an object.");
  }
  const auto version = document.find("schema_version");
  if (version == document.end()) {
    needs_write = true;
    return HasLegacyRectangles(document) ? 0 : Settings::CURRENT_SCHEMA_VERSION;
  }
  if (!version->is_number_integer()) {
    throw std::runtime_error("Settings schema_version must be an integer.");
  }
  if (version->is_number_unsigned() &&
      version->get<std::uint64_t>() > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
    throw std::runtime_error("Settings schema_version is out of range.");
  }
  const auto value = version->get<std::int64_t>();
  if (value < 0 || value > std::numeric_limits<int>::max()) {
    throw std::runtime_error("Settings schema_version is out of range.");
  }
  if (value > Settings::CURRENT_SCHEMA_VERSION) {
    throw std::runtime_error("Settings were created by a newer version of TrackIRMouse.");
  }
  needs_write = value < Settings::CURRENT_SCHEMA_VERSION;
  return static_cast<int>(value);
}

auto
MigrateSettings(SettingsJson& document, int version) -> void
{
  while (version < Settings::CURRENT_SCHEMA_VERSION) {
    switch (version) {
      case 0:
        MigrateSchema0To1(document);
        ++version;
        document["schema_version"] = version;
        break;
      default:
        throw std::runtime_error("No settings migration is available from schema version " +
                                 std::to_string(version) + ".");
    }
  }
}

auto
ValidateSettings(const Settings& settings) -> void
{
  if (settings.profiles.empty()) {
    throw std::runtime_error("Settings must contain at least one profile.");
  }
  std::set<std::string> profile_names;
  bool active_profile_found = false;
  for (const auto& profile : settings.profiles) {
    if (!profile_names.insert(profile.name).second) {
      throw std::runtime_error("Settings contain duplicate profile names.");
    }
    active_profile_found |= profile.name == settings.active_profile_name;
    if (!profile.ValidateParameters()) {
      throw std::runtime_error("Settings contain an invalid profile: " + profile.name + ".");
    }
  }
  if (!active_profile_found) {
    throw std::runtime_error("The active profile is missing from the settings profile list.");
  }
  for (const auto padding : settings.default_padding.GetArray()) {
    if (padding < 0) {
      throw std::runtime_error("Default display padding cannot be negative.");
    }
  }
  static_cast<void>(settings.GetLogLevelString());
}

auto
WriteJsonAtomically(const std::filesystem::path& path,
                    const nlohmann::ordered_json& document,
                    bool create_backup) -> void
{
  const auto temporary_path = FindTemporaryPath(path);
  TemporaryFileCleanup cleanup(temporary_path);
  {
    std::ofstream file(temporary_path, std::ios::binary | std::ios::trunc);
    if (!file) {
      throw std::runtime_error("Cannot create temporary settings file '" +
                               temporary_path.string() + "'.");
    }
    file << document.dump(4);
    file.flush();
    if (!file) {
      throw std::runtime_error("Failed to write temporary settings file '" +
                               temporary_path.string() + "'.");
    }
    file.close();
    if (file.fail()) {
      throw std::runtime_error("Failed to close temporary settings file '" +
                               temporary_path.string() + "'.");
    }
  }

  if (create_backup) {
    const auto backup_path = FindBackupPath(path);
    if (!std::filesystem::copy_file(path, backup_path, std::filesystem::copy_options::none)) {
      throw std::runtime_error("Failed to create settings backup '" + backup_path.string() + "'.");
    }
    spdlog::info("Created settings backup: {}", backup_path.string());
  }

  if (!MoveFileExW(temporary_path.c_str(),
                   path.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    const auto error = GetLastError();
    throw std::system_error(static_cast<int>(error),
                            std::system_category(),
                            "Failed to replace settings file '" + path.string() + "'");
  }
  cleanup.Release();
}

} // namespace

auto
LoadFromFile(const std::filesystem::path& path) -> Settings
{
  spdlog::debug("load settings: {}", path.string());
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    throw std::runtime_error("can't access file '" + path.string() + "'.");
  }

  SettingsJson document = SettingsJson::parse(file);
  file.close();
  if (file.fail()) {
    throw std::runtime_error("Failed to close settings file '" + path.string() + "'.");
  }
  bool needs_write = false;
  const auto version = ReadSchemaVersion(document, needs_write);
  MigrateSettings(document, version);
  document["schema_version"] = Settings::CURRENT_SCHEMA_VERSION;

  auto settings = document.get<Settings>();
  ValidateSettings(settings);
  if (needs_write) {
    nlohmann::ordered_json migrated_document = document;
    WriteJsonAtomically(path, migrated_document, true);
  }
  return settings;
}

auto
DumpToFile(const std::filesystem::path& path, const Settings& settings) -> void
{
  ValidateSettings(settings);
  nlohmann::ordered_json document = settings;
  document["schema_version"] = Settings::CURRENT_SCHEMA_VERSION;
  WriteJsonAtomically(path, document, false);
}

} // namespace settings_schema
