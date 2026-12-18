// Displays on the headless backend (PS_UI_FEATURE_DISPLAY): the nodes a program adds are kept as a tree tests read back,
// and the user's click on a box is a scripted action.

#include "NativeUiHeadlessState.h"

#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiHeadless.h"
#include "primec/ui/TextPosition.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

using namespace primec::ui::headless::detail;

namespace primec::ui::headless {
void recordScenario(const std::string &entry);
std::string encodeScenarioText(const std::string &text);

void pushDisplayClick(uint64_t displayHandle, std::string id) {
  recordScenario("dclick:" + std::to_string(displayHandle) + ":" + encodeScenarioText(id));
  Action action;
  action.kind = Action::Kind::DisplayClick;
  action.handle = displayHandle;
  action.text = std::move(id);
  enqueueAction(std::move(action));
}

void pushDisplayResize(uint64_t displayHandle, int32_t width) {
  recordScenario("dresize:" + std::to_string(displayHandle) + ":" + std::to_string(width));
  std::lock_guard<std::mutex> lock(progressBridge().mutex);
  for (Action &waiting : state().actions) {
    if (waiting.kind == Action::Kind::DisplayResize && waiting.handle == displayHandle) {
      waiting.command = width;
      return;
    }
  }
  Action action;
  action.kind = Action::Kind::DisplayResize;
  action.handle = displayHandle;
  action.command = width;
  state().actions.push_back(std::move(action));
}

uint64_t windowDisplay(uint64_t window) {
  const auto found = state().windows.find(window);
  return found != state().windows.end() ? found->second.display : 0;
}

namespace {
const char *kindName(DisplayNode::Kind kind) {
  switch (kind) {
  case DisplayNode::Kind::Box:
    return "box";
  case DisplayNode::Kind::Label:
    return "label";
  case DisplayNode::Kind::Badge:
    return "badge";
  }
  return "box";
}

void appendNode(const Display &shown, uint64_t handle, int depth, std::vector<std::string> &lines) {
  const DisplayNode &node = shown.nodes.at(handle);
  std::string line(static_cast<size_t>(depth) * 2, ' ');
  line += kindName(node.kind);
  line += " " + std::to_string(node.x) + "," + std::to_string(node.y) + " " +
          std::to_string(node.width) + "x" + std::to_string(node.height) + " " + node.color;
  if (node.kind == DisplayNode::Kind::Box) {
    if (!node.id.empty()) {
      line += " id=" + node.id;
    }
  } else {
    line += " \"" + node.text + "\"";
  }
  if (!node.tooltip.empty()) {
    line += " tooltip=\"" + node.tooltip + "\"";
  }
  lines.push_back(line);
  for (const uint64_t child : shown.order) {
    if (shown.nodes.at(child).parent == handle) {
      appendNode(shown, child, depth + 1, lines);
    }
  }
}
} // namespace

std::vector<std::string> displayNodes(uint64_t displayHandle) {
  std::vector<std::string> lines;
  const Display *shown = displayEvenClosed(displayHandle);
  if (shown == nullptr) {
    return lines;
  }
  for (const uint64_t handle : shown->order) {
    if (shown->nodes.at(handle).parent == 0) {
      appendNode(*shown, handle, 0, lines);
    }
  }
  return lines;
}

std::pair<int32_t, int32_t> displaySize(uint64_t displayHandle) {
  const Display *shown = displayEvenClosed(displayHandle);
  return shown != nullptr ? std::make_pair(shown->width, shown->height) : std::make_pair(0, 0);
}

} // namespace primec::ui::headless

