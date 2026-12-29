#include "ui/graphic.hpp"

#include "windows-wrapper.hpp"
#include <wx/control.h>
#include <wx/tooltip.h>
#include <wx/wx.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "settings/settings.hpp"
#include "types.hpp"
#include "win-monitor-info.hpp"

namespace {
struct MonitorIdentity
{
  wxString name;
  wxString identifiers;
  bool built_in = false;
};

using MonitorIdentities = std::map<std::wstring, std::vector<MonitorIdentity>>;

// Falls back to the three-letter PNP code for vendors not in the table.
wxString
GetManufacturerName(UINT16 edid_id)
{
  static const std::map<std::string, std::string> names = {
    { "AAC", "AOC" },       { "ACI", "ASUS" },      { "ACR", "Acer" },     { "AOC", "AOC" },
    { "APP", "Apple" },     { "AUO", "AU Optronics" }, { "AUS", "ASUS" },  { "BNQ", "BenQ" },
    { "BOE", "BOE" },       { "CMN", "Innolux" },   { "DEL", "Dell" },     { "ENC", "EIZO" },
    { "GBT", "Gigabyte" },  { "GSM", "LG" },        { "HPN", "HP" },       { "HWP", "HP" },
    { "IVM", "iiyama" },    { "LEN", "Lenovo" },    { "LGD", "LG Display" }, { "MSI", "MSI" },
    { "NEC", "NEC" },       { "PHL", "Philips" },   { "SAM", "Samsung" },  { "SDC", "Samsung Display" },
    { "SHP", "Sharp" },     { "SNY", "Sony" },      { "VSC", "ViewSonic" }
  };

  // EDID stores the ID big-endian as three 5-bit letters, where 1 is 'A'.
  const unsigned int id = ((edid_id & 0xFF) << 8) | (edid_id >> 8);
  std::string code;
  for (const int shift : { 10, 5, 0 }) {
    const unsigned int letter = (id >> shift) & 0x1F;
    if (letter < 1 || letter > 26) {
      return "Unknown";
    }
    code += static_cast<char>('A' + letter - 1);
  }
  const auto found = names.find(code);
  return found != names.end() ? found->second : code;
}

MonitorIdentities
GetMonitorIdentities()
{
  UINT32 path_count = 0;
  UINT32 mode_count = 0;
  std::vector<DISPLAYCONFIG_PATH_INFO> paths;
  std::vector<DISPLAYCONFIG_MODE_INFO> modes;
  LONG status = ERROR_INSUFFICIENT_BUFFER;

  // Windows may change the display configuration between the two API calls.
  for (int attempt = 0; attempt < 3 && status == ERROR_INSUFFICIENT_BUFFER; ++attempt) {
    status = GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count);
    if (status != ERROR_SUCCESS) {
      break;
    }
    if (path_count == 0 || mode_count == 0) {
      spdlog::warn("Windows returned no active display paths or modes.");
      return {};
    }
    paths.resize(path_count);
    modes.resize(mode_count);
    status = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths.data(),
                                &mode_count, modes.data(), nullptr);
  }
  if (status != ERROR_SUCCESS) {
    spdlog::warn("Could not query display configuration (Windows error {}).", status);
    return {};
  }

  MonitorIdentities identities;
  for (UINT32 i = 0; i < path_count; ++i) {
    const auto& path = paths[i];
    DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
    source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
    source.header.size = sizeof(source);
    source.header.adapterId = path.sourceInfo.adapterId;
    source.header.id = path.sourceInfo.id;
    status = DisplayConfigGetDeviceInfo(&source.header);
    if (status != ERROR_SUCCESS) {
      spdlog::warn("Could not query display source name (Windows error {}).", status);
      continue;
    }

    DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
    target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
    target.header.size = sizeof(target);
    target.header.adapterId = path.targetInfo.adapterId;
    target.header.id = path.targetInfo.id;
    status = DisplayConfigGetDeviceInfo(&target.header);
    if (status != ERROR_SUCCESS) {
      spdlog::warn("Could not query monitor identity (Windows error {}).", status);
      continue;
    }

    MonitorIdentity identity;
    identity.name = target.monitorFriendlyDeviceName[0] ? wxString(target.monitorFriendlyDeviceName)
                                                        : wxString("Monitor name unavailable");
    identity.identifiers = target.flags.edidIdsValid
      ? wxString::Format("%s  Product: %04X",
                         GetManufacturerName(target.edidManufactureId),
                         static_cast<unsigned int>(target.edidProductCodeId))
      : wxString("Manufacturer and product IDs unavailable");
    identity.built_in =
      target.outputTechnology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL ||
      target.outputTechnology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED ||
      target.outputTechnology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED ||
      target.outputTechnology == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS;
    identities[source.viewGdiDeviceName].push_back(std::move(identity));
  }
  return identities;
}

