// Running scripts on the headless backend (ps_ui_script_*, docs/architecture/NativeUiPlan.md section 18). The script runs on a
// worker thread of the runner library; its output is collected and handed over only when no user action is left, so a
// scenario is deterministic: the queued actions (a Stop, say) all happen before the script's output and end arrive.

#include "NativeUiHeadlessState.h"

#include "primec/support/ProgressBeat.h"
#include "primec/ui/NativeUiHeadless.h"
#include "primec/ui/ScriptRunner.h"
#include "primec/ui/ScriptSilenceGuard.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace primec::ui::headless::detail {

struct ScriptSession {
  PsScriptRun *run = nullptr;
  int32_t endCommand = 0;
  std::mutex mutex;
  std::condition_variable changed;
  std::string pending;
  bool finished = false;

  ~ScriptSession() {
    if (run != nullptr) {
      ps_script_release(run);
    }
  }
};

namespace {

// How long a run may show no sign of life (ps_script_progress) before it is stopped.
std::atomic<int64_t> scriptSilenceLimitMs{20000};

void onOutput(int, const char *chunk, size_t size, void *user) {
  auto *session = static_cast<ScriptSession *>(user);
  std::lock_guard<std::mutex> lock(session->mutex);
  session->pending.append(chunk, size);
}

void onFinished(int, int, void *user) {
  auto *session = static_cast<ScriptSession *>(user);
  {
    std::lock_guard<std::mutex> lock(session->mutex);
    session->finished = true;
  }
  session->changed.notify_all();
}

} // namespace

bool deliverScriptEvent() {
  for (auto &entry : state().windows) {
    Window &w = entry.second;
    if (w.script == nullptr || w.state.closed) {
      continue;
    }
    ScriptSession &session = *w.script;
    std::unique_lock<std::mutex> lock(session.mutex);
    // A script that never ends must not hang a test forever: stop it when it shows no sign of life for a while. A run
    // that is only slow (a compile on a loaded machine) keeps advancing its progress counter and is left alone.
    primec::ui::ScriptSilenceGuard guard{std::chrono::milliseconds(scriptSilenceLimitMs.load())};
    uint64_t lastProgress = ps_script_progress(session.run);
    guard.silent(lastProgress, primec::ui::ScriptSilenceGuard::Clock::now());
    while (!session.changed.wait_for(
        lock, std::chrono::milliseconds(100), [&] { return session.finished; })) {
      const uint64_t progress = ps_script_progress(session.run);
      if (progress != lastProgress) {
        lastProgress = progress;
        primec::emitProgressBeat("native ui: script run is alive");
      }
      if (guard.silent(progress, primec::ui::ScriptSilenceGuard::Clock::now())) {
        lock.unlock();
        ps_script_stop(session.run);
        lock.lock();
        session.changed.wait(lock, [&] { return session.finished; });
        break;
      }
    }
    w.state.output += session.pending;
    session.pending.clear();
    const int32_t command = session.endCommand;
    lock.unlock();
    w.script.reset(); // joins the worker
    w.state.scriptRunning = false;
    setEvent(PS_UI_EVENT_COMMAND, entry.first, 0, command);
    return true;
  }
  return false;
}

} // namespace primec::ui::headless::detail

namespace primec::ui::headless {

void setScriptSilenceLimit(std::chrono::milliseconds limit) {
  detail::scriptSilenceLimitMs.store(limit.count());
}

} // namespace primec::ui::headless

using namespace primec::ui::headless::detail;

bool ps_ui_script_run(uint64_t window, const char *name, const char *text, int32_t endCommand) {
  const std::string call = "ps_ui_script_run(" + std::to_string(window) + ", " + quote(name) + ", " + quote(text) +
                           ", " + std::to_string(endCommand) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  if (w == nullptr || w->script != nullptr) {
    return loggedFlag(call, false);
  }
  w->state.output.clear();
  w->state.outputVisible = true;
  auto session = std::make_shared<ScriptSession>();
  session->endCommand = endCommand;
  session->run = ps_script_start(name != nullptr ? name : "script.prime", text != nullptr ? text : "", "", onOutput,
                                 onFinished, session.get());
  if (session->run == nullptr) {
    w->state.output = std::string("The script could not be started: ") + ps_script_last_error() + "\n";
    return loggedFlag(call, false);
  }
  w->script = std::move(session);
  w->state.scriptRunning = true;
  return loggedFlag(call, true);
}

bool ps_ui_script_stop(uint64_t window) {
  const std::string call = "ps_ui_script_stop(" + std::to_string(window) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  const bool running = w != nullptr && w->script != nullptr;
  if (running) {
    ps_script_stop(w->script->run);
  }
  return loggedFlag(call, running);
}

bool ps_ui_script_running(uint64_t window) {
  const std::string call = "ps_ui_script_running(" + std::to_string(window) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  return loggedFlag(call, w != nullptr && w->state.scriptRunning);
}

bool ps_ui_window_set_output_visible(uint64_t window, bool visible) {
  const std::string call = "ps_ui_window_set_output_visible(" + std::to_string(window) + ", " + flag(visible) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  if (w != nullptr) {
    w->state.outputVisible = visible;
  }
  return loggedFlag(call, w != nullptr);
}

bool ps_ui_window_output_visible(uint64_t window) {
  const std::string call = "ps_ui_window_output_visible(" + std::to_string(window) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  return loggedFlag(call, w != nullptr && w->state.outputVisible);
}
