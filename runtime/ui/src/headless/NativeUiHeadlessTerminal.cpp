#include "NativeUiHeadlessState.h"

#include <algorithm>
#include <string>
#include <utility>

// Interactive PTY terminal widget and ps_ui_widget_focus for the headless backend.

namespace primec::ui::headless {
void recordScenario(const std::string &entry);
std::string encodeScenarioText(const std::string &text);
} // namespace primec::ui::headless

using namespace primec::ui::headless;
using namespace primec::ui::headless::detail;

namespace {

Control *controlOfKind(uint64_t handle, Control::Kind kind) {
  Control *c = usable() ? control(handle) : nullptr;
  return c != nullptr && c->kind == kind ? c : nullptr;
}

bool isLayoutContainer(const Control *c) {
  return c != nullptr &&
         (c->kind == Control::Kind::Pane || c->kind == Control::Kind::VStack ||
          c->kind == Control::Kind::HStack || c->kind == Control::Kind::ScrollView);
}

bool validWidgetParent(uint64_t parent) {
  if (parent == 0) {
    return true;
  }
  if (liveWindow(parent) != nullptr) {
    return true;
  }
  const Control *c = control(parent);
  return c != nullptr && (c->kind == Control::Kind::Form || isLayoutContainer(c));
}

void attachWidgetToParent(uint64_t handle, uint64_t parent) {
  if (parent == 0) {
    return;
  }
  Control *child = control(handle);
  if (child == nullptr) {
    return;
  }
  if (Control *form = controlOfKind(parent, Control::Kind::Form); form != nullptr) {
    Control::Row row;
    row.kind = Control::Row::Kind::Plain;
    row.control = handle;
    form->rows.push_back(std::move(row));
    child->parent = parent;
    return;
  }
  if (Control *container = control(parent); isLayoutContainer(container)) {
    container->children.push_back(handle);
    child->parent = parent;
    return;
  }
  if (Window *w = liveWindow(parent); w != nullptr) {
    child->ownerWindow = parent;
    if (w->state.content == 0) {
      w->state.content = handle;
    }
  }
}

HeadlessTerminal *findTerminal(uint64_t handle) {
  if (controlOfKind(handle, Control::Kind::Terminal) == nullptr) {
    return nullptr;
  }
  auto it = state().terminals.find(handle);
  return it != state().terminals.end() ? &it->second : nullptr;
}

const HeadlessTerminal *findTerminalAnyThread(uint64_t handle) {
  const auto it = state().terminals.find(handle);
  return it != state().terminals.end() ? &it->second : nullptr;
}

} // namespace

namespace primec::ui::headless::detail {

bool deliverTerminalAction(const Action &action) {
  State &s = state();
  auto it = s.terminals.find(action.handle);
  if (it == s.terminals.end()) {
    return false;
  }
  if (action.kind == Action::Kind::TerminalOutput) {
    it->second.screen.feed(action.text);
    const std::string replies = it->second.screen.takePendingResponses();
    if (it->second.running && !replies.empty()) {
      it->second.writtenInput += replies;
    }
    return false;
  }
  if (action.kind == Action::Kind::TerminalExit) {
    if (!it->second.running) {
      return false;
    }
    it->second.running = false;
    setEvent(PS_UI_EVENT_TERMINAL_EXIT, windowOfControl(action.handle), action.handle, action.command);
    return true;
  }
  return false;
}

} // namespace primec::ui::headless::detail