namespace primec::ui::headless::detail {

void dropWindowDisplay(uint64_t window) {
  const auto found = state().windows.find(window);
  if (found == state().windows.end() || found->second.display == 0) {
    return;
  }
  if (Display *shown = displayEvenClosed(found->second.display)) {
    shown->closed = true;
  }
}

bool displayHasClickable(const Display &shown, const std::string &id) {
  if (id.empty()) {
    return false;
  }
  for (const auto &entry : shown.nodes) {
    if (entry.second.kind == DisplayNode::Kind::Box && entry.second.id == id) {
      return true;
    }
  }
  return false;
}

namespace {
uint64_t addNode(const std::string &call,
                 DisplayNode::Kind kind,
                 uint64_t displayHandle,
                 uint64_t parent,
                 int32_t x,
                 int32_t y,
                 int32_t width,
                 int32_t height,
                 const char *color,
                 const char *text) {
  Display *shown = usable() ? display(displayHandle) : nullptr;
  uint64_t handle = 0;
  const bool parentOk = parent == 0 || (shown != nullptr && shown->nodes.count(parent) != 0 &&
                                        shown->nodes.at(parent).kind == DisplayNode::Kind::Box);
  if (shown != nullptr && parentOk && width >= 0 && height >= 0) {
    handle = state().nextHandle++;
    DisplayNode node;
    node.kind = kind;
    node.parent = parent;
    node.x = x;
    node.y = y;
    node.width = width;
    node.height = height;
    node.color = color != nullptr ? color : "";
    if (kind == DisplayNode::Kind::Box) {
      node.id = text != nullptr ? text : "";
    } else {
      node.text = text != nullptr ? text : "";
    }
    shown->nodes[handle] = std::move(node);
    shown->order.push_back(handle);
  }
  return loggedHandle(call, handle);
}

std::string addCall(const char *name,
                    uint64_t displayHandle,
                    uint64_t parent,
                    int32_t x,
                    int32_t y,
                    int32_t width,
                    int32_t height,
                    const char *color,
                    const char *text) {
  return std::string(name) + "(" + std::to_string(displayHandle) + ", " + std::to_string(parent) +
         ", " + std::to_string(x) + ", " + std::to_string(y) + ", " + std::to_string(width) + ", " +
         std::to_string(height) + ", " + quote(color) + ", " + quote(text) + ")";
}
} // namespace

} // namespace primec::ui::headless::detail

