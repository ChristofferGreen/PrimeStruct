// The AppKit child processes (ps_ui_process_start, TODO-6382), run against the real backend with no window: the program
// starts the app (the driver sets PRIMESTRUCT_UI_SNAPSHOT, so the app is never active and shows nothing), starts /bin/sh,
// /bin/cat and /bin/sleep, and reads their events with ps_ui_wait_event. Nothing waits for a time: each step ends when its
// events have arrived, and a probe that stops getting events is ended by the test watchdog (docs/guides/TestWatchdog.md; every
// wait beats first).
//
//   native_ui_process_probe
//
// Exit code 0 when every step passed; otherwise the failed step goes to stderr and the code is 1.

#include "primec/support/ProgressBeat.h"
#include "primec/ui/NativeUi.h"

#include <cstdio>
#include <map>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::fprintf(stderr, "process probe: FAILED: %s\n", what.c_str());
    ++failures;
  }
}

// What the app reported of one process.
struct Seen {
  std::string out;
  std::string err;
  bool exited = false;
  int32_t status = 0;
  bool timedOut = false;
  int32_t eventsAfterExit = 0;
};

std::map<uint64_t, Seen> seen;

// Takes one event; false when it is no process event.
bool takeEvent(const std::string &step) {
  primec::emitProgressBeat("native_ui_process_probe: waiting for " + step);
  const int32_t kind = ps_ui_wait_event();
  if (kind != PS_UI_EVENT_PROCESS_OUTPUT && kind != PS_UI_EVENT_PROCESS_EXIT) {
    check(false, step + ": an event of kind " + std::to_string(kind) + " arrived");
    return false;
  }
  Seen &process = seen[ps_ui_event_widget()];
  if (process.exited) {
    ++process.eventsAfterExit;
  }
  if (kind == PS_UI_EVENT_PROCESS_OUTPUT) {
    (ps_ui_event_process_stream() == PS_UI_PROCESS_STDERR ? process.err : process.out) +=
        ps_ui_event_text();
  } else {
    process.exited = true;
    process.status = ps_ui_event_process_status();
    process.timedOut = ps_ui_event_process_timed_out();
  }
  return true;
}

bool waitForExit(uint64_t process, const std::string &step) {
  while (!seen[process].exited) {
    if (!takeEvent(step)) {
      return false;
    }
  }
  return true;
}

bool waitForOutput(uint64_t process, size_t size, const std::string &step) {
  while (seen[process].out.size() < size) {
    if (!takeEvent(step)) {
      return false;
    }
  }
  return true;
}

} // namespace

int main() {
  check(ps_ui_init("ProcessProbe"), "ps_ui_init");
  check(ps_ui_supports(PS_UI_FEATURE_PROCESS), "the backend supports processes");
  check(ps_ui_process_start("", "", "", 0) == 0, "an empty program does not start");
  check(ps_ui_process_start("no-such-program-beside-the-app", "", "", 0) == 0,
        "an unknown name does not start");
  check(ps_ui_process_start("/nonexistent/program", "", "", 0) == 0,
        "a missing path does not start");
  check(ps_ui_process_start("/bin/sh", "", "/nonexistent/folder", 0) == 0,
        "a missing working folder does not start");
  check(!ps_ui_process_write(12345, "x"), "a bad process cannot be written to");
  check(!ps_ui_process_stop(12345), "a bad process cannot be stopped");
  check(ps_ui_event_process_status() == 0 && !ps_ui_event_process_timed_out(),
        "no process event is current");

  const uint64_t shell =
      ps_ui_process_start("/bin/sh", "-c\nprintf out; printf err >&2; exit 3", "", 0);
  check(shell != 0, "the shell starts");
  if (shell == 0 || !waitForExit(shell, "the shell's exit")) {
    return 1;
  }
  check(seen[shell].out == "out", "the shell's output is out, not " + seen[shell].out);
  check(seen[shell].err == "err", "the shell's errors are err, not " + seen[shell].err);
  check(seen[shell].status == 3 && !seen[shell].timedOut, "the shell exits with code 3");
  check(!ps_ui_process_write(shell, "x"), "an ended process cannot be written to");

  const uint64_t cat = ps_ui_process_start("/bin/cat", "", "", 0);
  check(cat != 0, "cat starts");
  if (cat == 0) {
    return 1;
  }
  check(ps_ui_process_write(cat, "hello\n"), "cat takes input");
  if (!waitForOutput(cat, 6, "cat's echo")) {
    return 1;
  }
  check(seen[cat].out == "hello\n", "cat echoes its input");
  check(ps_ui_process_write(cat, "again\n"), "cat takes more input");
  check(ps_ui_process_close_input(cat), "cat's input closes");
  check(!ps_ui_process_close_input(cat), "cat's input closes once");
  if (!waitForExit(cat, "cat's exit")) {
    return 1;
  }
  check(seen[cat].out == "hello\nagain\n" && seen[cat].status == 0, "cat ends with its input");
  check(seen[cat].eventsAfterExit == 0, "no event comes after the exit");

  const uint64_t sleeper = ps_ui_process_start("/bin/sleep", "600", "", 50);
  check(sleeper != 0, "sleep starts with a time limit");
  if (sleeper == 0 || !waitForExit(sleeper, "the end of the sleep that ran out of time")) {
    return 1;
  }
  check(seen[sleeper].timedOut && seen[sleeper].status < 0, "the sleep ran out of time");

  const uint64_t stopped = ps_ui_process_start("/bin/cat", "", "", 0);
  const uint64_t last = ps_ui_process_start("/bin/sh", "-c\nprintf last", "", 0);
  check(stopped != 0 && last != 0, "two more processes start");
  if (stopped == 0 || last == 0) {
    return 1;
  }
  check(ps_ui_process_stop(stopped), "a process stops");
  check(!ps_ui_process_stop(stopped), "a stopped process cannot be stopped again");
  check(!ps_ui_process_write(stopped, "x"), "a stopped process cannot be written to");
  if (!waitForExit(last, "the last process's exit")) {
    return 1;
  }
  check(seen[last].out == "last", "the last process's output");
  check(!seen.count(stopped), "the stopped process sent no event");

  ps_ui_quit();
  if (failures != 0) {
    return 1;
  }
  std::puts("native ui process: ok");
  return 0;
}
