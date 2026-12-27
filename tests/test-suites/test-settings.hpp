#include <gtest/gtest.h>

#include "hotkey.hpp"
#include "settings.hpp"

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
  EXPECT_NO_THROW(Settings::LoadFromFile());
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
