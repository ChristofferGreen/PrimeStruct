// The canvas section of the headless native UI backend (NativeUiHeadlessCanvas.h): canvases, timers, images,
// players, waveforms, media scans and HTTP requests.
//
// Two environment variables let a compiled program run a scripted session on this backend, the way the snapshot
// harness drives the AppKit one:
// - PS_UI_CANVAS_SCRIPT holds entries separated by ';', queued when the first canvas is made and played against it:
//   `tick:N` (N timer events), `size:W:H` (the window resized), `down:X:Y[:CLICKS[:MODS]]`, `up:X:Y[:CLICKS[:MODS]]`,
//   `move:X:Y[:BUTTON]`, `leave`, `wheel:DY[:X:Y]`, `key:K[:MODS]` (a PS_UI_KEY_* or a code point), `ended` (the
//   playing track reaches its end), `snap:NAME` (writes the shown frame as NAME.svg) and `quit`; `pref:key=1`,
//   `pint:key=3` and `plist:key=a,b` store preferences before the program reads them. `canvas:N` turns what follows
//   to the Nth canvas (another window), `command:ID` is a menu command, `field:N:TEXT`, `submit:N` and `focus:N` type
//   into, press Return in and give the keyboard to the Nth control on the canvas (ps_ui_canvas_place), and
//   `status:N` is the status of the requests that no fixture answers from there on (404 at first, 0: no answer).
// - PS_UI_CANVAS_SNAPSHOTS names the folder `snap` writes to.
// Media files are described by sidecars, since this backend decodes no audio: `<file>.tags` holds the record of
// ps_ui_media_tags with '|' between the fields, and `<image>.accent` the accent of an image as RRGGBB. Without them a
// record comes from the file's name and folders. PS_UI_HTTP_FIXTURES names a folder whose files answer requests by the
// path of their URL (a file named for the path and the query first, see fixtureFor); PS_UI_DATA_DIR and
// PS_UI_MUSIC_DIR name the data and music folders.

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

