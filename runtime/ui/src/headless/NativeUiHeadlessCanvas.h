#pragma once

// The canvases, timers, images, players and requests of the headless native UI backend (PS_UI_FEATURE_CANVAS,
// PS_UI_FEATURE_AUDIO, PS_UI_FEATURE_HTTP), kept in the backend's State (NativeUiHeadlessState.h) and implemented in
// NativeUiHeadlessCanvas.cpp. A frame is kept as its list of drawing commands, which ps_ui_canvas_end turns into SVG
// text: the call log shows the frames and a test (or PS_UI_CANVAS_SNAPSHOTS) can write them as files to look at.
// Time is the timer events the backend delivers: each adds its timer's interval to the clock and moves a playing
// player on, so a scenario of ticks replays the same frames on every machine.

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace primec::ui::headless::detail {

struct CanvasCommand {
  enum class Kind {
    FillRect,
    StrokeRect,
    Gradient,
    Shadow,
    FillCircle,
    StrokeCircle,
    Line,
    Triangle,
    Text,
    Image,
    PushClip,
    PushTransform,
    Pop
  } kind = Kind::FillRect;
  double v[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  uint32_t color = 0;
  uint32_t second = 0;
  int32_t weight = 400;
  int32_t align = 0;
  bool flag = false;
  uint64_t image = 0;
  std::string text;
};

// A control on a canvas (ps_ui_canvas_place) and its frame in units.
struct PlacedControl {
  uint64_t widget = 0;
  double x = 0;
  double y = 0;
  double width = 0;
  double height = 0;
};

// An RGBA underlay (ps_ui_canvas_draw_rgba) embedded in SVG snapshots as a PNG data URI.
struct CanvasRgbaOverlay {
  double x = 0;
  double y = 0;
  double width = 0;
  double height = 0;
  std::string dataUri;
};

struct Canvas {
  uint64_t window = 0;
  std::vector<PlacedControl> placed; // in the order they were first placed
  std::vector<CanvasRgbaOverlay> overlays;
  bool underTitlebar = false;
  double width = 0; // in points
  double height = 0;
  // The design size of ps_ui_canvas_set_design: the canvas is `designWidth` units wide (0 for none, a unit is then a
  // point) and should be `designHeight` units high, which a change of scale keeps.
  double designWidth = 0;
  double designHeight = 0;
  double minHeight = 0;
  double maxHeight = 0;
  double minScale = 1;
  double maxScale = 1;
  int32_t cursor = 0;
  bool building = false;
  int32_t open = 0;                   // pushes not yet popped in the frame being described
  std::vector<CanvasCommand> pending; // the frame being described
  std::vector<CanvasCommand> shown;
  int32_t frames = 0;
};

struct HeadlessTimer {
  int32_t intervalMs = 0;
};

struct HeadlessImage {
  std::string path;
  uint32_t accent = 0;
  std::string dataUri; // the file as a data: URI, made the first time a frame shows it
};

struct HeadlessPlayer {
  std::string location;
  int32_t state = 0;
  double position = 0;
  double duration = 0;
  double volume = 1;
};

// An event a call raised, delivered at the next wait before the scripted actions.
struct ImmediateEvent {
  int32_t kind = 0;
  uint64_t widget = 0;
  int32_t command = 0;
  std::string text;
};

struct HeadlessWaveform {
  std::vector<double> values;
};

// What the canvas section of the backend keeps.
struct CanvasWorld {
  std::map<uint64_t, Canvas> canvases;
  std::map<uint64_t, HeadlessTimer> timers;
  std::map<uint64_t, HeadlessImage> images;
  std::map<uint64_t, HeadlessPlayer> players;
  std::map<uint64_t, HeadlessWaveform> waveforms;
  std::vector<ImmediateEvent> immediate; // oldest first
  double clockMs = 0;
  double scrollX = 0; // the distance of the current PS_UI_EVENT_SCROLL
  double scrollY = 0;
  std::string
      snapshotFolder; // PS_UI_CANVAS_SNAPSHOTS: where `snap:NAME` writes the shown frame as NAME.svg
  bool scriptLoaded = false;
  int32_t scriptCanvas =
      1; // the canvas the script acts on, counted from 1 in the order they were made
  int32_t missingStatus =
      404; // the status of a request no fixture answers (the script's `status:N`)
  uint64_t uuids = 0;
  double httpTimeout = 30; // ps_ui_http_set_timeout
};

// Forgets the canvas of a window that closes and takes its controls (ps_ui_canvas_place) off it.
void dropCanvasOfWindow(uint64_t window);
// Tells the program that the keyboard went from `before` to `after` when either is a plain text field.
void fieldFocusMoved(uint64_t before, uint64_t after);

} // namespace primec::ui::headless::detail
