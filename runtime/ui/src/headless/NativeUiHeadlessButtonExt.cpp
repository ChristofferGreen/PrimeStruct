// Headless backend implementation of button extensions: SF Symbol icons, active toggle tint,
// semantic hex tint, and standalone dropdown menu attachment.

#include "NativeUiHeadlessState.h"

#include <cctype>
#include <cstdint>
#include <string>
#include <unordered_map>

using namespace primec::ui::headless;
using namespace primec::ui::headless::detail;

namespace {

struct ButtonExtState {
  std::string symbol;
  bool active = false;
  std::string tint;
  uint64_t menu = 0;
};

std::unordered_map<uint64_t, ButtonExtState> &buttonExtMap() {
  static std::unordered_map<uint64_t, ButtonExtState> map;
  return map;
}

Control *buttonOf(uint64_t handle) {
  Control *c = usable() ? control(handle) : nullptr;
  return c != nullptr && c->kind == Control::Kind::Button ? c : nullptr;
}

bool validOptionalHexColor(const char *colorHex) {
  if (colorHex == nullptr || *colorHex == '\0') {
    return true;
  }
  const std::string s(colorHex);
  if (s.front() != '#' || (s.size() != 7 && s.size() != 9)) {
    return false;
  }
  for (size_t i = 1; i < s.size(); ++i) {
    if (!std::isxdigit(static_cast<unsigned char>(s[i]))) {
      return false;
    }
  }
  return true;
}

bool attachedAsSubmenu(uint64_t menuHandle) {
  for (const auto &[id, other] : state().menus) {
    (void)id;
    for (const MenuEntry &entry : other.entries) {
      if (entry.kind == MenuEntry::Kind::Submenu && entry.child == menuHandle) {
        return true;
      }
    }
  }
  return false;
}

} // namespace

namespace primec::ui::headless {

namespace detail {
void resetButtonExtState() { buttonExtMap().clear(); }
} // namespace detail

std::string buttonSymbol(uint64_t button) {
  auto it = buttonExtMap().find(button);
  return it != buttonExtMap().end() ? it->second.symbol : std::string();
}

bool buttonActive(uint64_t button) {
  auto it = buttonExtMap().find(button);
  return it != buttonExtMap().end() && it->second.active;
}

std::string buttonTint(uint64_t button) {
  auto it = buttonExtMap().find(button);
  return it != buttonExtMap().end() ? it->second.tint : std::string();
}

uint64_t buttonMenu(uint64_t button) {
  auto it = buttonExtMap().find(button);
  return it != buttonExtMap().end() ? it->second.menu : 0;
}

} // namespace primec::ui::headless

extern "C" {

bool ps_ui_button_set_symbol(uint64_t button, const char *symbolName) {
  const std::string call =
      "ps_ui_button_set_symbol(" + std::to_string(button) + ", " + quote(symbolName) + ")";
  Control *c = buttonOf(button);
  if (c == nullptr) {
    return loggedFlag(call, false);
  }
  buttonExtMap()[button].symbol = (symbolName != nullptr) ? symbolName : "";
  return loggedFlag(call, true);
}

bool ps_ui_button_set_active(uint64_t button, bool active) {
  const std::string call =
      "ps_ui_button_set_active(" + std::to_string(button) + ", " + flag(active) + ")";
  Control *c = buttonOf(button);
  if (c == nullptr) {
    return loggedFlag(call, false);
  }
  buttonExtMap()[button].active = active;
  return loggedFlag(call, true);
}

bool ps_ui_button_set_tint(uint64_t button, const char *colorHex) {
  const std::string call =
      "ps_ui_button_set_tint(" + std::to_string(button) + ", " + quote(colorHex) + ")";
  Control *c = buttonOf(button);
  if (c == nullptr || !validOptionalHexColor(colorHex)) {
    return loggedFlag(call, false);
  }
  buttonExtMap()[button].tint = (colorHex != nullptr) ? colorHex : "";
  return loggedFlag(call, true);
}

bool ps_ui_button_set_menu(uint64_t button, uint64_t menuHandle) {
  const std::string call =
      "ps_ui_button_set_menu(" + std::to_string(button) + ", " + std::to_string(menuHandle) + ")";
  Control *c = buttonOf(button);
  if (c == nullptr) {
    return loggedFlag(call, false);
  }
  if (menuHandle == 0) {
    buttonExtMap()[button].menu = 0;
    return loggedFlag(call, true);
  }
  const Menu *m = menu(menuHandle);
  if (m == nullptr || m->inBar || attachedAsSubmenu(menuHandle)) {
    return loggedFlag(call, false);
  }
  buttonExtMap()[button].menu = menuHandle;
  return loggedFlag(call, true);
}

} // extern "C"
