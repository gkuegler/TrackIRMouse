#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>

#include "deadzone.hpp"
#include "hotkey.hpp"
#include "json.hpp"
#include "settings/settings.hpp"

namespace {

class SettingsTestFile
{
public:
  SettingsTestFile()
  {
    static std::atomic<unsigned long long> counter = 0;
    directory_ = std::filesystem::temp_directory_path() /
                 ("TrackIRMouse-settings-test-" + std::to_string(counter.fetch_add(1)));
    std::filesystem::create_directory(directory_);
  }

  ~SettingsTestFile()
  {
    std::error_code error;
    std::filesystem::remove_all(directory_, error);
  }

  auto Path() const -> std::filesystem::path { return directory_ / "settings.json"; }

  auto Write(const std::string& contents) const -> void
  {
    std::ofstream file(Path(), std::ios::binary | std::ios::trunc);
    file << contents;
    if (!file) {
      throw std::runtime_error("Failed to write test settings file.");
    }
  }

  auto Read() const -> std::string
  {
    std::ifstream file(Path(), std::ios::binary);
    return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
  }

private:
  std::filesystem::path directory_;
};

auto
MakeCurrentShapeSettings() -> nlohmann::json
{
  return { { "active_profile_name", "Test Profile" },
           { "default_padding", { { "left", 1 }, { "right", 2 }, { "top", 3 }, { "bottom", 4 } } },
           { "profiles",
             nlohmann::json::array(
               { { { "name", "Test Profile" },
                   { "use_default_padding", false },
                   { "displays",
                     nlohmann::json::array(
                       { { { "padding", { { "left", 5 }, { "right", 6 }, { "top", 7 }, { "bottom", 8 } } },
                           { "rotation", { { "left", 10 }, { "right", -10 }, { "top", -5 }, { "bottom", 5 } } } } }) } } }) } };
}

} // namespace

// The fixture for testing class Foo.
class SettingsTest : public testing::Test
{
protected:
  // You can remove any or all of the following functions if their bodies would
  // be empty.
  SettingsTest() = default;
  ~SettingsTest() override = default;

  // Prefer to not use the constructor and destructor for setup because
  // exceptions can't be caught in constructors or destructors.
  void SetUp() override
  {
    // Code here will be called immediately after the constructor (right
    // before each test).
  }

  void TearDown() override
  {
    // Code here will be called immediately after each test (right
    // before the destructor).
  }

  // Class members & subroutines declared here can be used by all tests with the
  // test suite name 'SettingsTest'.
  // Use fixtures also as a namespace.
};

TEST_F(SettingsTest, LoadFromFile)
{
  SettingsTestFile file;
  file.Write(MakeCurrentShapeSettings().dump(4));
  EXPECT_NO_THROW(Settings::LoadFromFile(file.Path()));
}

TEST_F(SettingsTest, UnversionedCurrentSchemaIsVersionedAndBackedUp)
{
  SettingsTestFile file;
  auto document = MakeCurrentShapeSettings();
  const auto original = document.dump(4);
  file.Write(original);

  const auto settings = Settings::LoadFromFile(file.Path());
  ASSERT_EQ(settings.profiles.size(), 1u);
  EXPECT_EQ(settings.active_profile_name, "Test Profile");
  EXPECT_EQ(settings.default_padding.left, 1);
  EXPECT_FALSE(settings.track_on_start);

  std::ifstream backup(file.Path().string() + ".bak", std::ios::binary);
  ASSERT_TRUE(backup.good());
  const std::string backup_contents{ std::istreambuf_iterator<char>(backup),
                                     std::istreambuf_iterator<char>() };
  EXPECT_EQ(backup_contents, original);
}

TEST_F(SettingsTest, LegacyArrayRectanglesAreMigratedAndBackedUp)
{
  SettingsTestFile file;
  auto document = MakeCurrentShapeSettings();
  document["default_padding"] = { 1, 2, 3, 4 };
  document["profiles"][0]["displays"][0]["padding"] = { 5, 6, 7, 8 };
  document["profiles"][0]["displays"][0]["rotation"] = { 10, -10, -5, 5 };
  const auto original = document.dump(4);
  file.Write(original);

  const auto settings = Settings::LoadFromFile(file.Path());
  EXPECT_EQ(settings.default_padding.bottom, 4);
  EXPECT_EQ(settings.profiles[0].displays[0].padding.right, 6);
  EXPECT_EQ(settings.profiles[0].displays[0].rotation.top, -5);

  const auto upgraded = nlohmann::json::parse(file.Read());
  EXPECT_EQ(upgraded["schema_version"], Settings::CURRENT_SCHEMA_VERSION);
  EXPECT_TRUE(upgraded["default_padding"].is_object());
  EXPECT_TRUE(upgraded["profiles"][0]["displays"][0]["rotation"].is_object());
  std::ifstream backup(file.Path().string() + ".bak", std::ios::binary);
  ASSERT_TRUE(backup.good());
  const std::string backup_contents{ std::istreambuf_iterator<char>(backup),
                                     std::istreambuf_iterator<char>() };
  EXPECT_EQ(backup_contents, original);
}