namespace {

// The points of the window per unit of the canvas, and the canvas's size in units (ps_ui_canvas_set_design).
double scaleOf(const Canvas &canvas) {
  return canvas.designWidth > 0 && canvas.width > 0 ? canvas.width / canvas.designWidth : 1;
}

double unitWidth(const Canvas &canvas) {
  return canvas.designWidth > 0 ? canvas.designWidth : canvas.width;
}

double unitHeight(const Canvas &canvas) {
  const double scale = scaleOf(canvas);
  if (canvas.designWidth > 0 && std::fabs(canvas.height - canvas.designHeight * scale) < 1) {
    return canvas.designHeight;
  }
  return canvas.height / scale;
}

Canvas *canvasOf(uint64_t handle) {
  if (!usable()) {
    return nullptr;
  }
  auto it = world().canvases.find(handle);
  return it != world().canvases.end() ? &it->second : nullptr;
}

// A canvas that is describing a frame.
Canvas *building(uint64_t handle) {
  Canvas *c = canvasOf(handle);
  return c != nullptr && c->building ? c : nullptr;
}

bool add(uint64_t handle, CanvasCommand command) {
  Canvas *c = building(handle);
  if (c == nullptr) {
    return false;
  }
  c->pending.push_back(std::move(command));
  return true;
}

// --- SVG -------------------------------------------------------------------------------------------------------

std::string fill(uint32_t color) {
  char buffer[64];
  std::snprintf(buffer,
                sizeof buffer,
                "#%02x%02x%02x",
                (color >> 24) & 0xff,
                (color >> 16) & 0xff,
                (color >> 8) & 0xff);
  std::string out = buffer;
  const uint32_t alpha = color & 0xff;
  if (alpha != 0xff) {
    out += "\" fill-opacity=\"" + number(alpha / 255.0);
  }
  return out;
}

std::string stroke(uint32_t color) {
  char buffer[64];
  std::snprintf(buffer,
                sizeof buffer,
                "#%02x%02x%02x",
                (color >> 24) & 0xff,
                (color >> 16) & 0xff,
                (color >> 8) & 0xff);
  std::string out = buffer;
  const uint32_t alpha = color & 0xff;
  if (alpha != 0xff) {
    out += "\" stroke-opacity=\"" + number(alpha / 255.0);
  }
  return out;
}

std::string stopColor(uint32_t color) {
  char buffer[96];
  std::snprintf(buffer,
                sizeof buffer,
                "stop-color=\"#%02x%02x%02x\" stop-opacity=\"%s\"",
                (color >> 24) & 0xff,
                (color >> 16) & 0xff,
                (color >> 8) & 0xff,
                number((color & 0xff) / 255.0).c_str());
  return buffer;
}

std::string escaped(const std::string &text) {
  std::string out;
  for (const char ch : text) {
    switch (ch) {
    case '&':
      out += "&amp;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    case '"':
      out += "&quot;";
      break;
    default:
      out += ch;
    }
  }
  return out;
}

// The file as a data: URI, so a frame's SVG carries its pictures (viewers refuse files outside the SVG's folder).
std::string dataUriOf(const std::string &path) {
  const std::string bytes = readFile(path);
  std::string mime = "image/png";
  if (bytes.size() > 2 && static_cast<unsigned char>(bytes[0]) == 0xff &&
      static_cast<unsigned char>(bytes[1]) == 0xd8) {
    mime = "image/jpeg";
  } else if (bytes.rfind("GIF", 0) == 0) {
    mime = "image/gif";
  }
  static const char *const Alphabet =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out = "data:" + mime + ";base64,";
  size_t i = 0;
  for (; i + 2 < bytes.size(); i += 3) {
    const uint32_t n = (static_cast<unsigned char>(bytes[i]) << 16) |
                       (static_cast<unsigned char>(bytes[i + 1]) << 8) |
                       static_cast<unsigned char>(bytes[i + 2]);
    out += Alphabet[(n >> 18) & 63];
    out += Alphabet[(n >> 12) & 63];
    out += Alphabet[(n >> 6) & 63];
    out += Alphabet[n & 63];
  }
  if (i < bytes.size()) {
    uint32_t n = static_cast<unsigned char>(bytes[i]) << 16;
    if (i + 1 < bytes.size()) {
      n |= static_cast<unsigned char>(bytes[i + 1]) << 8;
    }
    out += Alphabet[(n >> 18) & 63];
    out += Alphabet[(n >> 12) & 63];
    out += i + 1 < bytes.size() ? Alphabet[(n >> 6) & 63] : '=';
    out += '=';
  }
  return out;
}

std::string rectAttributes(const double *v) {
  std::string out = "x=\"" + number(v[0]) + "\" y=\"" + number(v[1]) + "\" width=\"" +
                    number(std::max(0.0, v[2])) + "\" height=\"" + number(std::max(0.0, v[3])) +
                    "\"";
  if (v[4] > 0) {
    out += " rx=\"" + number(v[4]) + "\"";
  }
  return out;
}

double estimatedWidth(double size, int32_t weight, const std::string &text);

std::string svgOf(const Canvas &canvas) {
  std::string defs;
  std::string body;
  int32_t ids = 0;
  int32_t depth = 0;
  for (const CanvasRgbaOverlay &overlay : canvas.overlays) {
    if (!overlay.dataUri.empty() && overlay.width > 0 && overlay.height > 0) {
      body += "<image href=\"" + overlay.dataUri + "\" x=\"" + number(overlay.x) + "\" y=\"" +
              number(overlay.y) + "\" width=\"" + number(overlay.width) + "\" height=\"" +
              number(overlay.height) + "\" preserveAspectRatio=\"none\"/>\n";
    }
  }
  for (const CanvasCommand &c : canvas.shown) {
    const double *v = c.v;
    switch (c.kind) {
    case CanvasCommand::Kind::FillRect:
      body += "<rect " + rectAttributes(v) + " fill=\"" + fill(c.color) + "\"/>\n";
      break;
    case CanvasCommand::Kind::StrokeRect:
      body += "<rect " + rectAttributes(v) + " fill=\"none\" stroke-width=\"" + number(v[5]) +
              "\" stroke=\"" + stroke(c.color) + "\"/>\n";
      break;
    case CanvasCommand::Kind::Gradient: {
      const std::string id = "g" + std::to_string(++ids);
      defs += "<linearGradient id=\"" + id + "\" x1=\"0\" y1=\"0\" x2=\"" + (c.flag ? "0" : "1") +
              "\" y2=\"" + (c.flag ? "1" : "0") + "\"><stop offset=\"0\" " + stopColor(c.color) +
              "/><stop offset=\"1\" " + stopColor(c.second) + "/></linearGradient>\n";
      body += "<rect " + rectAttributes(v) + " fill=\"url(#" + id + ")\"/>\n";
      break;
    }
    case CanvasCommand::Kind::Shadow: {
      const std::string id = "f" + std::to_string(++ids);
      defs += "<filter id=\"" + id +
              "\" x=\"-50%\" y=\"-50%\" width=\"200%\" height=\"200%\"><feGaussianBlur "
              "stdDeviation=\"" +
              number(v[5] / 2) + "\"/></filter>\n";
      double moved[5] = {v[0], v[1] + v[6], v[2], v[3], v[4]};
      body += "<rect " + rectAttributes(moved) + " fill=\"" + fill(c.color) + "\" filter=\"url(#" +
              id + ")\"/>\n";
      break;
    }
    case CanvasCommand::Kind::FillCircle:
      body += "<circle cx=\"" + number(v[0]) + "\" cy=\"" + number(v[1]) + "\" r=\"" +
              number(v[2]) + "\" fill=\"" + fill(c.color) + "\"/>\n";
      break;
    case CanvasCommand::Kind::StrokeCircle:
      body += "<circle cx=\"" + number(v[0]) + "\" cy=\"" + number(v[1]) + "\" r=\"" +
              number(v[2]) + "\" fill=\"none\" stroke-width=\"" + number(v[3]) + "\" stroke=\"" +
              stroke(c.color) + "\"/>\n";
      break;
    case CanvasCommand::Kind::Line:
      body += "<line x1=\"" + number(v[0]) + "\" y1=\"" + number(v[1]) + "\" x2=\"" + number(v[2]) +
              "\" y2=\"" + number(v[3]) + "\" stroke-width=\"" + number(v[4]) +
              "\" stroke-linecap=\"round\" stroke=\"" + stroke(c.color) + "\"/>\n";
      break;
    case CanvasCommand::Kind::Triangle:
      body += "<polygon points=\"" + number(v[0]) + "," + number(v[1]) + " " + number(v[2]) + "," +
              number(v[3]) + " " + number(v[4]) + "," + number(v[5]) + "\" fill=\"" +
              fill(c.color) + "\"/>\n";
      break;
    case CanvasCommand::Kind::Text: {
      const char *anchor = c.align == PS_UI_ALIGN_CENTER  ? "middle"
                           : c.align == PS_UI_ALIGN_RIGHT ? "end"
                                                          : "start";
      // Letter spacing also follows the last letter: centred and right-aligned text moves back by that much.
      double x = v[0];
      if (v[3] != 0 && c.align == PS_UI_ALIGN_CENTER) {
        x += v[3] / 2;
      } else if (v[3] != 0 && c.align == PS_UI_ALIGN_RIGHT) {
        x += v[3];
      }
      std::string spacing;
      if (v[3] != 0) {
        spacing = "\" letter-spacing=\"" + number(v[3]);
      }
      body += "<text x=\"" + number(x) + "\" y=\"" + number(v[1]) + "\" font-size=\"" +
              number(v[2]) + "\" font-weight=\"" + std::to_string(c.weight) + "\" text-anchor=\"" +
              anchor + spacing + "\" fill=\"" + fill(c.color) + "\" xml:space=\"preserve\">" +
              escaped(c.text) + "</text>\n";
      break;
    }
    case CanvasCommand::Kind::Image: {
      std::string uri;
      {
        std::lock_guard<std::mutex> lock(progressBridge().imageMutex);
        auto it = world().images.find(c.image);
        if (it == world().images.end()) {
          break;
        }
        if (it->second.dataUri.empty()) {
          it->second.dataUri = dataUriOf(it->second.path);
        }
        uri = it->second.dataUri;
      }
      const std::string id = "c" + std::to_string(++ids);
      defs += "<clipPath id=\"" + id + "\"><rect " + rectAttributes(v) + "/></clipPath>\n";
      body += "<image href=\"" + uri + "\" x=\"" + number(v[0]) + "\" y=\"" + number(v[1]) +
              "\" width=\"" + number(v[2]) + "\" height=\"" + number(v[3]) +
              "\" preserveAspectRatio=\"xMidYMid slice\" clip-path=\"url(#" + id +
              ")\" opacity=\"" + number(v[5]) + "\"/>\n";
      break;
    }
    case CanvasCommand::Kind::PushClip: {
      const std::string id = "c" + std::to_string(++ids);
      defs += "<clipPath id=\"" + id + "\"><rect " + rectAttributes(v) + "/></clipPath>\n";
      body += "<g clip-path=\"url(#" + id + ")\">\n";
      ++depth;
      break;
    }
    case CanvasCommand::Kind::PushTransform:
      body += "<g transform=\"translate(" + number(v[0]) + " " + number(v[1]) + ") rotate(" +
              number(v[2] * 180.0 / M_PI) + ")\">\n";
      ++depth;
      break;
    case CanvasCommand::Kind::Pop:
      if (depth > 0) {
        body += "</g>\n";
        --depth;
      }
      break;
    }
  }
  while (depth-- > 0) {
    body += "</g>\n";
  }
  // The controls on the canvas, above what it draws: a text field shows its text, a dot for each character of a
  // secure one, or its placeholder fainter; a field that is not plain gets a frame.
  for (const PlacedControl &placed : canvas.placed) {
    const Control *field = control(placed.widget);
    if (field == nullptr) {
      continue;
    }
    const bool plain = field->plainSize > 0;
    const double size = plain ? field->plainSize : 13;
    const uint32_t color = plain ? field->plainColor : 0x1c1c1eff;
    const double box[5] = {placed.x, placed.y, placed.width, placed.height, 0};
    if (!plain) {
      const double framed[5] = {placed.x, placed.y, placed.width, placed.height, 5};
      body += "<rect " + rectAttributes(framed) + " fill=\"#ffffff\" stroke=\"#b8b8bd\"/>\n";
    }
    std::string shown = field->text;
    if (field->secure) {
      shown.clear();
      for (size_t i = 0; i < field->text.size(); ++i) {
        if ((static_cast<unsigned char>(field->text[i]) & 0xc0) != 0x80) {
          shown += "\xe2\x80\xa2";
        }
      }
    }
    const bool empty = shown.empty();
    const uint32_t ink =
        empty ? ((color & 0xffffff00u) | static_cast<uint32_t>((color & 0xff) * 0.34)) : color;
    const std::string id = "c" + std::to_string(++ids);
    const double left = placed.x + (plain ? 0 : 6);
    const double baseline = placed.y + placed.height / 2 + size * 0.36;
    defs += "<clipPath id=\"" + id + "\"><rect " + rectAttributes(box) + "/></clipPath>\n";
    // The caret after text is a glyph of the same line, so it stands where the text ends whatever font draws it.
    const bool focused = state().focusedWidget == placed.widget;
    body += "<g clip-path=\"url(#" + id + ")\"><text x=\"" + number(left) + "\" y=\"" +
            number(baseline) + "\" font-size=\"" + number(size) + "\" fill=\"" + fill(ink) +
            "\" xml:space=\"preserve\">" + escaped(empty ? field->placeholder : shown) +
            (focused && !empty ? "<tspan dx=\"0.5\" font-weight=\"200\">|</tspan>" : "") +
            "</text>";
    if (focused && empty) {
      body += "<rect x=\"" + number(left) + "\" y=\"" +
              number(placed.y + placed.height / 2 - size * 0.62) + "\" width=\"1.2\" height=\"" +
              number(size * 1.24) + "\" fill=\"" + fill(color) + "\"/>";
    }
    body += "</g>\n";
  }
  // The picture is the window's size in points; its view box is the canvas in units, which scales a design.
  return "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + number(canvas.width) +
         "\" height=\"" + number(canvas.height) + "\" viewBox=\"0 0 " + number(unitWidth(canvas)) +
         " " + number(unitHeight(canvas)) +
         "\" font-family=\"-apple-system, 'SF Pro Text', Inter, 'Helvetica Neue', Arial, "
         "sans-serif\" "
         "style=\"font-variant-numeric: tabular-nums\">\n<defs>\n" +
         defs + "</defs>\n" + body + "</svg>\n";
}

// The width of `text` in the system font, from typical advance widths (in ems) of SF Pro: the headless backend has no
// fonts, and a program only needs a width that grows the way a real one does.
double estimatedWidth(double size, int32_t weight, const std::string &text) {
  double ems = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    const unsigned char ch = static_cast<unsigned char>(text[i]);
    if ((ch & 0xc0) == 0x80) {
      continue;
    }
    if (ch >= 0x80) {
      ems += 0.6;
    } else if (ch == ' ') {
      ems += 0.27;
    } else if (ch >= '0' && ch <= '9') {
      ems += 0.6;
    } else if (std::string_view("iljI.,:;'|!").find(static_cast<char>(ch)) !=
               std::string_view::npos) {
      ems += 0.26;
    } else if (std::string_view("mwMW").find(static_cast<char>(ch)) != std::string_view::npos) {
      ems += 0.86;
    } else if (ch >= 'A' && ch <= 'Z') {
      ems += 0.67;
    } else {
      ems += 0.53;
    }
  }
  return ems * size * (1.0 + (weight - 400) / 2000.0);
}