extern "C" {

uint64_t ps_ui_display_create(uint64_t window) {
  const std::string call = "ps_ui_display_create(" + std::to_string(window) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  uint64_t handle = 0;
  if (w != nullptr && w->state.developmentArea) {
    if (display(w->display) == nullptr) {
      w->display = state().nextHandle++;
      Display created;
      created.window = window;
      state().displays[w->display] = std::move(created);
    }
    handle = w->display;
  }
  return loggedHandle(call, handle);
}

int32_t ps_ui_display_area_width(uint64_t displayHandle) {
  const Display *shown = usable() ? display(displayHandle) : nullptr;
  const int32_t width = shown != nullptr ? shown->areaWidth : 0;
  logged("ps_ui_display_area_width(" + std::to_string(displayHandle) + ")",
         width,
         std::to_string(width));
  return width;
}

bool ps_ui_display_clear(uint64_t displayHandle) {
  const std::string call = "ps_ui_display_clear(" + std::to_string(displayHandle) + ")";
  Display *shown = usable() ? display(displayHandle) : nullptr;
  if (shown != nullptr) {
    shown->nodes.clear();
    shown->order.clear();
    shown->width = 0;
    shown->height = 0;
  }
  return loggedFlag(call, shown != nullptr);
}

bool ps_ui_display_set_size(uint64_t displayHandle, int32_t width, int32_t height) {
  const std::string call = "ps_ui_display_set_size(" + std::to_string(displayHandle) + ", " +
                           std::to_string(width) + ", " + std::to_string(height) + ")";
  Display *shown = usable() ? display(displayHandle) : nullptr;
  const bool ok = shown != nullptr && width >= 0 && height >= 0;
  if (ok) {
    shown->width = width;
    shown->height = height;
  }
  return loggedFlag(call, ok);
}

uint64_t ps_ui_display_add_box(uint64_t displayHandle,
                               uint64_t parent,
                               int32_t x,
                               int32_t y,
                               int32_t width,
                               int32_t height,
                               const char *color,
                               const char *id) {
  return addNode(
      addCall("ps_ui_display_add_box", displayHandle, parent, x, y, width, height, color, id),
      DisplayNode::Kind::Box,
      displayHandle,
      parent,
      x,
      y,
      width,
      height,
      color,
      id);
}

uint64_t ps_ui_display_add_label(uint64_t displayHandle,
                                 uint64_t parent,
                                 int32_t x,
                                 int32_t y,
                                 int32_t width,
                                 int32_t height,
                                 const char *color,
                                 const char *text) {
  return addNode(
      addCall("ps_ui_display_add_label", displayHandle, parent, x, y, width, height, color, text),
      DisplayNode::Kind::Label,
      displayHandle,
      parent,
      x,
      y,
      width,
      height,
      color,
      text);
}

bool ps_ui_display_set_tooltip(uint64_t displayHandle, uint64_t node, const char *text) {
  const std::string call = "ps_ui_display_set_tooltip(" + std::to_string(displayHandle) + ", " +
                           std::to_string(node) + ", " + quote(text) + ")";
  Display *shown = usable() ? display(displayHandle) : nullptr;
  const bool ok = shown != nullptr && shown->nodes.count(node) != 0 && text != nullptr;
  if (ok) {
    shown->nodes.at(node).tooltip = text;
  }
  return loggedFlag(call, ok);
}

uint64_t ps_ui_display_add_badge(uint64_t displayHandle,
                                 uint64_t parent,
                                 int32_t x,
                                 int32_t y,
                                 int32_t width,
                                 int32_t height,
                                 const char *color,
                                 const char *text) {
  return addNode(
      addCall("ps_ui_display_add_badge", displayHandle, parent, x, y, width, height, color, text),
      DisplayNode::Kind::Badge,
      displayHandle,
      parent,
      x,
      y,
      width,
      height,
      color,
      text);
}

bool ps_ui_text_view_goto_line(uint64_t view, int32_t line) {
  const std::string call =
      "ps_ui_text_view_goto_line(" + std::to_string(view) + ", " + std::to_string(line) + ")";
  TextView *v = usable() ? textView(view) : nullptr;
  const bool ok = v != nullptr && line >= 1;
  if (ok) {
    // The selection is the line, without its line break; a line past the last is the last (the empty line after a final
    // line break is not a line).
    size_t start = 0;
    for (int32_t at = 1; at < line; ++at) {
      const size_t next = v->text.find('\n', start);
      if (next == std::string::npos || next + 1 >= v->text.size()) {
        break;
      }
      start = next + 1;
    }
    size_t end = v->text.find('\n', start);
    end = end == std::string::npos ? v->text.size() : end;
    v->selectionStart = start;
    v->selectionEnd = end;
  }
  return loggedFlag(call, ok);
}

bool ps_ui_text_view_replace_range(uint64_t view,
                                   int32_t startLine,
                                   int32_t startColumn,
                                   int32_t endLine,
                                   int32_t endColumn,
                                   const char *text) {
  const std::string replacement = text != nullptr ? text : "";
  const std::string call = "ps_ui_text_view_replace_range(" + std::to_string(view) + ", " +
                           std::to_string(startLine) + ", " + std::to_string(startColumn) + ", " +
                           std::to_string(endLine) + ", " + std::to_string(endColumn) + ", " +
                           quote(replacement) + ")";
  TextView *v = usable() ? textView(view) : nullptr;
  size_t start = 0;
  size_t end = 0;
  bool ok = v != nullptr && v->editable &&
            primec::ui::textPositionOffset(v->text, startLine, startColumn, start) &&
            primec::ui::textPositionOffset(v->text, endLine, endColumn, end) && start <= end;
  if (ok) {
    v->text.replace(start, end - start, replacement);
    const auto moved = [&](size_t at) {
      if (at >= end) {
        return at - (end - start) + replacement.size();
      }
      return at > start ? start : at;
    };
    v->selectionStart = moved(v->selectionStart);
    v->selectionEnd = moved(v->selectionEnd);
    v->modified = true;
    v->styles.clear();
    Action changed;
    changed.kind = Action::Kind::TextChanged;
    changed.handle = view;
    std::lock_guard<std::mutex> lock(progressBridge().mutex);
    state().actions.push_front(
        std::move(changed)); // the user's change is reported before later actions
  }
  return loggedFlag(call, ok);
}

int32_t ps_ui_text_view_cursor_line(uint64_t view) {
  const TextView *v = usable() ? textView(view) : nullptr;
  int32_t line = 0;
  if (v != nullptr) {
    line = 1;
    const size_t end = std::min(v->selectionStart, v->text.size());
    for (size_t index = 0; index < end; ++index) {
      line += v->text[index] == '\n' ? 1 : 0;
    }
  }
  logged("ps_ui_text_view_cursor_line(" + std::to_string(view) + ")", line, std::to_string(line));
  return line;
}

int32_t ps_ui_text_view_first_line(uint64_t view) {
  const TextView *v = usable() ? textView(view) : nullptr;
  const int32_t line = v != nullptr ? std::min(v->firstLine, textLineCount(v->text)) : 0;
  logged("ps_ui_text_view_first_line(" + std::to_string(view) + ")", line, std::to_string(line));
  return line;
}

bool ps_ui_text_view_set_first_line(uint64_t view, int32_t line) {
  const std::string call =
      "ps_ui_text_view_set_first_line(" + std::to_string(view) + ", " + std::to_string(line) + ")";
  TextView *v = usable() ? textView(view) : nullptr;
  const bool ok = v != nullptr && line >= 1;
  if (ok) {
    v->firstLine = std::min(line, textLineCount(v->text));
  }
  return loggedFlag(call, ok);
}

} // extern "C"