TEST_F(SettingsTest, SaveWritesCurrentSchemaVersion)
{
  SettingsTestFile file;
  Settings settings;

  ASSERT_NO_THROW(settings.SaveToFile(file.Path()));
  const auto document = nlohmann::json::parse(file.Read());
  EXPECT_EQ(document["schema_version"], Settings::CURRENT_SCHEMA_VERSION);
  EXPECT_EQ(Settings::LoadFromFile(file.Path()).active_profile_name, settings.active_profile_name);
}

TEST_F(SettingsTest, RemovedQuitOnLossSettingIsIgnoredAndNotSaved)
{
  for (const bool versioned : { false, true }) {
    for (const bool quit_on_loss : { false, true }) {
      SettingsTestFile file;
      auto document = MakeCurrentShapeSettings();
      if (versioned) {
        document["schema_version"] = Settings::CURRENT_SCHEMA_VERSION;
      }
      document["quit_on_loss_of_trackir"] = quit_on_loss;
      document["auto_retry"] = true;
      file.Write(document.dump(4));

      auto settings = Settings::LoadFromFile(file.Path());
      EXPECT_EQ(settings.active_profile_name, "Test Profile");
      EXPECT_TRUE(settings.auto_retry);
      settings.SaveToFile(file.Path());
      const auto saved = nlohmann::json::parse(file.Read());
      EXPECT_FALSE(saved.contains("quit_on_loss_of_trackir"));
      EXPECT_TRUE(saved["auto_retry"].get<bool>());
    }
  }
}

TEST_F(SettingsTest, FutureSchemaVersionIsRejectedWithoutChangingFile)
{
  SettingsTestFile file;
  auto document = MakeCurrentShapeSettings();
  document["schema_version"] = Settings::CURRENT_SCHEMA_VERSION + 1;
  const auto original = document.dump(4);
  file.Write(original);

  EXPECT_THROW(Settings::LoadFromFile(file.Path()), std::runtime_error);
  EXPECT_EQ(file.Read(), original);
  EXPECT_FALSE(std::filesystem::exists(file.Path().string() + ".bak"));
}

TEST_F(SettingsTest, MalformedJsonIsRejectedWithoutChangingFile)
{
  SettingsTestFile file;
  const std::string original = "{ malformed json";
  file.Write(original);

  EXPECT_THROW(Settings::LoadFromFile(file.Path()), nlohmann::json::exception);
  EXPECT_EQ(file.Read(), original);
  EXPECT_FALSE(std::filesystem::exists(file.Path().string() + ".bak"));
}

TEST_F(SettingsTest, InvalidLegacyRectangleIsRejectedWithoutChangingFile)
{
  SettingsTestFile file;
  auto document = MakeCurrentShapeSettings();
  document["default_padding"] = { 1, 2, 3 };
  const auto original = document.dump(4);
  file.Write(original);

  EXPECT_THROW(Settings::LoadFromFile(file.Path()), std::runtime_error);
  EXPECT_EQ(file.Read(), original);
  EXPECT_FALSE(std::filesystem::exists(file.Path().string() + ".bak"));
}

TEST_F(SettingsTest, InvalidSettingsAreRejectedWithoutChangingFile)
{
  SettingsTestFile file;
  auto document = MakeCurrentShapeSettings();
  document["schema_version"] = Settings::CURRENT_SCHEMA_VERSION;
  document["active_profile_name"] = "Missing Profile";
  const auto original = document.dump(4);
  file.Write(original);

  EXPECT_THROW(Settings::LoadFromFile(file.Path()), std::runtime_error);
  EXPECT_EQ(file.Read(), original);
  EXPECT_FALSE(std::filesystem::exists(file.Path().string() + ".bak"));
}