size_t letterCount(const std::string &text) {
  size_t count = 0;
  for (const char ch : text) {
    if ((static_cast<unsigned char>(ch) & 0xc0) != 0x80) {
      ++count;
    }
  }
  return count;
}

// --- The canvas script -----------------------------------------------------------------------------------------

void queueScript() {
  CanvasWorld &w = world();
  if (w.scriptLoaded) {
    return;
  }
  w.scriptLoaded = true;
  w.snapshotFolder = envText("PS_UI_CANVAS_SNAPSHOTS");
  const std::string script = envText("PS_UI_CANVAS_SCRIPT");
  for (const std::string &entry : split(script, ';')) {
    if (entry.empty()) {
      continue;
    }
    const std::vector<std::string> fields = split(entry, ':');
    // Preferences the program finds already stored: `pref:key=1`, `pint:key=3`, `plist:key=a,b`.
    if (fields[0] == "pref" || fields[0] == "pint" || fields[0] == "plist") {
      const std::string rest = entry.substr(fields[0].size() + 1);
      const size_t equals = rest.find('=');
      const std::string key = rest.substr(0, equals);
      const std::string value =
          equals == std::string::npos ? std::string() : rest.substr(equals + 1);
      State &s = state();
      if (fields[0] == "pref") {
        s.prefs[key] = value == "1";
      } else if (fields[0] == "pint") {
        s.intPrefs[key] = std::atoi(value.c_str());
      } else {
        s.listPrefs[key] = value.empty() ? std::vector<std::string>() : split(value, ',');
      }
      continue;
    }
    if (fields[0] == "quit") {
      Action a;
      a.kind = Action::Kind::Quit;
      enqueueAction(std::move(a));
      continue;
    }
    int32_t repeat = 1;
    if (fields[0] == "tick" && fields.size() > 1) {
      repeat = std::max(1, std::atoi(fields[1].c_str()));
    }
    for (int32_t i = 0; i < repeat; ++i) {
      Action a;
      a.kind = Action::Kind::Canvas;
      a.text = entry;
      enqueueAction(std::move(a));
    }
  }
}