std::wstring
GetMonitorDeviceName(const RectPixels& bounds)
{
  const RECT rect{ bounds.left, bounds.top, bounds.right, bounds.bottom };
  const HMONITOR monitor = MonitorFromRect(&rect, MONITOR_DEFAULTTONULL);
  if (!monitor) {
    spdlog::warn("Could not match display bounds to a Windows monitor.");
    return {};
  }
  MONITORINFOEXW info{};
  info.cbSize = sizeof(info);
  if (!GetMonitorInfoW(monitor, &info)) {
    spdlog::warn("Could not query Windows monitor information (error {}).", GetLastError());
    return {};
  }
  if (info.rcMonitor.left != rect.left || info.rcMonitor.top != rect.top ||
      info.rcMonitor.right != rect.right || info.rcMonitor.bottom != rect.bottom) {
    spdlog::warn("Display configuration changed while resolving monitor information.");
    return {};
  }
  return info.szDevice;
}

wxString
GetDisplayResolution(const std::wstring& device)
{
  if (device.empty()) {
    return "Resolution unavailable";
  }
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  if (!EnumDisplaySettingsW(device.c_str(), ENUM_CURRENT_SETTINGS, &mode)) {
    spdlog::warn("Could not query the current display mode.");
    return "Resolution unavailable";
  }
  return wxString::Format("%lux%lu", static_cast<unsigned long>(mode.dmPelsWidth),
                          static_cast<unsigned long>(mode.dmPelsHeight));
}
}

PanelDisplayGraphic::PanelDisplayGraphic(wxWindow* parent, Settings& s)
  : p_parent(parent)
  , settings(s)
  , wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE, "")
{
  Bind(wxEVT_PAINT, &PanelDisplayGraphic::OnPaint, this);
}

void
PanelDisplayGraphic::OnPaint(wxPaintEvent& evt)
{
  wxPaintDC dc(this);
  Render(dc);
}

/*
 * Here we do the actual rendering. I put it in a separate
 * method so that it can work no matter what type of DC
 * (e.g. wxPaintDC or wxClientDC) is user.
 */