TEST_F(SettingsTest, HotkeyParsing)
{
  const auto default_key = ParseHotkey(Settings().hotkey_name);
  ASSERT_TRUE(default_key);
  EXPECT_EQ(default_key->key, VK_F18);
  EXPECT_EQ(default_key->modifiers, 0u);

  const auto shortcut = ParseHotkey("Ctrl+Alt+Shift+Win+A");
  ASSERT_TRUE(shortcut);
  EXPECT_EQ(shortcut->key, static_cast<UINT>('A'));
  EXPECT_EQ(shortcut->modifiers, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN);
  for (int i = 1; i <= 24; ++i) {
    const auto key = ParseHotkey("F" + std::to_string(i));
    ASSERT_TRUE(key);
    EXPECT_EQ(key->key, VK_F1 + i - 1);
  }
  for (char c = 'A'; c <= 'Z'; ++c) {
    const auto key = ParseHotkey(std::string(1, c));
    ASSERT_TRUE(key);
    EXPECT_EQ(key->key, static_cast<UINT>(c));
  }
  for (char c = '0'; c <= '9'; ++c) {
    const auto key = ParseHotkey(std::string(1, c));
    ASSERT_TRUE(key);
    EXPECT_EQ(key->key, static_cast<UINT>(c));
  }
  for (const auto& named : GetValidHotkeys()) {
    const std::string name = std::string("Ctrl+Shift+") + named.name;
    const auto key = ParseHotkey(name);
    ASSERT_TRUE(key);
    EXPECT_EQ(key->key, named.key);
    EXPECT_EQ(key->modifiers, MOD_CONTROL | MOD_SHIFT);
    EXPECT_EQ(key->key_name, named.name);
  }
  const auto numpad = ParseHotkey("Alt+Numpad 7");
  ASSERT_TRUE(numpad);
  EXPECT_EQ(numpad->key, VK_NUMPAD7);
  EXPECT_EQ(numpad->modifiers, MOD_ALT);
  const auto plus = ParseHotkey("Ctrl+Shift+= +");
  ASSERT_TRUE(plus);
  EXPECT_EQ(plus->key, VK_OEM_PLUS);
  EXPECT_EQ(plus->key_name, "= +");
  EXPECT_EQ(plus->modifiers, MOD_CONTROL | MOD_SHIFT);
  EXPECT_FALSE(ParseHotkey("F0"));
  EXPECT_FALSE(ParseHotkey("F25"));
  EXPECT_FALSE(ParseHotkey("Ctrl+Ctrl+A"));
  EXPECT_FALSE(ParseHotkey("Ctrl+"));
  EXPECT_FALSE(ParseHotkey(""));
}

TEST_F(SettingsTest, DeadzoneModesPreserveThresholdsAndAreExclusive)
{
  Settings settings;
  auto& profile = settings.GetActiveProfileRef();
  profile.deadzone_threshold = -12.5;
  profile.deadzone_threshold_px = 15;
  for (const auto mode : { DeadzoneMode::None, DeadzoneMode::Degrees, DeadzoneMode::Pixels }) {
    profile.SetDeadzoneMode(mode);
    EXPECT_EQ(profile.GetDeadzoneMode(), mode);
    EXPECT_EQ(profile.enable_deadzone, mode == DeadzoneMode::Degrees);
    EXPECT_EQ(profile.enable_deadzone_px, mode == DeadzoneMode::Pixels);
    EXPECT_DOUBLE_EQ(profile.deadzone_threshold, -12.5);
    EXPECT_EQ(profile.deadzone_threshold_px, 15);

    SettingsTestFile file;
    settings.SaveToFile(file.Path());
    const auto loaded = Settings::LoadFromFile(file.Path());
    EXPECT_EQ(loaded.profiles[0].GetDeadzoneMode(), mode);
    EXPECT_DOUBLE_EQ(loaded.profiles[0].deadzone_threshold, -12.5);
    EXPECT_EQ(loaded.profiles[0].deadzone_threshold_px, 15);
  }
  profile.enable_deadzone = true;
  profile.enable_deadzone_px = true;
  EXPECT_EQ(profile.GetDeadzoneMode(), DeadzoneMode::Degrees);
}

TEST_F(SettingsTest, DegreeDeadzoneRangeAndSignedThreshold)
{
  EXPECT_TRUE(IsValidDeadzoneDegrees(0.0));
  EXPECT_TRUE(IsValidDeadzoneDegrees(180.0));
  EXPECT_TRUE(IsValidDeadzoneDegrees(0.5));
  EXPECT_FALSE(IsValidDeadzoneDegrees(-0.01));
  EXPECT_FALSE(IsValidDeadzoneDegrees(180.001));
  EXPECT_FALSE(IsValidDeadzoneDegrees(std::numeric_limits<double>::quiet_NaN()));
  EXPECT_FALSE(IsValidDeadzoneDegrees(std::numeric_limits<double>::infinity()));
  EXPECT_TRUE(IsWithinDegreeDeadzone(2.0, -3.0));
  EXPECT_FALSE(IsWithinDegreeDeadzone(3.0, -3.0));
}