double field(const std::vector<std::string> &fields, size_t index, double fallback = 0) {
  return index < fields.size() && !fields[index].empty() ? std::atof(fields[index].c_str())
                                                         : fallback;
}

// The canvas the script acts on: the first one until `canvas:N` names another.
uint64_t firstCanvas() {
  int32_t left = world().scriptCanvas;
  for (const auto &[handle, canvas] : world().canvases) {
    if (--left <= 0) {
      return handle;
    }
  }
  return world().canvases.empty() ? 0 : world().canvases.begin()->first;
}

// The `number`th control on the script's canvas, counted from 1; 0 for none.
uint64_t placedControl(int32_t number) {
  const Canvas *canvas = canvasOf(firstCanvas());
  if (canvas == nullptr || number < 1 || static_cast<size_t>(number) > canvas->placed.size()) {
    return 0;
  }
  return canvas->placed[static_cast<size_t>(number) - 1].widget;
}

void advancePlayers(double ms) {
  for (auto &[handle, player] : world().players) {
    if (player.state != PS_UI_AUDIO_PLAYING) {
      continue;
    }
    player.position += ms / 1000.0;
    if (player.duration > 0 && player.position >= player.duration) {
      player.position = player.duration;
      player.state = PS_UI_AUDIO_ENDED;
      raise(PS_UI_EVENT_AUDIO, handle, PS_UI_AUDIO_ENDED);
    }
  }
}

