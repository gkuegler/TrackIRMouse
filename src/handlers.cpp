#include "handlers.hpp"

#include "windows-wrapper.hpp"

#include <memory>

#include "deadzone.hpp"
#include "display.hpp"
#include "log.hpp"
#include "mouse-modes.hpp"
#include "settings/settings.hpp"
#include "types.hpp"
#include "win-monitor-info.hpp"

namespace handlers {

#include <cmath> // Required for sqrt() and pow()

template<typename T>
static double
CalculateEuclideanDistance2D(T x1, T y1, T x2, T y2)
{
  T dx = x2 - x1;
  T dy = y2 - y1;
  return std::sqrt(std::pow(dx, 2) + std::pow(dy, 2));
}

MouseHandler::MouseHandler(Profile p)
  : profile(p)
{
  const auto info = WinMonitorInfo();
  pixel_scale_x = info.short_to_pixels_ratio_x;
  pixel_scale_y = info.short_to_pixels_ratio_y;

  auto hardware_display_count = info.rectangles.size();
  auto user_display_count = profile.displays.size();

  if (hardware_display_count > user_display_count) {
    spdlog::error("Warning: More displays found that were specified by the user. This "
                  "should still work but will limit the mouse to only those displays "
                  "specified.\n{} monitors specified but {} monitors found",
                  user_display_count,
                  hardware_display_count);
  } else if (hardware_display_count < user_display_count) {
    throw std::runtime_error(std::format("Incompatible user config: {} monitors specified but {} "
                                         "monitors found",
                                         user_display_count,
                                         hardware_display_count));
  }

  std::vector<Display> displays_temp;

  // Build display objects
  for (size_t i = 0; i < profile.displays.size(); i++) {
    auto& d = profile.displays[i];
    auto& rect = info.rectangles[i];
    // transfer config data to internal strucuture
    Display display(rect, d.rotation, d.padding);
    display.setAbsBounds(info.top_left_point.x,
                         info.top_left_point.y,
                         info.short_to_pixels_ratio_x,
                         info.short_to_pixels_ratio_y);
    displays_temp.push_back(display);
  }

  displays = std::make_shared<std::vector<Display>>(displays_temp);
}

void
MouseHandler::SetCursorPosition(double x, double y)
{
  static MOUSEINPUT mi = { 0, 0,
                           0, MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | MOUSEEVENTF_VIRTUALDESK,
                           0, 0 };

  static INPUT ip = { INPUT_MOUSE, mi };

  // Windows structure takes a LONG, but I don't want to export the entire windows header into my
  // handler's header.
  assert(sizeof(LONG) == sizeof(long));

  const Point<long> pos{ static_cast<long>(x), static_cast<long>(y) };

  // Don't send mouse input if position didn't change.
  if (pos == last_pos_px) {
    return;
  }
  if (profile.GetDeadzoneMode() == DeadzoneMode::Pixels && has_last_pos_px &&
      IsWithinPixelDeadzone(static_cast<double>(pos.x) - last_pos_px.x,
                            static_cast<double>(pos.y) - last_pos_px.y,
                            pixel_scale_x,
                            pixel_scale_y,
                            profile.deadzone_threshold_px)) {
    return;
  }

  last_pos_px = pos;
  has_last_pos_px = true;

  ip.mi.dx = pos.x;
  ip.mi.dy = pos.y;

  if (0 == SendInput(1, &ip, sizeof(INPUT))) {
    spdlog::debug("SendInput was already blocked by another thread.");
  }

  return;
}

void
MouseHandler::HandleInput(const Degrees yaw, const Degrees pitch)
{
  static int last_screen = 0;
  static double last_x = 0;
  constexpr static const double small_pix_offset = 5;    // pixels
  constexpr static const double minimap_pix_offset = 60; // pixels

  // Dead Zone Calculation
  if (profile.GetDeadzoneMode() == DeadzoneMode::Degrees &&
      IsWithinDegreeDeadzone(
        CalculateEuclideanDistance2D<Degrees>(yaw, pitch, last_pos.yaw, last_pos.pitch),
        profile.deadzone_threshold)) {
    return;
  }

  last_pos = { yaw, pitch };

  if (is_normal_mode) {
    // Check if the head is pointing to a screen
    // The return statement is never reached if the head is pointing outside
    // the bounds of any of the screens.
    for (int i = 0; i < displays->size(); i++) {
      auto pos = (*displays)[i].get_cursor_coordinates(yaw, pitch);
      if (pos.contains) {
        SetCursorPosition(pos.x, pos.y);
        last_screen = i;
        last_x = pos.x;
        return; // head is pointing within display, move mouse and return
      }
    }
    // head did not point within any particular display, move on to next
    // section
  }
  // If the head is pointing outside of the bounds of a screen, the mouse
  // should snap to the breached edge. It could either be the pitch or the
  // yaw axis that is too great or too little.
  // Assume the pointer came from the last screen, just asign the mouse
  // position to the absolute limit from the screen it came from.
  double x;
  double y;

  Display& dlast = (*displays)[last_screen];
  const double left = dlast.rotation_boundaries.left;
  const double right = dlast.rotation_boundaries.right;
  const double top = dlast.rotation_boundaries.top;
  const double bottom = dlast.rotation_boundaries.bottom;

  if (yaw >= left) { // yaw is left of last used display
    x = dlast.get_padding_offset_from_edge(LEFT_EDGE);
  } else if (yaw <= right) { // yaw is right of last used display
    x = dlast.get_padding_offset_from_edge(RIGHT_EDGE);
  } else { // yaw within last display boundaries as normal
    x = dlast.get_horizontal_value(yaw);
  }

  if (pitch <= top) { // pitch is above last used display
    y = dlast.get_padding_offset_from_edge(TOP_EDGE);
  } else if (pitch >= bottom) { // pitch is below last used display
    y = dlast.get_padding_offset_from_edge(BOTTOM_EDGE);
  } else { // pitch within last display boundaries as normal
    y = dlast.get_vertical_value(pitch);
  }

  if (false == is_normal_mode) {
    switch (alt_mode) {
      case mouse_mode::scrollbar_left_small:
        x = dlast.get_inside_offset_from_edge(LEFT_EDGE, small_pix_offset);
        break;
      case mouse_mode::scrollbar_left_mini_map:
        x = dlast.get_inside_offset_from_edge(LEFT_EDGE, minimap_pix_offset);
        break;
      case mouse_mode::scrollbar_right_small:
        x = dlast.get_inside_offset_from_edge(RIGHT_EDGE, small_pix_offset);
        break;
      case mouse_mode::scrollbar_right_mini_map:
        x = dlast.get_inside_offset_from_edge(RIGHT_EDGE, minimap_pix_offset);
        break;
      case mouse_mode::scrollbar_hold_x:
        x = last_x;
        break;
      case mouse_mode::autocad_zoom:
        return;
      default:
        break;
    }
  }

  SetCursorPosition(x, y);
  return;
}

void
MouseHandler::SetAlternateMode(mouse_mode mode)
{
  alt_mode = mode;
};

} // namespace handlers