void
PanelDisplayGraphic::Render(wxDC& dc)
{
  // set canvas space or querry space?
  // get monitor rectangles
  // normalize sizes?
  // find center of virt desktop?
  // draw rectangle
  // find correct bound in draw Pixels
  // multiply by multiplier or normalize to std size?
  // draw text inside each rectangle

  // get rect
  // normalize rect to height_
  // calc imaginary top left and top right of norm
  // get fitting coefficient
  // offset rec from imaginary top left
  // fit panel_ to imaginary and fitted height_ and width_
  // draw rectangles to panel_
  // draw text to panel_
  // make sure panel_ in centered?

  dc.DestroyClippingRegion();

  static constexpr int pad = 5;
  static const auto dark_blue = wxColor(71, 127, 255);
  static const auto light_blue = wxColor(173, 198, 255);
  static const auto dark_gray = wxColor(80, 80, 80);
  static const auto light_gray = wxColor(200, 200, 200);
  static const auto number_blue = wxColor(0, 60, 180);
  const auto text_heigt = dc.GetTextExtent("example").GetHeight();
  const auto half_text_height = text_heigt / 2;

  int client_width = 0;
  int client_height = 0;

  // Determine available space for graphic.
  wxSize area = this->GetClientSize();
  spdlog::debug("graphic: client height, client width -> {}x{}", client_height, client_width);

  // get array of monitor bounds
  const auto hdi = WinMonitorInfo();
  const auto usrDisplays = settings.GetActiveProfileRef().displays;
  const auto identities = GetMonitorIdentities();
  wxString tooltip;

  /* Note: I opt to use std::transform instead of modifying my container in place simply for the
   * ease of debugging.
   */

  // Normalize all coordinates to 0,0 as the top-left corner.
  std::vector<RectPixels> normalized = hdi.Normalize();

  const double xratio = static_cast<double>(area.GetWidth()) / hdi.desktop_width;
  const double yratio = static_cast<double>(area.GetHeight()) / hdi.desktop_height;
  const double ratio = std::min(xratio, yratio);

  // Scale rectangle so they fit in the drawing area, taking up all space
  // available.
  std::vector<RectPixels> scaled(normalized.size());

  std::transform(normalized.begin(), normalized.end(), scaled.begin(), [ratio](RectPixels r) {
    return RectPixels{ static_cast<Pixels>(r.left * ratio),
                       static_cast<Pixels>(r.right * ratio),
                       static_cast<Pixels>(r.top * ratio),
                       static_cast<Pixels>(r.bottom * ratio) };
  });

  for (int i = 0; i < scaled.size(); i++) {
    // Draw rectangle.
    auto r = wxRect();
    r.SetLeft(scaled[i].left);
    r.SetRight(scaled[i].right);
    r.SetTop(scaled[i].top);
    r.SetBottom(scaled[i].bottom);
    dc.SetBrush(light_gray);        // fill color
    dc.SetPen(wxPen(dark_gray, 3)); // outline
    dc.DrawRectangle(r);

    const bool userSpecifiedRotationAvailable = (i < usrDisplays.size());

    // Draw text labels
    const auto text_left = userSpecifiedRotationAvailable
                             ? wxString::Format(wxT("%0.2f"), usrDisplays[i].rotation.left)
                             : wxString("?");
    const auto text_right = userSpecifiedRotationAvailable
                              ? wxString::Format(wxT("%0.2f"), usrDisplays[i].rotation.right)
                              : wxString("?");
    const auto text_top = userSpecifiedRotationAvailable
                            ? wxString::Format(wxT("%0.2f"), usrDisplays[i].rotation.top)
                            : wxString("?");
    const auto text_bottom = userSpecifiedRotationAvailable
                               ? wxString::Format(wxT("%0.2f"), usrDisplays[i].rotation.bottom)
                               : wxString("?");

    // clang-format off
    const auto middleX = r.x + (r.GetWidth() / 2);
    const auto middleY = r.y + (r.height / 2);

    const int text_left_x = r.x + pad;
    const int text_left_y = middleY - half_text_height;

    const int text_right_x = r.GetRight() - pad - dc.GetTextExtent(text_right).GetWidth();
    const int text_right_y = middleY - half_text_height;

    const int text_top_x = middleX - (dc.GetTextExtent(text_top).GetWidth() / 2);
    const int text_top_y = r.y + pad;

    const int text_bottom_x = middleX - (dc.GetTextExtent(text_bottom).GetWidth() / 2);
    const int text_bottom_y = r.GetBottom() - pad - text_heigt;

    const auto text_center = wxString::Format(wxT("%d"), i);
    const wxFont number_font = dc.GetFont().Scaled(2.5f).Bold();
    wxCoord number_width = 0;
    wxCoord number_height = 0;
    dc.GetTextExtent(text_center, &number_width, &number_height, nullptr, nullptr, &number_font);
    const int text_center_x = middleX - (number_width / 2);
    const int text_center_y = middleY - number_height - 1;

    const auto& bounds = hdi.rectangles[i];
    const auto device = GetMonitorDeviceName(bounds);
    const auto resolution = GetDisplayResolution(device);
    const int resolution_x = middleX - (dc.GetTextExtent(resolution).GetWidth() / 2);
    const int resolution_y = middleY + 1;

    const auto found = identities.find(device);
    std::vector<MonitorIdentity> monitors;
    if (found != identities.end()) {
      monitors = found->second;
    } else {
      monitors.push_back({ "Monitor name unavailable", "Manufacturer and product IDs unavailable" });
    }
    tooltip += wxString::Format("Display %d: %s\n", i, resolution);
    for (const auto& monitor : monitors) {
      tooltip += monitor.name + "\n" + monitor.identifiers + "\n";
      if (monitor.built_in) {
        tooltip += "Built-in Display\n";
      }
    }

    dc.DrawText(text_left, text_left_x, text_left_y);
    dc.DrawText(text_right, text_right_x, text_right_y);
    dc.DrawText(text_top, text_top_x, text_top_y);
    dc.DrawText(text_bottom, text_bottom_x, text_bottom_y);
    {
      wxDCFontChanger font_changer(dc, number_font);
      wxDCTextColourChanger colour_changer(dc, number_blue);
      dc.DrawText(text_center, text_center_x, text_center_y);
    }
    dc.DrawText(resolution, resolution_x, resolution_y);
    // clang-format on

    // Details are below the side labels; leave room for the bottom rotation label.
    const int available_width = r.GetWidth() - 2 * pad;
    int detail_y = resolution_y + text_heigt;
    for (const auto& monitor : monitors) {
      const wxString label = monitor.built_in ? "Built-in Display" : "";
      for (const auto& line : { monitor.name, monitor.identifiers, label }) {
        if (line.empty()) {
          continue;
        }
        if (available_width > 0 && detail_y + text_heigt <= text_bottom_y - pad) {
          const wxString fitted = wxControl::Ellipsize(line, dc, wxELLIPSIZE_END, available_width);
          wxDCClipper clip(dc, r.x + pad, detail_y, available_width, text_heigt);
          dc.DrawText(fitted, middleX - dc.GetTextExtent(fitted).GetWidth() / 2, detail_y);
        }
        detail_y += text_heigt;
      }
    }
  }
  if (!GetToolTip() || GetToolTip()->GetTip() != tooltip) {
    SetToolTip(tooltip);
  }
}