void writeSnapshot(const std::string &name) {
  const Canvas *canvas = canvasOf(firstCanvas());
  if (canvas == nullptr || world().snapshotFolder.empty()) {
    return;
  }
  fs::create_directories(world().snapshotFolder);
  std::ofstream out(fs::path(world().snapshotFolder) / (name + ".svg"), std::ios::binary);
  out << svgOf(*canvas);
}

} // namespace

namespace primec::ui::headless::detail {

void dropCanvasOfWindow(uint64_t window) {
  CanvasWorld &w = world();
  for (auto it = w.canvases.begin(); it != w.canvases.end();) {
    if (it->second.window != window) {
      ++it;
      continue;
    }
    for (const PlacedControl &placed : it->second.placed) {
      if (Control *held = control(placed.widget)) {
        held->ownerWindow = 0;
      }
      if (state().focusedWidget == placed.widget) {
        state().focusedWidget = 0;
      }
    }
    it = w.canvases.erase(it);
  }
  w.scriptCanvas = 1;
}

void fieldFocusMoved(uint64_t before, uint64_t after) {
  if (before == after) {
    return;
  }
  const Control *lost = control(before);
  const Control *got = control(after);
  if (lost != nullptr && lost->plainSize > 0) {
    raise(PS_UI_EVENT_TEXT_FIELD_FOCUS, before, 0);
  }
  if (got != nullptr && got->plainSize > 0) {
    raise(PS_UI_EVENT_TEXT_FIELD_FOCUS, after, 1);
  }
}

bool deliverImmediateCanvasEvent() {
  CanvasWorld &w = world();
  if (w.immediate.empty() || !usable()) {
    return false;
  }
  ImmediateEvent event = w.immediate.front();
  w.immediate.erase(w.immediate.begin());
  setEvent(event.kind, 0, event.widget, event.command, event.text);
  return true;
}

bool deliverCanvasAction(const Action &action) {
  State &s = state();
  CanvasWorld &w = world();
  const std::vector<std::string> fields = split(action.text, ':');
  const std::string &key = fields[0];
  const uint64_t handle = firstCanvas();
  Canvas *canvas = canvasOf(handle);
  if (key == "snap") {
    writeSnapshot(fields.size() > 1 ? fields[1] : "frame");
    return false;
  }
  // `canvas:N`: what follows acts on the Nth canvas, as when the user works in another window.
  if (key == "canvas") {
    w.scriptCanvas = std::max(1, static_cast<int32_t>(field(fields, 1, 1)));
    return false;
  }
  // `command:ID`: a menu command.
  if (key == "command") {
    setEvent(PS_UI_EVENT_COMMAND, 0, 0, static_cast<int32_t>(field(fields, 1)));
    return true;
  }
  // `status:N`: the status of the requests that no fixture answers from here on (0: nothing answered).
  if (key == "status") {
    w.missingStatus = static_cast<int32_t>(field(fields, 1, 404));
    return false;
  }
  // `field:N:TEXT` types TEXT into the Nth control of the canvas, `submit:N` presses Return in it, and `focus:N`
  // gives it the keyboard (`focus:0` gives the keyboard back to the canvas).
  if (key == "field" || key == "submit" || key == "focus") {
    const int32_t number = static_cast<int32_t>(field(fields, 1));
    const uint64_t widget = placedControl(number);
    Control *target = control(widget);
    if (key == "focus") {
      const uint64_t before = s.focusedWidget;
      s.focusedWidget = target != nullptr ? widget : handle;
      fieldFocusMoved(before, s.focusedWidget);
      return false;
    }
    if (target == nullptr) {
      return false;
    }
    if (key == "field") {
      const size_t rest = key.size() + 1 + (fields.size() > 1 ? fields[1].size() + 1 : 0);
      target->text = rest <= action.text.size() ? action.text.substr(rest) : std::string();
      setEvent(PS_UI_EVENT_TEXT_FIELD_CHANGED,
               canvas != nullptr ? canvas->window : 0,
               widget,
               0,
               target->text);
      return true;
    }
    setEvent(PS_UI_EVENT_TEXT_FIELD_SUBMITTED,
             canvas != nullptr ? canvas->window : 0,
             widget,
             0,
             target->text);
    return true;
  }
  if (key == "tick") {
    if (w.timers.empty()) {
      return false;
    }
    const auto &[timer, info] = *w.timers.begin();
    w.clockMs += info.intervalMs;
    advancePlayers(info.intervalMs);
    if (deliverImmediateCanvasEvent()) {
      // The end of a track comes first; the tick is lost, as a busy timer's is.
      return true;
    }
    setEvent(PS_UI_EVENT_TIMER, 0, timer);
    return true;
  }
  if (key == "ended") {
    for (auto &[player, info] : w.players) {
      if (info.state == PS_UI_AUDIO_PLAYING) {
        info.position = info.duration;
        info.state = PS_UI_AUDIO_ENDED;
        setEvent(PS_UI_EVENT_AUDIO, 0, player, PS_UI_AUDIO_ENDED);
        return true;
      }
    }
    return false;
  }
  if (canvas == nullptr) {
    return false;
  }
  InputFields input;
  input.x = static_cast<int32_t>(field(fields, 1));
  input.y = static_cast<int32_t>(field(fields, 2));
  int32_t kind = PS_UI_EVENT_NONE;
  if (key == "size") {
    // The window's new size in points. With a design size a new width is a new scale (the height in units is kept,
    // as when a user drags a corner) and a new height alone is a new height in units.
    const double width = field(fields, 1, canvas->width);
    const double height = field(fields, 2, canvas->height);
    if (canvas->designWidth > 0) {
      if (width != canvas->width) {
        const double scale =
            std::clamp(width / canvas->designWidth, canvas->minScale, canvas->maxScale);
        canvas->width = std::round(canvas->designWidth * scale);
        canvas->height = std::round(canvas->designHeight * scale);
      } else {
        const double scale = scaleOf(*canvas);
        canvas->designHeight = std::clamp(height / scale, canvas->minHeight, canvas->maxHeight);
        canvas->height = std::round(canvas->designHeight * scale);
      }
    } else {
      canvas->width = width;
      canvas->height = height;
    }
    if (Window *w = liveWindow(canvas->window)) {
      w->state.width = static_cast<int32_t>(canvas->width);
      w->state.height = static_cast<int32_t>(canvas->height);
    }
    setEvent(PS_UI_EVENT_CANVAS_RESIZE, canvas->window, handle);
    return true;
  }
  // Positions and wheel distances are given in points, as a user's are, and reach the program in units.
  const double scale = scaleOf(*canvas);
  input.x = static_cast<int32_t>(std::lround(field(fields, 1) / scale));
  input.y = static_cast<int32_t>(std::lround(field(fields, 2) / scale));
  if (key == "down" || key == "up") {
    kind = key == "down" ? PS_UI_EVENT_MOUSE_DOWN : PS_UI_EVENT_MOUSE_UP;
    // The button is the primary one unless a fifth part names another (1 for the secondary, a right click).
    input.button =
        fields.size() > 5 ? static_cast<int32_t>(field(fields, 5)) : PS_UI_BUTTON_PRIMARY;
    input.clickCount = static_cast<int32_t>(field(fields, 3, 1));
    input.modifiers = static_cast<int32_t>(field(fields, 4));
  } else if (key == "move") {
    kind = PS_UI_EVENT_POINTER_MOVE;
    input.button = fields.size() > 3 ? static_cast<int32_t>(field(fields, 3)) : PS_UI_BUTTON_NONE;
  } else if (key == "leave") {
    kind = PS_UI_EVENT_POINTER_LEAVE;
  } else if (key == "wheel") {
    kind = PS_UI_EVENT_SCROLL;
    input.x = static_cast<int32_t>(std::lround(field(fields, 2) / scale));
    input.y = static_cast<int32_t>(std::lround(field(fields, 3) / scale));
  } else if (key == "key") {
    kind = PS_UI_EVENT_KEY_DOWN;
    input.x = 0;
    input.y = 0;
    input.key = static_cast<int32_t>(field(fields, 1));
    input.modifiers = static_cast<int32_t>(field(fields, 2));
  } else {
    return false;
  }
  setEvent(kind, canvas->window, handle);
  s.eventInput = input;
  if (kind == PS_UI_EVENT_SCROLL) {
    w.scrollX = 0;
    w.scrollY = field(fields, 1) / scaleOf(*canvas);
  }
  return true;
}

} // namespace primec::ui::headless::detail

