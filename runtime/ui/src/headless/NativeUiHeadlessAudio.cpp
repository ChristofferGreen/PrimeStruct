// Players, waveforms and media scans of the headless backend (PS_UI_FEATURE_AUDIO).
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

uint64_t ps_ui_audio_create(void) {
  if (!usable()) {
    return loggedHandle("ps_ui_audio_create()", 0);
  }
  const uint64_t handle = newHandle();
  world().players[handle] = HeadlessPlayer{};
  return loggedHandle("ps_ui_audio_create()", handle);
}

} // extern "C"

namespace {
HeadlessPlayer *player(uint64_t handle) {
  if (!usable()) {
    return nullptr;
  }
  auto it = world().players.find(handle);
  return it != world().players.end() ? &it->second : nullptr;
}

void changeState(uint64_t handle, HeadlessPlayer &p, int32_t next) {
  if (p.state != next) {
    p.state = next;
    raise(PS_UI_EVENT_AUDIO, handle, next);
  }
}
} // namespace

extern "C" {

bool ps_ui_audio_open(uint64_t handle, const char *location) {
  HeadlessPlayer *p = player(handle);
  const std::string call =
      "ps_ui_audio_open(" + std::to_string(handle) + ", " + quote(location) + ")";
  if (p == nullptr || location == nullptr || *location == '\0') {
    return loggedFlag(call, false);
  }
  p->location = location;
  p->position = 0;
  const std::string record = recordOf(p->location);
  p->duration = std::atof(recordField(record, 10).c_str());
  const bool remote = p->location.rfind("http://", 0) == 0 || p->location.rfind("https://", 0) == 0;
  if (record.empty() && !remote) {
    changeState(handle, *p, PS_UI_AUDIO_FAILED);
    return loggedFlag(call, true);
  }
  if (p->duration <= 0) {
    p->duration = 180;
  }
  changeState(handle, *p, PS_UI_AUDIO_PLAYING);
  return loggedFlag(call, true);
}

bool ps_ui_audio_play(uint64_t handle) {
  HeadlessPlayer *p = player(handle);
  const bool ok = p != nullptr && !p->location.empty() && p->state != PS_UI_AUDIO_FAILED;
  if (ok) {
    if (p->state == PS_UI_AUDIO_ENDED) {
      p->position = 0;
    }
    changeState(handle, *p, PS_UI_AUDIO_PLAYING);
  }
  return loggedFlag("ps_ui_audio_play(" + std::to_string(handle) + ")", ok);
}

bool ps_ui_audio_pause(uint64_t handle) {
  HeadlessPlayer *p = player(handle);
  const bool ok = p != nullptr && p->state == PS_UI_AUDIO_PLAYING;
  if (ok) {
    changeState(handle, *p, PS_UI_AUDIO_PAUSED);
  }
  return loggedFlag("ps_ui_audio_pause(" + std::to_string(handle) + ")", ok);
}

bool ps_ui_audio_stop(uint64_t handle) {
  HeadlessPlayer *p = player(handle);
  const bool ok = p != nullptr;
  if (ok) {
    p->position = 0;
    changeState(handle, *p, p->location.empty() ? PS_UI_AUDIO_IDLE : PS_UI_AUDIO_PAUSED);
  }
  return loggedFlag("ps_ui_audio_stop(" + std::to_string(handle) + ")", ok);
}

bool ps_ui_audio_seek(uint64_t handle, double seconds) {
  HeadlessPlayer *p = player(handle);
  if (p == nullptr || std::isnan(seconds)) {
    return false;
  }
  p->position = std::clamp(seconds, 0.0, p->duration);
  return true;
}

bool ps_ui_audio_set_volume(uint64_t handle, double volume) {
  HeadlessPlayer *p = player(handle);
  if (p == nullptr || std::isnan(volume)) {
    return false;
  }
  p->volume = std::clamp(volume, 0.0, 1.0);
  return true;
}

int32_t ps_ui_audio_state(uint64_t handle) {
  const HeadlessPlayer *p = player(handle);
  return p != nullptr ? p->state : PS_UI_AUDIO_IDLE;
}

double ps_ui_audio_position(uint64_t handle) {
  const HeadlessPlayer *p = player(handle);
  return p != nullptr ? p->position : 0;
}

double ps_ui_audio_duration(uint64_t handle) {
  const HeadlessPlayer *p = player(handle);
  return p != nullptr ? p->duration : 0;
}

double ps_ui_audio_level(uint64_t handle, int32_t band, int32_t bands) {
  const HeadlessPlayer *p = player(handle);
  if (p == nullptr || p->state != PS_UI_AUDIO_PLAYING || bands < 1 || band < 0 || band >= bands) {
    return 0;
  }
  // A moving, plausible spectrum: louder lows, a beat, and a little motion per band.
  const double t = p->position;
  const double at = static_cast<double>(band) / bands;
  const double beat = 0.75 + 0.25 * std::sin(t * 2 * M_PI * 2.0);
  const double motion = 0.5 + 0.5 * std::sin(t * 5.3 + band * 1.7) * std::cos(t * 2.1 + band * 0.4);
  return std::clamp((0.95 - 0.6 * at) * beat * (0.45 + 0.55 * motion) * p->volume, 0.0, 1.0);
}

double ps_ui_audio_sample(uint64_t handle, int32_t index, int32_t count) {
  const HeadlessPlayer *p = player(handle);
  if (p == nullptr || p->state != PS_UI_AUDIO_PLAYING || count < 1 || index < 0 || index >= count) {
    return 0;
  }
  const double x = static_cast<double>(index) / count;
  return 0.6 * std::sin(x * 2 * M_PI * 3 + p->position * 9) *
         (0.6 + 0.4 * std::sin(x * 2 * M_PI * 11.0));
}

uint64_t ps_ui_waveform_create(const char *location, int32_t buckets) {
  const std::string where = location != nullptr ? location : "";
  const std::string call =
      "ps_ui_waveform_create(" + quote(location) + ", " + std::to_string(buckets) + ")";
  if (!usable() || buckets < 1 || where.empty()) {
    return loggedHandle(call, 0);
  }
  const uint64_t handle = newHandle();
  HeadlessWaveform waveform;
  if (where.rfind("http://", 0) == 0 || where.rfind("https://", 0) == 0) {
    // Only a file is read, as on a real backend: a stream has no loudness to show, and the event says so.
    world().waveforms[handle] = std::move(waveform);
    raise(PS_UI_EVENT_WAVEFORM, handle, 0);
    return loggedHandle(call, handle);
  }
  // A deterministic loudness curve: phrases, a quiet intro and outro, and detail from the name.
  for (int32_t i = 0; i < buckets; ++i) {
    const double x = static_cast<double>(i) / buckets;
    const double envelope = std::min(1.0, std::min(x * 8, (1 - x) * 6));
    const double phrase = 0.65 + 0.35 * std::sin(x * 2 * M_PI * (2 + hashUnit(where, 3) * 3));
    const double detail = 0.55 + 0.45 * hashUnit(where + std::to_string(i), 11);
    waveform.values.push_back(std::clamp(0.12 + 0.88 * envelope * phrase * detail, 0.0, 1.0));
  }
  world().waveforms[handle] = std::move(waveform);
  raise(PS_UI_EVENT_WAVEFORM, handle, 1);
  return loggedHandle(call, handle);
}

double ps_ui_waveform_value(uint64_t waveform, int32_t index) {
  if (!usable()) {
    return 0;
  }
  auto it = world().waveforms.find(waveform);
  if (it == world().waveforms.end() || index < 0 ||
      index >= static_cast<int32_t>(it->second.values.size())) {
    return 0;
  }
  return it->second.values[static_cast<size_t>(index)];
}

bool ps_ui_waveform_free(uint64_t waveform) {
  return usable() && world().waveforms.erase(waveform) > 0;
}

const char *ps_ui_media_tags(const char *path) {
  State &s = state();
  s.returnedText = usable() && path != nullptr ? recordOf(path) : std::string();
  return s.returnedText.c_str();
}

bool ps_ui_media_artwork(const char *path, const char *imagePath) {
  (void)path;
  (void)imagePath;
  return false;
}

uint64_t ps_ui_media_scan(const char *folder) {
  const std::string root = folder != nullptr ? folder : "";
  const std::string call = "ps_ui_media_scan(" + quote(folder) + ")";
  std::error_code error;
  if (!usable() || root.empty() || !fs::is_directory(root, error)) {
    return loggedHandle(call, 0);
  }
  const uint64_t handle = newHandle();
  std::vector<std::string> found;
  for (auto it = fs::recursive_directory_iterator(
           root, fs::directory_options::skip_permission_denied, error);
       it != fs::recursive_directory_iterator();
       it.increment(error)) {
    if (error) {
      break;
    }
    if (it->is_regular_file(error) && playable(it->path())) {
      found.push_back(it->path().string());
    }
  }
  std::sort(found.begin(), found.end());
  int32_t count = 0;
  for (const std::string &path : found) {
    const std::string record = recordOf(path);
    if (!record.empty()) {
      raise(PS_UI_EVENT_MEDIA_FOUND, handle, 0, record);
      ++count;
    }
  }
  raise(PS_UI_EVENT_MEDIA_DONE, handle, count);
  return loggedHandle(call, handle);
}

} // extern "C"
