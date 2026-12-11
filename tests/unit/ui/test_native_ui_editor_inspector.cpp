#include "primec/embed/ScriptEngine.h"
#include "tests/support/TestScratch.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "tests/unit/ui/CompiledEditorMirror.h"

#include "third_party/doctest.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace headless = primec::ui::headless;
using primec::embed::Script;
using primec::embed::ScriptEngine;

// The VM inspector of the editor's development mode (examples/apps/text_editor/main.prime, docs/architecture/VmInspectorPlan.md): Run >
// Inspect Program starts `primevm --debug-dap` on the project's entry in a process, the client of /std/inspector speaks the
// protocol, and the development area shows the stopped program's state. The headless backend starts no process: the
// scripted answer of the process is a real transcript of `primevm --debug-dap` (tests/fixtures/inspector/seg_*.frames),
// delivered in pieces among the user's clicks, so a click on Step is followed by the frames of that step. Every case runs
// the editor on the VM and again as the compiled programs (the mirror); no window is opened.
TEST_SUITE_BEGIN("primestruct.ui.editor_inspector");

namespace {
constexpr int32_t CommandNewTab = 1000000;
constexpr int32_t CommandOpenFolder = 1000073;
constexpr int32_t CommandInspect = 1000075;
constexpr int32_t CommandContinue = 1000076;
constexpr int32_t CommandStop = 1000078;
constexpr uint64_t EditorWindow = 1;
const std::string Fixtures = std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/inspector/";

Script compileEditor() {
  static const Script compiled = [] {
    ScriptEngine engine;
    primec::ui::bindNativeUi(engine);
    return engine.compileFile(std::string(PRIMESTRUCT_SOURCE_DIR) +
                              "/examples/apps/text_editor/main.prime");
  }();
  REQUIRE_MESSAGE(compiled.valid(), compiled.diagnostics());
  return compiled;
}

void runEditor() {
  const Script script = compileEditor();
  compiled_editor::Mirror mirror;
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 0);
  mirror.expectSame(result.exitCode);
}

// A project: a main.prime with one line. Each case gets its own folder.
std::string makeProject(const std::string &name) {
  namespace fs = std::filesystem;
  const fs::path root = primec::testing::testScratchDir("native_ui_editor_inspector_" + name);
  fs::remove_all(root);
  fs::create_directories(root);
  std::ofstream(root / "main.prime") << "main\n";
  return root.string();
}

int countCalls(const std::string &prefix) {
  int count = 0;
  for (const auto &entry : headless::callLog()) {
    if (entry.rfind(prefix, 0) == 0) {
      ++count;
    }
  }
  return count;
}

// The first line of `lines` that holds `part`, or -1.
int lineWith(const std::vector<std::string> &lines, const std::string &part) {
  for (size_t i = 0; i < lines.size(); ++i) {
    if (lines[i].find(part) != std::string::npos) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

// The messages of a frames file (one JSON message per line) as the bytes the adapter writes: each with its header.
std::string framesOf(const std::string &name) {
  std::ifstream file(Fixtures + name, std::ios::binary);
  std::string out;
  for (std::string line; std::getline(file, line);) {
    out += "Content-Length: " + std::to_string(line.size()) + "\r\n\r\n" + line;
  }
  return out;
}

// What the editor wrote to the debug process, from the call log.
std::string writtenToProcess() {
  std::string written;
  for (const auto &entry : headless::callLog()) {
    if (entry.rfind("ps_ui_process_write(", 0) == 0) {
      written += entry;
    }
  }
  return written;
}

headless::ProcessAnswer outlineRuns() {
  headless::ProcessAnswer answer;
  answer.output = "{\"outlineVersion\": 1, \"entry\": \"/main\", \"definitions\": []}\n";
  return answer;
}

// The debug session that stops at the entry (before the first click) and replies to each later click with the frames of
// one step; it does not end by itself. `lead` clicks come before the first step.
headless::ProcessAnswer session(int steps, int lead = 0) {
  headless::ProcessAnswer answer;
  answer.output = framesOf("seg_start.frames");
  answer.hangs = true;
  for (int step = 1; step <= steps; ++step) {
    answer.later.emplace_back(lead + step, framesOf("seg_step" + std::to_string(step) + ".frames"));
  }
  return answer;
}

// Opens the project and inspects it, then runs `clicks` (the ids of display boxes) and closes the window; `answer` is the
// scripted session. The display handle is learned by a first run with no clicks.
uint64_t displayHandleOf(const std::string &root) {
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushProcessAnswer(session(0));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandInspect);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  return headless::windowDisplay(EditorWindow);
}

void inspect(const std::string &root,
             uint64_t display,
             const headless::ProcessAnswer &answer,
             const std::vector<std::string> &clicks) {
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  // The session starts with Inspect: the actions queued after it are the clicks and the close.
  headless::pushCommand(CommandInspect);
  for (const std::string &click : clicks) {
    headless::pushDisplayClick(display, click);
  }
  headless::pushCloseWindow(EditorWindow);
  headless::pushProcessAnswer(answer);
  runEditor();
}
} // namespace

