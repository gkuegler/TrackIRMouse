#pragma once

#include <filesystem>

#include "settings/settings.hpp"

namespace settings_schema {

auto LoadFromFile(const std::filesystem::path& path) -> Settings;
auto DumpToFile(const std::filesystem::path& path, const Settings& settings) -> void;

} // namespace settings_schema