namespace primec::ui::headless {

uint64_t focusedWidget() { return state().focusedWidget; }

void feedTerminalOutput(uint64_t terminal, const std::string &bytes) {
  auto it = state().terminals.find(terminal);
  if (it != state().terminals.end()) {
    it->second.screen.feed(bytes);
    const std::string replies = it->second.screen.takePendingResponses();
    if (it->second.running && !replies.empty()) {
      it->second.writtenInput += replies;
    }
  }
}

void pushTerminalOutput(uint64_t terminal, std::string bytes) {
  recordScenario("termout:" + std::to_string(terminal) + ":" + encodeScenarioText(bytes));
  Action a;
  a.kind = Action::Kind::TerminalOutput;
  a.handle = terminal;
  a.text = std::move(bytes);
  enqueueAction(std::move(a));
}

void pushTerminalExit(uint64_t terminal, int32_t exitStatus) {
  recordScenario("termexit:" + std::to_string(terminal) + ":" + std::to_string(exitStatus));
  Action a;
  a.kind = Action::Kind::TerminalExit;
  a.handle = terminal;
  a.command = exitStatus;
  enqueueAction(std::move(a));
}

std::string terminalInput(uint64_t terminal) {
  const HeadlessTerminal *t = findTerminalAnyThread(terminal);
  return t != nullptr ? t->writtenInput : std::string{};
}

std::string terminalShell(uint64_t terminal) {
  const HeadlessTerminal *t = findTerminalAnyThread(terminal);
  return t != nullptr ? t->shellProgram : std::string{};
}

std::string terminalArguments(uint64_t terminal) {
  const HeadlessTerminal *t = findTerminalAnyThread(terminal);
  return t != nullptr ? t->argumentsUs : std::string{};
}

std::string terminalWorkingFolder(uint64_t terminal) {
  const HeadlessTerminal *t = findTerminalAnyThread(terminal);
  return t != nullptr ? t->workingFolder : std::string{};
}

std::string terminalEnvironment(uint64_t terminal) {
  const HeadlessTerminal *t = findTerminalAnyThread(terminal);
  return t != nullptr ? t->environmentUs : std::string{};
}

} // namespace primec::ui::headless