TEST_CASE("Inspect Program starts the VM on the project's entry and shows the stopped program's "
          "objects") {
  const std::string root = makeProject("objects");
  const uint64_t display = displayHandleOf(root);
  REQUIRE(display != 0);
  CHECK(headless::windowState(EditorWindow).developmentArea);
  // One process for the outline and one for the session: primevm, on main.prime, with the project as an import root.
  CHECK(countCalls("ps_ui_process_start(\"primec\"") == 1);
  CHECK(countCalls("ps_ui_process_start(\"primevm\", \"" + root + "/main.prime\\n--import-path\\n" +
                   root + "\\n--debug-dap\"") == 1);
  // The client asked to initialize and launch, then for the state at the entry stop.
  const std::string written = writtenToProcess();
  CHECK(written.find("\\\"command\\\":\\\"initialize\\\"") != std::string::npos);
  CHECK(written.find("\\\"command\\\":\\\"launch\\\"") != std::string::npos);
  CHECK(written.find("\\\"command\\\":\\\"primestruct/snapshot\\\"") != std::string::npos);
  const std::vector<std::string> nodes = headless::displayNodes(display);
  // The controls of a stopped program, the reason, and the tree: the call stack, the objects by namespace and struct.
  CHECK(lineWith(nodes, "link id=dbg-continue") < 0);
  CHECK(lineWith(nodes, "id=dbg-continue") > 0);
  CHECK(lineWith(nodes, "id=dbg-step") > 0);
  CHECK(lineWith(nodes, "id=dbg-stop") > 0);
  CHECK(lineWith(nodes, "text \"Stopped at the start of the program\"") > 0);
  CHECK(lineWith(nodes, "title \"Call stack\"") > 0);
  CHECK(lineWith(nodes, "text \"/main line 21\"") > 0);
  CHECK(lineWith(nodes, "title \"Segment\"") > 0);
  CHECK(lineWith(nodes, "id=dbg-sel:s:/Segment") > 0);
  CHECK(lineWith(nodes, "id=dbg-sel:o:0:seg") > 0);
  CHECK(lineWith(nodes, "id=dbg-sel:o:0:flags") > 0);
}

namespace {
// Opens the project in the editor with `tabsBefore` new tabs before Inspect Program and `tabsAfter` after it, then closes
// the first window; returns the number of windows whose development area shows the stopped program.
int windowsInspecting(const std::string &root, int tabsBefore, int tabsAfter) {
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  for (int i = 0; i < tabsBefore; ++i) {
    headless::pushCommand(CommandNewTab);
  }
  headless::pushCommand(CommandInspect);
  for (int i = 0; i < tabsAfter; ++i) {
    headless::pushCommand(CommandNewTab);
  }
  headless::pushCloseWindow(EditorWindow);
  headless::pushProcessAnswer(session(0));
  runEditor();
  int shown = 0;
  for (const uint64_t window : headless::windowHandles()) {
    const uint64_t display = headless::windowDisplay(window);
    if (display != 0 && lineWith(headless::displayNodes(display), "id=dbg-continue") > 0) {
      ++shown;
    }
  }
  return shown;
}
} // namespace

TEST_CASE("two windows share one description of the inspector") {
  const std::string root = makeProject("shared");
  CHECK(windowsInspecting(root, 0, 0) == 1);
  const int single = countCalls("ps_ui_note_step(\"describe inspector\")");
  REQUIRE(single >= 1);
  // A second window open when the program stops is drawn from the description the first one made.
  CHECK(windowsInspecting(root, 1, 0) == 2);
  CHECK(countCalls("ps_ui_note_step(\"describe inspector\")") == single);
}

TEST_CASE("a window opened after the program stopped shows the stop without describing it again") {
  const std::string root = makeProject("late");
  CHECK(windowsInspecting(root, 0, 0) == 1);
  const int single = countCalls("ps_ui_note_step(\"describe inspector\")");
  REQUIRE(single >= 1);
  CHECK(windowsInspecting(root, 0, 1) == 2);
  CHECK(countCalls("ps_ui_note_step(\"describe inspector\")") == single);
}

TEST_CASE("a click on an object shows its fields, value first") {
  const std::string root = makeProject("fields");
  const uint64_t display = displayHandleOf(root);
  REQUIRE(display != 0);
  inspect(root,
          display,
          session(4),
          {"dbg-step", "dbg-step", "dbg-step", "dbg-step", "dbg-sel:o:0:seg"});
  const std::vector<std::string> nodes = headless::displayNodes(display);
  // The object is selected and its fields are on the right: the nested struct is a heading, its fields indented, and
  // the values are the ones after the four steps (the struct of line 22 is built).
  CHECK(lineWith(nodes, "header id=dbg-sel:o:0:seg") > 0);
  CHECK(lineWith(nodes, "id=dbg-sel:o:0:seg") > 0);
  CHECK(lineWith(nodes, "title \"seg\"") > 0);
  CHECK(lineWith(nodes, "muted \"/Segment\"") > 0);
  CHECK(lineWith(nodes, "title \"start\"") > 0);
  CHECK(lineWith(nodes, "muted \"x\"") > 0);
  CHECK(lineWith(nodes, "text \"3\"") > 0);
  CHECK(lineWith(nodes, "text \"true\"") > 0);
  CHECK(lineWith(nodes, "text \"2.5\"") > 0);
}

