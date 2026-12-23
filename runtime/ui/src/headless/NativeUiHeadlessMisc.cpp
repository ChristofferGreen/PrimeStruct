// Text field styling, links, scroll deltas, window sizes, timers, images and folders of the headless backend.
// Apart from NativeUiHeadlessCanvas.cpp so that file stays under the source size limit.

#include "NativeUiHeadlessCanvasHelpers.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace primec::ui::headless::detail;

namespace fs = std::filesystem;

extern "C" {

bool ps_ui_text_field_set_plain(uint64_t field, double size, uint64_t color) {
  const std::string call = "ps_ui_text_field_set_plain(" + std::to_string(field) + ", " +
                           number(size) + ", " + std::to_string(color) + ")";
  Control *target = usable() ? control(field) : nullptr;
  if (target == nullptr || target->kind != Control::Kind::TextField || !(size >= 1)) {
    return loggedFlag(call, false);
  }
  target->plainSize = size;
  target->plainColor = static_cast<uint32_t>(color);
  return loggedFlag(call, true);
}

uint64_t ps_ui_secure_field_create(const char *placeholder, const char *initialText) {
  const std::string call = "ps_ui_secure_field_create(" + quote(placeholder) + ")";
  if (!usable()) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::TextField;
  created.secure = true;
  created.placeholder = placeholder != nullptr ? placeholder : "";
  created.text = initialText != nullptr ? initialText : "";
  return loggedHandle(call, handle);
}

bool ps_ui_open_url(const char *url) {
  const std::string address = url != nullptr ? url : "";
  const bool web = address.rfind("http://", 0) == 0 || address.rfind("https://", 0) == 0;
  return loggedFlag("ps_ui_open_url(" + quote(url) + ")", usable() && web);
}

bool ps_ui_http_set_timeout(double seconds) {
  const bool ok = usable() && seconds >= 1 && seconds <= 300;
  if (ok) {
    world().httpTimeout = seconds;
  }
  return loggedFlag("ps_ui_http_set_timeout(" + number(seconds) + ")", ok);
}

double ps_ui_event_scroll_x(void) {
  return usable() && state().eventKind == PS_UI_EVENT_SCROLL ? world().scrollX : 0;
}

double ps_ui_event_scroll_y(void) {
  return usable() && state().eventKind == PS_UI_EVENT_SCROLL ? world().scrollY : 0;
}

bool ps_ui_window_set_content_size(uint64_t window, int32_t width, int32_t height) {
  const std::string call = "ps_ui_window_set_content_size(" + std::to_string(window) + ", " +
                           std::to_string(width) + ", " + std::to_string(height) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  if (w == nullptr || width < 0 || height < 0) {
    return loggedFlag(call, false);
  }
  w->state.width = width;
  w->state.height = height;
  for (auto &[handle, canvas] : world().canvases) {
    if (canvas.window == window) {
      canvas.width = width;
      canvas.height = height;
    }
  }
  return loggedFlag(call, true);
}

bool ps_ui_window_set_size_limits(
    uint64_t window, int32_t minWidth, int32_t minHeight, int32_t maxWidth, int32_t maxHeight) {
  const bool ok = usable() && liveWindow(window) != nullptr && minWidth >= 0 && minHeight >= 0 &&
                  maxWidth >= minWidth && maxHeight >= minHeight;
  return loggedFlag("ps_ui_window_set_size_limits(" + std::to_string(window) + ")", ok);
}

uint64_t ps_ui_timer_start(int32_t intervalMs) {
  const std::string call = "ps_ui_timer_start(" + std::to_string(intervalMs) + ")";
  if (!usable() || intervalMs < 1) {
    return loggedHandle(call, 0);
  }
  const uint64_t handle = newHandle();
  world().timers[handle] = HeadlessTimer{intervalMs};
  return loggedHandle(call, handle);
}

bool ps_ui_timer_stop(uint64_t timer) {
  const bool ok = usable() && world().timers.erase(timer) > 0;
  return loggedFlag("ps_ui_timer_stop(" + std::to_string(timer) + ")", ok);
}

double ps_ui_clock_ms(void) {
  return usable() ? world().clockMs : 0;
}

double ps_ui_unix_time(void) {
  // The first day of 2000 and the time the timers have counted: the same on every run.
  return 946684800.0 + (usable() ? world().clockMs / 1000.0 : 0);
}

uint64_t ps_ui_image_load(const char *path) {
  const std::string location = path != nullptr ? path : "";
  const std::string call = "ps_ui_image_load(" + quote(path) + ")";
  ProgressBridge &bridge = progressBridge();
  const bool ready = bridge.initialized.load(std::memory_order_acquire) &&
                     !bridge.quitting.load(std::memory_order_acquire);
  if (!ready || !fs::is_regular_file(location)) {
    return !calledOffOwnerThread() ? loggedHandle(call, 0) : 0;
  }
  HeadlessImage image;
  image.path = location;
  const std::string accent = readFile(location + ".accent");
  if (accent.size() >= 6) {
    image.accent =
        (static_cast<uint32_t>(std::strtoul(accent.substr(0, 6).c_str(), nullptr, 16)) << 8) | 0xff;
  } else {
    // A saturated color of its own for each image.
    const double hue = hashUnit(location, 7) * 6.0;
    const int sector = static_cast<int>(hue);
    const double f = hue - sector;
    const double q = 1 - f;
    double r = 0, g = 0, b = 0;
    switch (sector % 6) {
    case 0:
      r = 1, g = f, b = 0;
      break;
    case 1:
      r = q, g = 1, b = 0;
      break;
    case 2:
      r = 0, g = 1, b = f;
      break;
    case 3:
      r = 0, g = q, b = 1;
      break;
    case 4:
      r = f, g = 0, b = 1;
      break;
    default:
      r = 1, g = 0, b = q;
      break;
    }
    auto channel = [](double v) { return static_cast<uint32_t>(60 + v * 160); };
    image.accent = (channel(r) << 24) | (channel(g) << 16) | (channel(b) << 8) | 0xff;
  }
  const uint64_t handle = state().nextHandle.fetch_add(1, std::memory_order_relaxed);
  {
    std::lock_guard<std::mutex> lock(progressBridge().imageMutex);
    world().images[handle] = std::move(image);
  }
  return !calledOffOwnerThread() ? loggedHandle(call, handle) : handle;
}

bool ps_ui_image_free(uint64_t image) {
  ProgressBridge &bridge = progressBridge();
  if (!bridge.initialized.load(std::memory_order_acquire) ||
      bridge.quitting.load(std::memory_order_acquire)) {
    return false;
  }
  std::lock_guard<std::mutex> lock(progressBridge().imageMutex);
  return world().images.erase(image) > 0;
}

uint64_t ps_ui_image_accent(uint64_t image) {
  ProgressBridge &bridge = progressBridge();
  if (!bridge.initialized.load(std::memory_order_acquire) ||
      bridge.quitting.load(std::memory_order_acquire)) {
    return 0;
  }
  std::lock_guard<std::mutex> lock(progressBridge().imageMutex);
  auto it = world().images.find(image);
  return it != world().images.end() ? it->second.accent : 0;
}

const char *ps_ui_data_folder(void) {
  State &s = state();
  if (!usable()) {
    s.returnedText.clear();
    return s.returnedText.c_str();
  }
  std::string folder = envText("PS_UI_DATA_DIR");
  if (folder.empty()) {
    folder = (fs::current_path() / ".ps_ui_data").string();
  }
  std::error_code ignored;
  fs::create_directories(folder, ignored);
  s.returnedText = folder;
  return s.returnedText.c_str();
}

const char *ps_ui_music_folder(void) {
  State &s = state();
  s.returnedText = usable() ? envText("PS_UI_MUSIC_DIR") : std::string();
  return s.returnedText.c_str();
}

} // extern "C"
