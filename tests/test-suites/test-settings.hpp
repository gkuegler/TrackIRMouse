#include <gtest/gtest.h>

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
