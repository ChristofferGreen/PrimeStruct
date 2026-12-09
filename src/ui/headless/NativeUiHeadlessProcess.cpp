#include "NativeUiHeadlessState.h"

#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiHeadless.h"

#include <algorithm>
#include <string>
#include <utility>

// Processes on the headless backend (PS_UI_FEATURE_PROCESS): no process is started. A start with a program gets a handle
// and the next scripted answer (`pushProcessAnswer`), whose output, errors and exit are placed among the queued
// actions; what the program writes to the process's input is kept for a test to read.

namespace primec::ui::headless {
void recordScenario(const std::string &entry);
std::string encodeScenarioText(const std::string &text);
} // namespace primec::ui::headless

using namespace primec::ui::headless::detail;

namespace primec::ui::headless {

namespace {

// The text of a scenario entry with the ':' that separates its fields escaped too.
std::string encodeAnswerText(const std::string &text) {
  std::string out;
  for (const char c : encodeScenarioText(text)) {
    if (c == ':') {
      out += "%3A";
    } else {
      out += c;
    }
  }
  return out;
}

Action processAction(Action::Kind kind,
                     uint64_t process,
                     int32_t command,
                     std::string text,
                     std::string second = {}) {
  Action action;
  action.kind = kind;
  action.handle = process;
  action.command = command;
  action.text = std::move(text);
  action.second = std::move(second);
  return action;
}

// Places the events of `answer` for `process` among the queued actions, `answer.after` actions from the front; the pieces
// of `answer.later` each at the position they name, counted in the actions that were queued before this call. Events
// with one position keep their order (the answer's own first), and the exit comes after every piece.
void scheduleAnswer(uint64_t process, const ProcessAnswer &answer) {
  State &s = state();
  std::vector<std::pair<int32_t, Action>> events;
  const int32_t first = std::max(answer.after, 0);
  if (!answer.output.empty()) {
    events.emplace_back(
        first,
        processAction(Action::Kind::ProcessOutput, process, PS_UI_PROCESS_STDOUT, answer.output));
  }
  if (!answer.errors.empty()) {
    events.emplace_back(
        first,
        processAction(Action::Kind::ProcessOutput, process, PS_UI_PROCESS_STDERR, answer.errors));
  }
  int32_t last = first;
  for (const auto &piece : answer.later) {
    const int32_t position = std::max(piece.first, 0);
    events.emplace_back(
        position,
        processAction(Action::Kind::ProcessOutput, process, PS_UI_PROCESS_STDOUT, piece.second));
    last = std::max(last, position);
  }
  if (!answer.hangs) {
    events.emplace_back(last,
                        processAction(Action::Kind::ProcessExit,
                                      process,
                                      answer.status,
                                      std::string(),
                                      answer.timedOut ? "t" : ""));
  }
  std::stable_sort(
      events.begin(), events.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
  std::lock_guard<std::mutex> lock(progressBridge().mutex);
  const size_t queued = s.actions.size();
  size_t inserted = 0;
  for (auto &event : events) {
    const size_t position = std::min(static_cast<size_t>(event.first), queued) + inserted;
    s.actions.insert(s.actions.begin() + static_cast<std::ptrdiff_t>(position),
                     std::move(event.second));
    ++inserted;
  }
}

} // namespace

void pushProcessAnswer(ProcessAnswer answer) {
  const int32_t flags = (answer.timedOut ? 1 : 0) | (answer.hangs ? 2 : 0);
  std::string record = "procanswer:" + std::to_string(answer.after) + ":" +
                       std::to_string(answer.status) + ":" + std::to_string(flags) + ":" +
                       encodeAnswerText(answer.output) + ":" + encodeAnswerText(answer.errors);
  for (const auto &piece : answer.later) {
    record += ":" + std::to_string(piece.first) + ":" + encodeAnswerText(piece.second);
  }
  recordScenario(record);
  state().processAnswers.push_back(std::move(answer));
}

std::string processInput(uint64_t process) {
  const auto found = state().processes.find(process);
  return found == state().processes.end() ? std::string() : found->second.input;
}

bool processInputClosed(uint64_t process) {
  const auto found = state().processes.find(process);
  return found != state().processes.end() && found->second.inputClosed;
}

std::vector<uint64_t> runningProcesses() {
  std::vector<uint64_t> running;
  for (const auto &entry : state().processes) {
    running.push_back(entry.first);
  }
  return running;
}

} // namespace primec::ui::headless

extern "C" {

uint64_t ps_ui_process_start(const char *program,
                             const char *arguments,
                             const char *workingFolder,
                             int32_t timeoutMs) {
  const std::string call = "ps_ui_process_start(" + quote(program) + ", " + quote(arguments) +
                           ", " + quote(workingFolder) + ", " + std::to_string(timeoutMs) + ")";
  if (!usable() || program == nullptr || *program == '\0' || timeoutMs < 0) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t process = s.nextHandle++;
  primec::ui::headless::detail::ProcessRecord record;
  record.program = program;
  record.arguments = arguments != nullptr ? arguments : "";
  record.workingFolder = workingFolder != nullptr ? workingFolder : "";
  record.timeoutMs = timeoutMs;
  record.pid = 10000 + static_cast<int32_t>(process);
  s.processes[process] = std::move(record);
  if (!s.processAnswers.empty()) {
    const primec::ui::headless::ProcessAnswer answer = std::move(s.processAnswers.front());
    s.processAnswers.pop_front();
    primec::ui::headless::scheduleAnswer(process, answer);
  }
  return loggedHandle(call, process);
}

uint64_t ps_ui_process_start_ex(const char *program,
                                const char *arguments,
                                const char *environment,
                                const char *workingFolder,
                                int32_t timeoutMs) {
  const std::string call = "ps_ui_process_start_ex(" + quote(program) + ", " + quote(arguments) +
                           ", " + quote(environment) + ", " + quote(workingFolder) + ", " +
                           std::to_string(timeoutMs) + ")";
  if (!usable() || program == nullptr || *program == '\0' || timeoutMs < 0) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t process = s.nextHandle++;
  primec::ui::headless::detail::ProcessRecord record;
  record.program = program;
  record.arguments = arguments != nullptr ? arguments : "";
  record.environment = environment != nullptr ? environment : "";
  record.workingFolder = workingFolder != nullptr ? workingFolder : "";
  record.timeoutMs = timeoutMs;
  record.pid = 10000 + static_cast<int32_t>(process);
  s.processes[process] = std::move(record);
  if (!s.processAnswers.empty()) {
    const primec::ui::headless::ProcessAnswer answer = std::move(s.processAnswers.front());
    s.processAnswers.pop_front();
    primec::ui::headless::scheduleAnswer(process, answer);
  }
  return loggedHandle(call, process);
}

int32_t ps_ui_process_pid(uint64_t process) {
  const auto found = state().processes.find(process);
  const int32_t pid = (usable() && found != state().processes.end()) ? found->second.pid : 0;
  return logged("ps_ui_process_pid(" + std::to_string(process) + ")", pid, std::to_string(pid));
}

bool ps_ui_process_write(uint64_t process, const char *text) {
  const std::string call =
      "ps_ui_process_write(" + std::to_string(process) + ", " + quote(text) + ")";
  const auto found = state().processes.find(process);
  if (!usable() || found == state().processes.end() || found->second.inputClosed ||
      text == nullptr) {
    return loggedFlag(call, false);
  }
  found->second.input += text;
  return loggedFlag(call, true);
}

bool ps_ui_process_close_input(uint64_t process) {
  const std::string call = "ps_ui_process_close_input(" + std::to_string(process) + ")";
  const auto found = state().processes.find(process);
  if (!usable() || found == state().processes.end() || found->second.inputClosed) {
    return loggedFlag(call, false);
  }
  found->second.inputClosed = true;
  return loggedFlag(call, true);
}

bool ps_ui_process_stop(uint64_t process) {
  const bool ok = usable() && state().processes.erase(process) != 0;
  return loggedFlag("ps_ui_process_stop(" + std::to_string(process) + ")", ok);
}

int32_t ps_ui_event_process_stream(void) {
  const State &s = state();
  const bool output = usable() && s.eventKind == PS_UI_EVENT_PROCESS_OUTPUT;
  const int32_t value = output ? s.eventProcessStream : 0;
  return logged("ps_ui_event_process_stream()", value, std::to_string(value));
}

int32_t ps_ui_event_process_status(void) {
  const State &s = state();
  const bool exited = usable() && s.eventKind == PS_UI_EVENT_PROCESS_EXIT;
  const int32_t value = exited ? s.eventProcessStatus : 0;
  return logged("ps_ui_event_process_status()", value, std::to_string(value));
}

bool ps_ui_event_process_timed_out(void) {
  const State &s = state();
  const bool exited = usable() && s.eventKind == PS_UI_EVENT_PROCESS_EXIT;
  return loggedFlag("ps_ui_event_process_timed_out()", exited && s.eventProcessTimedOut);
}

} // extern "C"