extern "C" {

uint64_t ps_ui_canvas_create(uint64_t window, bool underTitlebar) {
  const std::string call =
      "ps_ui_canvas_create(" + std::to_string(window) + ", " + flag(underTitlebar) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  if (w == nullptr) {
    return loggedHandle(call, 0);
  }
  for (const auto &[handle, canvas] : world().canvases) {
    if (canvas.window == window) {
      return loggedHandle(call, handle);
    }
  }
  const uint64_t handle = newHandle();
  Canvas canvas;
  canvas.window = window;
  canvas.underTitlebar = underTitlebar;
  canvas.width = w->state.width;
  canvas.height = w->state.height;
  world().canvases[handle] = canvas;
  queueScript();
  return loggedHandle(call, handle);
}

double ps_ui_canvas_width(uint64_t canvas) {
  const Canvas *c = canvasOf(canvas);
  return c != nullptr ? unitWidth(*c) : 0;
}

double ps_ui_canvas_height(uint64_t canvas) {
  const Canvas *c = canvasOf(canvas);
  return c != nullptr ? unitHeight(*c) : 0;
}

bool ps_ui_canvas_set_design(uint64_t canvas,
                             double width,
                             double height,
                             double minHeight,
                             double maxHeight,
                             double minScale,
                             double maxScale) {
  const std::string call = "ps_ui_canvas_set_design(" + std::to_string(canvas) + ", " +
                           number(width) + ", " + number(height) + ")";
  Canvas *c = canvasOf(canvas);
  if (c == nullptr || !(width >= 1) || !(minHeight >= 1) || !(maxHeight >= minHeight) ||
      !(minScale > 0) || !(maxScale >= minScale) || std::isnan(height)) {
    return loggedFlag(call, false);
  }
  const double scale = std::clamp(c->width / width, minScale, maxScale);
  c->designWidth = width;
  c->designHeight = std::clamp(height, minHeight, maxHeight);
  c->minHeight = minHeight;
  c->maxHeight = maxHeight;
  c->minScale = minScale;
  c->maxScale = maxScale;
  c->width = std::round(width * scale);
  c->height = std::round(c->designHeight * scale);
  if (Window *w = liveWindow(c->window)) {
    w->state.width = static_cast<int32_t>(c->width);
    w->state.height = static_cast<int32_t>(c->height);
  }
  return loggedFlag(call, true);
}

bool ps_ui_canvas_begin(uint64_t canvas) {
  Canvas *c = canvasOf(canvas);
  if (c == nullptr) {
    return false;
  }
  c->building = true;
  c->open = 0;
  c->pending.clear();
  return true;
}

bool ps_ui_canvas_end(uint64_t canvas) {
  Canvas *c = building(canvas);
  if (c == nullptr) {
    return loggedFlag("ps_ui_canvas_end(" + std::to_string(canvas) + ")", false);
  }
  c->building = false;
  c->shown = std::move(c->pending);
  c->pending.clear();
  ++c->frames;
  return logged("ps_ui_canvas_end(" + std::to_string(canvas) + ")",
                true,
                "frame " + std::to_string(c->frames) + ", " + std::to_string(c->shown.size()) +
                    " commands");
}

bool ps_ui_canvas_fill_rect(uint64_t canvas,
                            double x,
                            double y,
                            double width,
                            double height,
                            double radius,
                            uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::FillRect;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_stroke_rect(uint64_t canvas,
                              double x,
                              double y,
                              double width,
                              double height,
                              double radius,
                              double lineWidth,
                              uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::StrokeRect;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius, c.v[5] = lineWidth;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_fill_gradient(uint64_t canvas,
                                double x,
                                double y,
                                double width,
                                double height,
                                double radius,
                                uint64_t from,
                                uint64_t to,
                                bool vertical) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Gradient;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius;
  c.color = static_cast<uint32_t>(from);
  c.second = static_cast<uint32_t>(to);
  c.flag = vertical;
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_shadow(uint64_t canvas,
                         double x,
                         double y,
                         double width,
                         double height,
                         double radius,
                         double blur,
                         double offsetY,
                         uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Shadow;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius, c.v[5] = blur,
  c.v[6] = offsetY;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_fill_circle(
    uint64_t canvas, double cx, double cy, double radius, uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::FillCircle;
  c.v[0] = cx, c.v[1] = cy, c.v[2] = radius;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_stroke_circle(
    uint64_t canvas, double cx, double cy, double radius, double lineWidth, uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::StrokeCircle;
  c.v[0] = cx, c.v[1] = cy, c.v[2] = radius, c.v[3] = lineWidth;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_line(
    uint64_t canvas, double x1, double y1, double x2, double y2, double lineWidth, uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Line;
  c.v[0] = x1, c.v[1] = y1, c.v[2] = x2, c.v[3] = y2, c.v[4] = lineWidth;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_fill_triangle(uint64_t canvas,
                                double x1,
                                double y1,
                                double x2,
                                double y2,
                                double x3,
                                double y3,
                                uint64_t color) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Triangle;
  c.v[0] = x1, c.v[1] = y1, c.v[2] = x2, c.v[3] = y2, c.v[4] = x3, c.v[5] = y3;
  c.color = static_cast<uint32_t>(color);
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_text(uint64_t canvas,
                       double x,
                       double y,
                       double size,
                       int32_t weight,
                       uint64_t color,
                       int32_t align,
                       double tracking,
                       const char *text) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Text;
  c.v[0] = x, c.v[1] = y, c.v[2] = size, c.v[3] = tracking;
  c.weight = weight;
  c.color = static_cast<uint32_t>(color);
  c.align = align;
  c.text = text != nullptr ? text : "";
  return add(canvas, std::move(c));
}

double ps_ui_canvas_text_width(
    uint64_t canvas, double size, int32_t weight, double tracking, const char *text) {
  if (canvasOf(canvas) == nullptr) {
    return 0;
  }
  const std::string value = text != nullptr ? text : "";
  return estimatedWidth(size, weight, value) +
         tracking * std::max(0.0, static_cast<double>(letterCount(value)) - 1);
}

bool ps_ui_canvas_image(uint64_t canvas,
                        uint64_t image,
                        double x,
                        double y,
                        double width,
                        double height,
                        double radius,
                        double opacity) {
  {
    std::lock_guard<std::mutex> lock(progressBridge().imageMutex);
    if (world().images.count(image) == 0) {
      return false;
    }
  }
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::Image;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius, c.v[5] = opacity;
  c.image = image;
  return add(canvas, std::move(c));
}

bool ps_ui_canvas_push_clip(
    uint64_t canvas, double x, double y, double width, double height, double radius) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::PushClip;
  c.v[0] = x, c.v[1] = y, c.v[2] = width, c.v[3] = height, c.v[4] = radius;
  if (!add(canvas, std::move(c))) {
    return false;
  }
  ++building(canvas)->open;
  return true;
}

bool ps_ui_canvas_push_transform(uint64_t canvas, double dx, double dy, double angle) {
  CanvasCommand c;
  c.kind = CanvasCommand::Kind::PushTransform;
  c.v[0] = dx, c.v[1] = dy, c.v[2] = angle;
  if (!add(canvas, std::move(c))) {
    return false;
  }
  ++building(canvas)->open;
  return true;
}

bool ps_ui_canvas_pop(uint64_t canvas) {
  Canvas *c = building(canvas);
  if (c == nullptr || c->open == 0) {
    return false;
  }
  --c->open;
  CanvasCommand command;
  command.kind = CanvasCommand::Kind::Pop;
  c->pending.push_back(std::move(command));
  return true;
}

bool ps_ui_canvas_set_cursor(uint64_t canvas, int32_t cursor) {
  Canvas *c = canvasOf(canvas);
  if (c == nullptr || cursor < PS_UI_CURSOR_ARROW || cursor > PS_UI_CURSOR_CROSSHAIR) {
    return false;
  }
  c->cursor = cursor;
  return true;
}

bool ps_ui_canvas_focus(uint64_t canvas) {
  const bool ok = canvasOf(canvas) != nullptr;
  if (ok) {
    const uint64_t before = state().focusedWidget;
    state().focusedWidget = canvas;
    fieldFocusMoved(before, canvas);
  }
  return loggedFlag("ps_ui_canvas_focus(" + std::to_string(canvas) + ")", ok);
}

bool ps_ui_canvas_popup_menu(uint64_t canvas, uint64_t menuHandle, double x, double y) {
  // Nobody is there to choose: the call is logged, and a script chooses with `command:ID`.
  const bool ok = canvasOf(canvas) != nullptr && menu(menuHandle) != nullptr && !std::isnan(x) &&
                  !std::isnan(y);
  return loggedFlag("ps_ui_canvas_popup_menu(" + std::to_string(canvas) + ", " +
                        std::to_string(menuHandle) + ", " + number(x) + ", " + number(y) + ")",
                    ok);
}

double ps_ui_canvas_scale(uint64_t canvas) {
  const Canvas *c = canvasOf(canvas);
  return c != nullptr ? scaleOf(*c) : 0;
}

bool ps_ui_canvas_place(
    uint64_t canvas, uint64_t widget, double x, double y, double width, double height) {
  const std::string call = "ps_ui_canvas_place(" + std::to_string(canvas) + ", " +
                           std::to_string(widget) + ", " + number(x) + ", " + number(y) + ", " +
                           number(width) + ", " + number(height) + ")";
  Canvas *c = canvasOf(canvas);
  Control *target = c != nullptr ? control(widget) : nullptr;
  if (target == nullptr || target->parent != 0 ||
      (target->ownerWindow != 0 && target->ownerWindow != c->window)) {
    return loggedFlag(call, false);
  }
  for (const auto &[other, record] : world().canvases) {
    const bool holds =
        std::any_of(record.placed.begin(),
                    record.placed.end(),
                    [widget](const PlacedControl &placed) { return placed.widget == widget; });
    if (holds && other != canvas) {
      return loggedFlag(call, false);
    }
  }
  auto at = std::find_if(c->placed.begin(), c->placed.end(), [widget](const PlacedControl &placed) {
    return placed.widget == widget;
  });
  if (!(width > 0) || !(height > 0)) {
    if (at != c->placed.end()) {
      c->placed.erase(at);
    }
    target->ownerWindow = 0;
    if (state().focusedWidget == widget) {
      state().focusedWidget = canvas;
      fieldFocusMoved(widget, canvas);
    }
    return loggedFlag(call, true);
  }
  if (at == c->placed.end()) {
    c->placed.push_back(PlacedControl{widget, x, y, width, height});
  } else {
    *at = PlacedControl{widget, x, y, width, height};
  }
  target->ownerWindow = c->window;
  return loggedFlag(call, true);
}

} // extern "C"