TEST_F(SettingsTest, DegreeDeadzoneDecimalPrecision)
{
  EXPECT_TRUE(HasDeadzoneDegreePrecision(std::wstring_view(L"-180"), L'.'));
  EXPECT_TRUE(HasDeadzoneDegreePrecision(std::wstring_view(L"1.2"), L'.'));
  EXPECT_TRUE(HasDeadzoneDegreePrecision(std::wstring_view(L"-1.23"), L'.'));
  EXPECT_FALSE(HasDeadzoneDegreePrecision(std::wstring_view(L"1.234"), L'.'));
  EXPECT_FALSE(HasDeadzoneDegreePrecision(std::wstring_view(L"1.230"), L'.'));
  EXPECT_TRUE(HasDeadzoneDegreePrecision(std::wstring_view(L"1,23"), L','));
  EXPECT_FALSE(HasDeadzoneDegreePrecision(std::wstring_view(L"1,234"), L','));
  EXPECT_FALSE(HasDeadzoneDegreePrecision(std::wstring_view(L"1e-3"), L'.'));
  EXPECT_FALSE(HasDeadzoneDegreePrecision(std::wstring_view(L"1E-3"), L'.'));
}

TEST_F(SettingsTest, DeadzoneSpinnerBoundariesAndSteps)
{
  EXPECT_TRUE(IsValidDeadzonePixels(0));
  EXPECT_TRUE(IsValidDeadzonePixels(16384));
  EXPECT_FALSE(IsValidDeadzonePixels(-1));
  EXPECT_FALSE(IsValidDeadzonePixels(16385));
  EXPECT_EQ(StepDeadzonePixels(42, 1), 43);
  EXPECT_EQ(StepDeadzonePixels(42, -1), 41);
  EXPECT_EQ(StepDeadzonePixels(0, -1), 0);
  EXPECT_EQ(StepDeadzonePixels(16384, 1), 16384);
  EXPECT_DOUBLE_EQ(StepDeadzoneDegrees(1.13, 1), 1.38);
  EXPECT_DOUBLE_EQ(StepDeadzoneDegrees(1.13, -1), 0.88);
  EXPECT_DOUBLE_EQ(StepDeadzoneDegrees(0.0, -1), 0.0);
  EXPECT_DOUBLE_EQ(StepDeadzoneDegrees(0.10, -1), 0.0);
  EXPECT_DOUBLE_EQ(StepDeadzoneDegrees(180.0, 1), 180.0);
  EXPECT_DOUBLE_EQ(StepDeadzoneDegrees(179.90, 1), 180.0);
}

TEST_F(SettingsTest, PixelDeadzoneUsesPhysicalDistancesAndThresholdBoundary)
{
  EXPECT_TRUE(IsWithinPixelDeadzone(6.0, 8.0, 2.0, 4.0, 4));
  EXPECT_FALSE(IsWithinPixelDeadzone(6.0, 8.0, 2.0, 4.0, 3));
  EXPECT_FALSE(IsWithinPixelDeadzone(6.0, 16.0, 2.0, 4.0, 5));
  EXPECT_TRUE(IsWithinPixelDeadzone(6.0, 16.0, 2.0, 4.0, 6));
  EXPECT_FALSE(IsWithinPixelDeadzone(0.0, 0.0, 2.0, 4.0, 0));
}

TEST_F(SettingsTest, DefaultPaddingIsResolvedOnlyWhenEnabled)
{
  Settings settings;
  settings.default_padding = { 4, 5, 6, 7 };
  auto& profile = settings.GetActiveProfileRef();
  profile.displays[0].padding = { 1, 2, 3, 4 };

  settings.ResolveActiveProfilePadding();

  EXPECT_EQ(profile.displays[0].padding.left, 4);
  EXPECT_EQ(profile.displays[0].padding.right, 5);
  EXPECT_EQ(profile.displays[0].padding.top, 6);
  EXPECT_EQ(profile.displays[0].padding.bottom, 7);
}

TEST_F(SettingsTest, CustomPaddingIsPreservedWhenDefaultIsDisabled)
{
  Settings settings;
  settings.default_padding = { 4, 5, 6, 7 };
  auto& profile = settings.GetActiveProfileRef();
  profile.use_default_padding = false;
  profile.displays[0].padding = { 1, 2, 3, 4 };

  settings.ResolveActiveProfilePadding();

  EXPECT_EQ(profile.displays[0].padding.left, 1);
  EXPECT_EQ(profile.displays[0].padding.right, 2);
  EXPECT_EQ(profile.displays[0].padding.top, 3);
  EXPECT_EQ(profile.displays[0].padding.bottom, 4);
}
