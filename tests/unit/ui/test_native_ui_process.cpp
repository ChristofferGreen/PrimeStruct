#include "primec/embed/ScriptEngine.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace headless = primec::ui::headless;
using primec::embed::Script;
using primec::embed::ScriptEngine;

// Child processes of the UI ABI (ps_ui_process_start and the events) on the headless backend, where a start takes the next
// scripted answer, and the stdlib's `App.startProcess`, `AppHandlers.onProcessEvent` and `BackgroundRun`.
TEST_SUITE_BEGIN("primestruct.ui.process");

namespace {

Script compileSource(const std::string &source) {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  Script script = engine.compileSource("/native_ui_process_test.prime", source);
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  return script;
}

headless::ProcessAnswer answer(const std::string &output, int32_t status) {
  headless::ProcessAnswer scripted;
  scripted.output = output;
  scripted.status = status;
  return scripted;
}

// A program that starts runs of a `BackgroundRun`, `starts` times in a row (each next one when the last ended), and shows the
// result in the title of its window. Its exit code is runs * 10, plus 1 when the last run failed, plus 100 when the
// first start did not start.
const char *BackgroundProgram = R"(
import /std/text/*
import /std/ui/native/*

[struct]
Watcher() {
  [App] app{App{}}
  [Window] window{Window{}}
  [BackgroundRun mut] run{BackgroundRun{}}
  [i32 mut] left{0i32}

  [mut effects(heap_alloc)]
  begin() {
    [bool] started{this.run.start(this.app, stringFrom("tool"), stringFrom("--flag"), stringFrom("/work"), 5000i32)}
    this.left = this.left - 1i32
  }

  [mut effects(heap_alloc)]
  note([ProcessEvent] event) {
    [bool] mine{this.run.take(event)}
    this.window.setTitle(this.run.latest())
    if(mine && !this.run.running() && this.left > 0i32) {
      this.begin()
    }
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("Background")}
  [Window] window{app.window("Background", 400i32, 300i32)}
  [Watcher mut] watcher{Watcher{[app] app, [window] window, [left] STARTS}}
  watcher.begin()
  [AppHandlers<Watcher> mut] handlers{AppHandlers<Watcher>{[state] watcher}}
  handlers.onProcessEvent([]([Reference<Watcher>] seen, [ProcessEvent] event) { seen.note(event) })
  app.run(handlers)
  [i32] failed{if(handlers.state.run.failedLast, then() { 1i32 }, else() { 0i32 })}
  return(handlers.state.run.runs * 10i32 + failed)
}
)";

// One compile per number of starts and process: the cases that share a number run the same program after
// `headless::reset()`, and a compile of the native module costs about 4 s of CPU.
const Script &backgroundProgram(int starts) {
  static std::map<int, Script> compiled;
  auto found = compiled.find(starts);
  if (found == compiled.end()) {
    std::string source = BackgroundProgram;
    source.replace(source.find("STARTS"), 6, std::to_string(starts) + "i32");
    found = compiled.emplace(starts, compileSource(source)).first;
  }
  return found->second;
}

int exitOf(const Script &script) {
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  return result.exitCode;
}

} // namespace

TEST_CASE(
    "process: a start gets the next scripted answer as events, output first and the exit last") {
  headless::reset();
  REQUIRE(ps_ui_init("Process"));
  CHECK(ps_ui_supports(PS_UI_FEATURE_PROCESS));
  headless::ProcessAnswer scripted = answer("out", 7);
  scripted.errors = "err";
  headless::pushProcessAnswer(scripted);
  const uint64_t process =
      ps_ui_process_start("primec", "--emit=outline\nmain.prime", "/work", 1000);
  REQUIRE(process != 0);
  CHECK(headless::runningProcesses() == std::vector<uint64_t>{process});
  CHECK(ps_ui_process_write(process, "in"));
  CHECK(ps_ui_process_write(process, "put"));
  CHECK(headless::processInput(process) == "input");
  CHECK_FALSE(headless::processInputClosed(process));
  CHECK(ps_ui_process_close_input(process));
  CHECK(headless::processInputClosed(process));
  CHECK_FALSE(ps_ui_process_close_input(process));
  CHECK_FALSE(ps_ui_process_write(process, "late"));

  REQUIRE(ps_ui_wait_event() == PS_UI_EVENT_PROCESS_OUTPUT);
  CHECK(ps_ui_event_widget() == process);
  CHECK(std::string(ps_ui_event_text()) == "out");
  CHECK(ps_ui_event_process_stream() == PS_UI_PROCESS_STDOUT);
  CHECK(ps_ui_event_process_status() == 0);
  REQUIRE(ps_ui_wait_event() == PS_UI_EVENT_PROCESS_OUTPUT);
  CHECK(std::string(ps_ui_event_text()) == "err");
  CHECK(ps_ui_event_process_stream() == PS_UI_PROCESS_STDERR);
  REQUIRE(ps_ui_wait_event() == PS_UI_EVENT_PROCESS_EXIT);
  CHECK(ps_ui_event_widget() == process);
  CHECK(ps_ui_event_process_status() == 7);
  CHECK_FALSE(ps_ui_event_process_timed_out());
  CHECK(ps_ui_event_process_stream() == 0);
  // The process is gone after its exit event.
  CHECK(headless::runningProcesses().empty());
  CHECK_FALSE(ps_ui_process_write(process, "x"));
  CHECK_FALSE(ps_ui_process_stop(process));
  const std::vector<std::string> &log = headless::callLog();
  CHECK(
      std::find(
          log.begin(),
          log.end(),
          "ps_ui_process_start(\"primec\", \"--emit=outline\\nmain.prime\", \"/work\", 1000) -> " +
              std::to_string(process)) != log.end());
  ps_ui_quit();
}

TEST_CASE(
    "process: a stopped process sends no events, and one that is scripted to hang never ends") {
  headless::reset();
  REQUIRE(ps_ui_init("Process"));
  headless::pushProcessAnswer(answer("dropped", 0));
  headless::ProcessAnswer hanging = answer("partial", 0);
  hanging.hangs = true;
  headless::pushProcessAnswer(hanging);
  const uint64_t stopped = ps_ui_process_start("a", "", "", 0);
  const uint64_t hung = ps_ui_process_start("b", "", "", 0);
  REQUIRE(stopped != 0);
  REQUIRE(hung != 0);
  CHECK(ps_ui_process_stop(stopped));
  REQUIRE(ps_ui_wait_event() == PS_UI_EVENT_PROCESS_OUTPUT);
  CHECK(ps_ui_event_widget() == hung);
  CHECK(std::string(ps_ui_event_text()) == "partial");
  // Nothing follows: the stopped process's output and exit were skipped and the hung one has no exit.
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  CHECK(headless::runningProcesses() == std::vector<uint64_t>{hung});
  CHECK(ps_ui_process_stop(hung));
  ps_ui_quit();
}

TEST_CASE(
    "process: an answer can wait behind the actions already queued, and a timed out exit says so") {
  headless::reset();
  REQUIRE(ps_ui_init("Process"));
  headless::pushCommand(1);
  headless::pushCommand(2);
  headless::ProcessAnswer late = answer("", -15);
  late.timedOut = true;
  late.after = 1;
  headless::pushProcessAnswer(late);
  const uint64_t process = ps_ui_process_start("a", "", "", 10);
  REQUIRE(process != 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_event_command() == 1);
  REQUIRE(ps_ui_wait_event() == PS_UI_EVENT_PROCESS_EXIT);
  CHECK(ps_ui_event_process_status() == -15);
  CHECK(ps_ui_event_process_timed_out());
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_COMMAND);
  CHECK(ps_ui_event_command() == 2);
  ps_ui_quit();
}

TEST_CASE("process: a start with no answer left hangs without events, and an empty program does "
          "not start") {
  headless::reset();
  REQUIRE(ps_ui_init("Process"));
  CHECK(ps_ui_process_start("", "", "", 0) == 0);
  CHECK(ps_ui_process_start("a", "", "", -1) == 0);
  const uint64_t process = ps_ui_process_start("a", "", "", 0);
  REQUIRE(process != 0);
  CHECK(ps_ui_wait_event() == PS_UI_EVENT_QUIT_REQUESTED);
  ps_ui_quit();
}

TEST_CASE("process: the scenario text of an answer replays in the compiled editor's driver") {
  headless::reset();
  headless::ProcessAnswer scripted = answer("a:b;c", 4);
  scripted.errors = "x,y";
  scripted.timedOut = true;
  scripted.after = 2;
  headless::pushProcessAnswer(scripted);
  CHECK(headless::pushedScenario() == "procanswer:2:4:1:a%3Ab%3Bc:x%2Cy");
}

TEST_CASE("background run: a run's standard output becomes the result when it ends with code 0") {
  headless::reset();
  headless::pushProcessAnswer(answer("{\"outline\":1}", 0));
  // The window is handle 1 and the first process handle 2.
  CHECK(exitOf(backgroundProgram(1)) == 10);
  CHECK(headless::windowState(1).title == "{\"outline\":1}");
  const std::vector<std::string> &log = headless::callLog();
  CHECK(std::find(log.begin(),
                  log.end(),
                  "ps_ui_process_start(\"tool\", \"--flag\", \"/work\", 5000) -> 2") != log.end());
}

TEST_CASE("background run: a run that exits with code 0 after timing out is still a failure") {
  headless::reset();
  headless::ProcessAnswer slow = answer("partial", 0);
  slow.timedOut = true;
  headless::pushProcessAnswer(slow);
  CHECK(exitOf(backgroundProgram(1)) == 1);
  CHECK(headless::windowState(1).title.empty());
}

TEST_CASE("background run: a newer run replaces one in flight and only the newest reports") {
  headless::reset();
  headless::pushProcessAnswer(answer("old", 0));
  headless::pushProcessAnswer(answer("new", 0));
  // Two starts before the loop: the second one stops the first, whose scripted answer is then skipped.
  std::string source = BackgroundProgram;
  source.replace(source.find("STARTS"), 6, "2i32");
  source.replace(source.find("  watcher.begin()\n"), 18, "  watcher.begin()\n  watcher.begin()\n");
  const Script twice = compileSource(source);
  CHECK(exitOf(twice) == 10);
  CHECK(headless::windowState(1).title == "new");
  int stops = 0;
  for (const std::string &call : headless::callLog()) {
    stops += call.rfind("ps_ui_process_stop(2)", 0) == 0 ? 1 : 0;
  }
  CHECK(stops == 1);
}

TEST_CASE("background run: a failing run keeps the result of the last good one") {
  headless::reset();
  headless::pushProcessAnswer(answer("good", 0));
  headless::pushProcessAnswer(answer("partial", 1));
  // Two runs in a row: the first works, the second ends with code 1.
  CHECK(exitOf(backgroundProgram(2)) == 11);
  CHECK(headless::windowState(1).title == "good");
}

TEST_CASE("background run: a run that ran out of time fails and keeps the result") {
  headless::reset();
  headless::pushProcessAnswer(answer("good", 0));
  headless::ProcessAnswer slow = answer("partial", -15);
  slow.timedOut = true;
  headless::pushProcessAnswer(slow);
  CHECK(exitOf(backgroundProgram(2)) == 11);
  CHECK(headless::windowState(1).title == "good");
}

TEST_CASE("background run: a program that cannot be started is a failed run with no events") {
  headless::reset();
  std::string source = BackgroundProgram;
  source.replace(source.find("STARTS"), 6, "1i32");
  source.replace(source.find("stringFrom(\"tool\")"), 18, "stringFrom(\"\")");
  CHECK(exitOf(compileSource(source)) == 1);
}

TEST_CASE("process events reach nobody when no handler is registered, and the app goes on") {
  const Script script = compileSource(R"(
import /std/text/*
import /std/ui/native/*

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("Quiet")}
  [Window] window{app.window("Quiet", 400i32, 300i32)}
  [Process] process{app.startProcess(stringFrom("tool"), stringFrom(""), stringFrom(""), 0i32)}
  [AppHandlers<Window> mut] handlers{AppHandlers<Window>{[state] window}}
  app.run(handlers)
  return(if(process.started(), then() { 1i32 }, else() { 0i32 }))
}
)");
  headless::reset();
  headless::pushProcessAnswer(answer("ignored", 0));
  CHECK(exitOf(script) == 1);
}

TEST_CASE("process_start_ex and process_pid work on the headless backend and via stdlib helpers") {
  headless::reset();
  REQUIRE(ps_ui_init("ProcessEx"));
  headless::pushProcessAnswer(answer("ok", 0));
  const uint64_t proc = ps_ui_process_start_ex(
      "git", "status\x1f--porcelain", "GIT_TERMINAL_PROMPT=0\x1f" "COPYFILE_DISABLE=1", "/repo", 5000);
  REQUIRE(proc != 0);
  CHECK(ps_ui_process_pid(proc) > 0);
  CHECK(ps_ui_process_pid(99999) == 0);
  REQUIRE(ps_ui_wait_event() == PS_UI_EVENT_PROCESS_OUTPUT);
  CHECK(std::string(ps_ui_event_text()) == "ok");
  REQUIRE(ps_ui_wait_event() == PS_UI_EVENT_PROCESS_EXIT);
  CHECK(ps_ui_process_pid(proc) == 0);
  ps_ui_quit();
}

TEST_SUITE_END();