extern "C" {

bool ps_ui_widget_focus(uint64_t widget) {
  const std::string call = "ps_ui_widget_focus(" + std::to_string(widget) + ")";
  if (!usable() || widget == 0) {
    return loggedFlag(call, false);
  }
  uint64_t target = widget;
  for (int depth = 0; depth < 16; ++depth) {
    const Control *slot = controlOfKind(target, Control::Kind::Slot);
    if (slot == nullptr || slot->slotContent == 0) {
      break;
    }
    target = slot->slotContent;
  }
  const bool valid =
      control(target) != nullptr || textView(target) != nullptr || folderTree(target) != nullptr;
  if (!valid) {
    return loggedFlag(call, false);
  }
  state().focusedWidget = target;
  return loggedFlag(call, true);
}

uint64_t ps_ui_terminal_create(uint64_t parent) {
  const std::string call = "ps_ui_terminal_create(" + std::to_string(parent) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::Terminal;
  s.terminals.emplace(handle, HeadlessTerminal{});
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

bool ps_ui_terminal_destroy(uint64_t terminal) {
  const std::string call = "ps_ui_terminal_destroy(" + std::to_string(terminal) + ")";
  Control *c = controlOfKind(terminal, Control::Kind::Terminal);
  if (c == nullptr) {
    return loggedFlag(call, false);
  }
  State &s = state();
  const uint64_t parentHandle = c->parent;
  if (parentHandle != 0) {
    if (Control *p = control(parentHandle); p != nullptr) {
      if (p->slotContent == terminal) {
        p->slotContent = 0;
      }
      p->children.erase(std::remove(p->children.begin(), p->children.end(), terminal), p->children.end());
      p->rows.erase(
          std::remove_if(p->rows.begin(), p->rows.end(),
                         [&](const Control::Row &r) { return r.control == terminal; }),
          p->rows.end());
    }
  }
  for (auto &entry : s.windows) {
    if (entry.second.state.content == terminal) {
      entry.second.state.content = 0;
    }
  }
  if (s.focusedWidget == terminal) {
    s.focusedWidget = 0;
  }
  s.watches.erase(terminal);
  for (auto kIt = s.keysPassed.begin(); kIt != s.keysPassed.end();) {
    if (kIt->first == terminal) {
      kIt = s.keysPassed.erase(kIt);
    } else {
      ++kIt;
    }
  }
  s.terminals.erase(terminal);
  s.controls.erase(terminal);
  return loggedFlag(call, true);
}

bool ps_ui_terminal_start(uint64_t terminal,
                          const char *shellProgram,
                          const char *workingFolder,
                          const char *environmentUs) {
  const std::string call = "ps_ui_terminal_start(" + std::to_string(terminal) + ", " +
                           quote(shellProgram) + ", " + quote(workingFolder) + ", " +
                           quote(environmentUs) + ")";
  HeadlessTerminal *t = findTerminal(terminal);
  if (t == nullptr) {
    return loggedFlag(call, false);
  }
  t->running = true;
  t->shellProgram = shellProgram != nullptr ? shellProgram : "";
  t->argumentsUs.clear();
  t->workingFolder = workingFolder != nullptr ? workingFolder : "";
  t->environmentUs = environmentUs != nullptr ? environmentUs : "";
  t->writtenInput.clear();
  (void)t->screen.takePendingResponses();
  return loggedFlag(call, true);
}

bool ps_ui_terminal_start_ex(uint64_t terminal,
                             const char *program,
                             const char *argumentsUs,
                             const char *workingFolder,
                             const char *environmentUs) {
  const std::string call = "ps_ui_terminal_start_ex(" + std::to_string(terminal) + ", " +
                           quote(program) + ", " + quote(argumentsUs) + ", " +
                           quote(workingFolder) + ", " + quote(environmentUs) + ")";
  HeadlessTerminal *t = findTerminal(terminal);
  if (t == nullptr) {
    return loggedFlag(call, false);
  }
  t->running = true;
  t->shellProgram = program != nullptr ? program : "";
  t->argumentsUs = argumentsUs != nullptr ? argumentsUs : "";
  t->workingFolder = workingFolder != nullptr ? workingFolder : "";
  t->environmentUs = environmentUs != nullptr ? environmentUs : "";
  t->writtenInput.clear();
  (void)t->screen.takePendingResponses();
  return loggedFlag(call, true);
}

bool ps_ui_terminal_write(uint64_t terminal, const char *data) {
  const std::string call = "ps_ui_terminal_write(" + std::to_string(terminal) + ", " + quote(data) + ")";
  HeadlessTerminal *t = findTerminal(terminal);
  if (t == nullptr || !t->running || data == nullptr) {
    return loggedFlag(call, false);
  }
  t->writtenInput += data;
  return loggedFlag(call, true);
}

bool ps_ui_terminal_clear(uint64_t terminal) {
  const std::string call = "ps_ui_terminal_clear(" + std::to_string(terminal) + ")";
  HeadlessTerminal *t = findTerminal(terminal);
  if (t == nullptr) {
    return loggedFlag(call, false);
  }
  t->screen.clear(t->running);
  return loggedFlag(call, true);
}

bool ps_ui_terminal_stop(uint64_t terminal) {
  const std::string call = "ps_ui_terminal_stop(" + std::to_string(terminal) + ")";
  HeadlessTerminal *t = findTerminal(terminal);
  if (t == nullptr || !t->running) {
    return loggedFlag(call, false);
  }
  t->running = false;
  return loggedFlag(call, true);
}

bool ps_ui_terminal_is_running(uint64_t terminal) {
  const HeadlessTerminal *t = findTerminal(terminal);
  return loggedFlag("ps_ui_terminal_is_running(" + std::to_string(terminal) + ")",
                    t != nullptr && t->running);
}

const char *ps_ui_terminal_get_text(uint64_t terminal) {
  State &s = state();
  const HeadlessTerminal *t = findTerminal(terminal);
  s.returnedText = t != nullptr ? t->screen.getText() : std::string{};
  return logged("ps_ui_terminal_get_text(" + std::to_string(terminal) + ")",
                s.returnedText.c_str(),
                quote(s.returnedText));
}

} // extern "C"
