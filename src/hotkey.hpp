#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "windows-wrapper.hpp"

#include "log.hpp"

enum HotKeyId
/*  Windows : For applications this must be between 0 and 0xBFFF */
{
  HOTKEY_ID_SCROLL_ALTERNATE = 5,
  HOTKEY_ID_SCROLL_ALTERNATE_SECOND = 6,
};

struct HotkeySpec
{
  UINT modifiers = 0;
  UINT key = 0;
  std::string key_name;
};

struct NamedHotkey
{
  std::string name;
  UINT key;
};

inline const std::vector<NamedHotkey>&
GetValidHotkeys()
{
  static const std::vector<NamedHotkey> keys = [] {
    std::vector<NamedHotkey> result;
    for (int i = 1; i <= 24; ++i) {
      result.push_back({ "F" + std::to_string(i), static_cast<UINT>(VK_F1 + i - 1) });
    }
    for (char key = 'A'; key <= 'Z'; ++key) {
      result.push_back({ std::string(1, key), static_cast<UINT>(key) });
    }
    for (char key = '0'; key <= '9'; ++key) {
      result.push_back({ std::string(1, key), static_cast<UINT>(key) });
    }
    const std::vector<NamedHotkey> named = {
      { "Numpad 0", VK_NUMPAD0 }, { "Numpad 1", VK_NUMPAD1 },
      { "Numpad 2", VK_NUMPAD2 }, { "Numpad 3", VK_NUMPAD3 },
      { "Numpad 4", VK_NUMPAD4 }, { "Numpad 5", VK_NUMPAD5 },
      { "Numpad 6", VK_NUMPAD6 }, { "Numpad 7", VK_NUMPAD7 },
      { "Numpad 8", VK_NUMPAD8 }, { "Numpad 9", VK_NUMPAD9 },
      { "Numpad Decimal", VK_DECIMAL }, { "Numpad Divide", VK_DIVIDE },
      { "Numpad Multiply", VK_MULTIPLY }, { "Numpad Minus", VK_SUBTRACT },
      { "Numpad Plus", VK_ADD },
      { "` ~", VK_OEM_3 }, { "- _", VK_OEM_MINUS }, { "= +", VK_OEM_PLUS },
      { "[ {", VK_OEM_4 }, { "] }", VK_OEM_6 }, { "\\ |", VK_OEM_5 },
      { "; :", VK_OEM_1 }, { "' \"", VK_OEM_7 },
      { ", <", VK_OEM_COMMA }, { ". >", VK_OEM_PERIOD }, { "/ ?", VK_OEM_2 },
      { "Space", VK_SPACE },
    };
    result.insert(result.end(), named.begin(), named.end());
    return result;
  }();
  return keys;
}

inline std::optional<HotkeySpec>
ParseHotkey(std::string_view name)
{
  HotkeySpec spec;
  const auto consume = [&name, &spec](std::string_view prefix, UINT modifier) {
    if (name.starts_with(prefix)) {
      name.remove_prefix(prefix.size());
      spec.modifiers |= modifier;
    }
  };
  consume("Ctrl+", MOD_CONTROL);
  consume("Alt+", MOD_ALT);
  consume("Shift+", MOD_SHIFT);
  consume("Win+", MOD_WIN);

  for (const auto& named : GetValidHotkeys()) {
    if (name == named.name) {
      spec.key = named.key;
      spec.key_name = named.name;
      return spec;
    }
  }
  return std::nullopt;
}

/**
 * Map a desktop-wide windows hotkey for the current user.
 * Uses the winwows RegisterHotKey API to register a hotkey with the OS.
 * This limits the use of distinguishing between 'key-up' and 'key-down' events.
 */
class GlobalHotkey
{
public:
  int hk_id = 0;

  GlobalHotkey(){};
  GlobalHotkey(HWND hWnd, int hk_id, UINT modifier, UINT virtual_keycode)
    : hWnd_(hWnd)
    , hk_id(hk_id)
  {
    if (RegisterHotKey(hWnd, hk_id, modifier, virtual_keycode)) {
      is_registered_ = true;
    }
  }

  ~GlobalHotkey()
  {
    if (is_registered_) {
      UnregisterHotKey(hWnd_, hk_id);
    }
  }

  bool IsRegistered() const { return is_registered_; }

private:
  HWND hWnd_ = NULL;
  bool is_registered_ = false;
};
