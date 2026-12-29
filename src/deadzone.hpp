#pragma once

#include <algorithm>
#include <cmath>
#include <string_view>

inline constexpr int kMaxDeadzonePixels = 16384;

inline bool
IsValidDeadzonePixels(int value)
{
  return value >= 0 && value <= kMaxDeadzonePixels;
}

inline int
StepDeadzonePixels(int value, int direction)
{
  return std::clamp(value + direction, 0, kMaxDeadzonePixels);
}

inline double
StepDeadzoneDegrees(double value, int direction)
{
  return std::clamp(std::round((value + direction * 0.25) * 100.0) / 100.0, 0.0, 180.0);
}

template<typename CharT>
inline bool
HasDeadzoneDegreePrecision(std::basic_string_view<CharT> text, CharT decimal_separator)
{
  if (text.find(static_cast<CharT>('e')) != text.npos ||
      text.find(static_cast<CharT>('E')) != text.npos) {
    return false;
  }
  const auto separator = text.find(decimal_separator);
  return separator == text.npos || text.size() - separator - 1 <= 2;
}

inline bool
IsValidDeadzoneDegrees(double value)
{
  return std::isfinite(value) && value >= 0.0 && value <= 180.0;
}

inline bool
IsWithinDegreeDeadzone(double distance, double threshold)
{
  return distance < std::abs(threshold);
}

inline bool
IsWithinPixelDeadzone(double delta_x, double delta_y, double scale_x, double scale_y, int threshold)
{
  return std::hypot(delta_x / scale_x, delta_y / scale_y) < threshold;
}