TEST_CASE("a step to the next line asks the VM and the values of the new stop are shown") {
  const std::string root = makeProject("step");
  const uint64_t display = displayHandleOf(root);
  REQUIRE(display != 0);
  // At the entry the VM is on line 21; after four steps the VM is on line 25 and `first` is 8.
  inspect(root, display, session(0), {"dbg-sel:f:0"});
  std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "title \"/main line 21\"") > 0);
  CHECK(lineWith(nodes, "muted \"first\"") > 0);
  inspect(root,
          display,
          session(4, 1),
          {"dbg-sel:f:0", "dbg-step", "dbg-step", "dbg-step", "dbg-step"});
  nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "text \"Stopped after a step\"") > 0);
  CHECK(lineWith(nodes, "title \"/main line 25\"") > 0);
  CHECK(lineWith(nodes, "text \"8\"") > 0);
  // Each click sent `next` (more than one VM step for a line: the client asked again until the line changed).
  CHECK(countCalls("ps_ui_process_write(") > 8);
  CHECK(writtenToProcess().find("\\\"command\\\":\\\"next\\\"") != std::string::npos);
}

TEST_CASE("Continue resumes the program and the end of the program is told") {
  const std::string root = makeProject("continue");
  const uint64_t display = displayHandleOf(root);
  REQUIRE(display != 0);
  headless::ProcessAnswer answer = session(0);
  answer.later.emplace_back(1, framesOf("seg_exit.frames"));
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandInspect);
  headless::pushCommand(CommandContinue);
  headless::pushCloseWindow(EditorWindow);
  headless::pushProcessAnswer(answer);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(writtenToProcess().find("\\\"command\\\":\\\"continue\\\"") != std::string::npos);
  CHECK(lineWith(nodes, "text \"The program ended with code 11\"") > 0);
  // The program is over: Run starts it again, and there is no Step or Stop.
  CHECK(lineWith(nodes, "id=dbg-run") > 0);
  CHECK(lineWith(nodes, "id=dbg-step") < 0);
  // The state of the last stop stays on the screen.
  CHECK(lineWith(nodes, "id=dbg-sel:o:0:seg") > 0);
}

TEST_CASE("a crash of the inspected program ends only the session") {
  const std::string root = makeProject("crash");
  const uint64_t display = displayHandleOf(root);
  REQUIRE(display != 0);
  headless::ProcessAnswer crash;
  crash.output = framesOf("seg_start.frames");
  crash.errors = "primevm: internal error\nmore words";
  crash.status = -11;
  // After the crash the editor goes on: the click on "Boxes" shows the box view again.
  inspect(root, display, crash, {"dbg-close"});
  std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "id=dbg-continue") < 0);
  CHECK(lineWith(nodes, "id=dbg-close") < 0);
  CHECK(lineWith(nodes, "title \"program\"") > 0);
  CHECK(countCalls("ps_ui_alert(") == 0);
  // Without the click the window shows what went wrong, in words, and Run to try again.
  inspect(root, display, crash, {});
  nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "error \"primevm: internal error\"") > 0);
  CHECK(lineWith(nodes, "id=dbg-run") > 0);
  CHECK(lineWith(nodes, "id=dbg-continue") < 0);
}

TEST_CASE("Stop ends the session and its process") {
  const std::string root = makeProject("stop");
  const uint64_t display = displayHandleOf(root);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandInspect);
  headless::pushCommand(CommandStop);
  headless::pushCloseWindow(EditorWindow);
  headless::pushProcessAnswer(session(0));
  runEditor();
  CHECK(writtenToProcess().find("\\\"command\\\":\\\"disconnect\\\"") != std::string::npos);
  // The process of the session was stopped, the outline run's was not.
  CHECK(countCalls("ps_ui_process_stop(") >= 1);
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "id=dbg-run") > 0);
  CHECK(lineWith(nodes, "id=dbg-stop") < 0);
}

TEST_CASE("a folder that is no project has nothing to inspect") {
  namespace fs = std::filesystem;
  const fs::path root = primec::testing::testScratchDir("native_ui_editor_inspector_plain");
  fs::remove_all(root);
  fs::create_directories(root);
  std::ofstream(root / "notes.txt") << "text\n";
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root.string());
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandInspect);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_process_start(") == 0);
  CHECK_FALSE(headless::windowState(EditorWindow).developmentArea);
}

TEST_CASE("a launch with no folder starts no process and draws no inspector") {
  headless::reset();
  headless::pushCommand(CommandInspect);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_process_start(") == 0);
  CHECK(headless::windowDisplay(EditorWindow) == 0);
}
