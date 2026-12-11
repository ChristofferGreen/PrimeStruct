#include "primec/embed/ScriptEngine.h"
#include "tests/support/TestScratch.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "tests/unit/ui/CompiledEditorMirror.h"

#include "third_party/doctest.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace headless = primec::ui::headless;
using primec::embed::Script;
using primec::embed::ScriptEngine;

// Run > Toggle Breakpoint of the editor's development mode (examples/apps/text_editor/main.prime, docs/architecture/VmInspectorPlan.md
// section 12): the caret line of the current tab is set as a line breakpoint of the inspected program, and removed by a
// second toggle or a click on its row. The scripted process answers are transcripts of `primevm --debug-dap`
// (tests/fixtures/inspector); no window is opened.
TEST_SUITE_BEGIN("primestruct.ui.editor_breakpoints");

namespace {
constexpr int32_t CommandOpenFolder = 1000073;
constexpr int32_t CommandInspect = 1000075;
constexpr int32_t CommandContinue = 1000076;
constexpr int32_t CommandToggleBreakpoint = 1000081;
constexpr uint64_t EditorWindow = 1;
constexpr uint64_t EditorView = 2;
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

// Runs the editor with `arguments` (the files it opens) on the VM and again as the compiled programs.
void runEditor(const std::vector<std::string> &arguments) {
  const Script script = compileEditor();
  compiled_editor::Mirror mirror;
  const auto result = script.run(arguments);
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 0);
  mirror.expectSame(result.exitCode, arguments);
}

// A project whose main.prime has 30 lines of two bytes each, so line 24 starts at byte 46.
constexpr int32_t Line24 = 46;
std::string makeProject(const std::string &name) {
  namespace fs = std::filesystem;
  const fs::path root = primec::testing::testScratchDir("native_ui_editor_breakpoints_" + name);
  fs::remove_all(root);
  fs::create_directories(root);
  std::ofstream file(root / "main.prime");
  for (int line = 0; line < 30; ++line) {
    file << "x\n";
  }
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

int lineWith(const std::vector<std::string> &lines, const std::string &part) {
  for (size_t i = 0; i < lines.size(); ++i) {
    if (lines[i].find(part) != std::string::npos) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

std::string framesOf(const std::string &name) {
  std::ifstream file(Fixtures + name, std::ios::binary);
  std::string out;
  for (std::string line; std::getline(file, line);) {
    out += "Content-Length: " + std::to_string(line.size()) + "\r\n\r\n" + line;
  }
  return out;
}

std::string writtenToProcess() {
  std::string written;
  for (const auto &entry : headless::callLog()) {
    if (entry.rfind("ps_ui_process_write(", 0) == 0) {
      written += entry;
    }
  }
  return written;
}

// How often `part` occurs in `text`.
int occurrences(const std::string &text, const std::string &part) {
  int count = 0;
  for (size_t at = text.find(part); at != std::string::npos;
       at = text.find(part, at + part.size())) {
    ++count;
  }
  return count;
}

headless::ProcessAnswer outlineRuns() {
  headless::ProcessAnswer answer;
  answer.output = "{\"outlineVersion\": 1, \"entry\": \"/main\", \"definitions\": []}\n";
  return answer;
}

// The session that stops at the entry; `later` are frames delivered after that many of the actions that follow Inspect.
headless::ProcessAnswer session(std::vector<std::pair<int32_t, std::string>> later) {
  headless::ProcessAnswer answer;
  answer.output = framesOf("seg_start.frames");
  answer.hangs = true;
  answer.later = std::move(later);
  return answer;
}

// Opens the project with its main.prime in the first tab, puts the caret on line 24, starts the session and runs
// `commands` after it, then clicks `clicks` on the development area `display` (learned from an earlier run) and closes the
// window.
void toggleSession(const std::string &root,
                   const headless::ProcessAnswer &answer,
                   const std::vector<int32_t> &commands,
                   uint64_t display = 0,
                   const std::vector<std::string> &clicks = {}) {
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushSelectText(EditorView, Line24, Line24);
  headless::pushCommand(CommandInspect);
  for (const int32_t command : commands) {
    headless::pushCommand(command);
  }
  for (const std::string &click : clicks) {
    headless::pushDisplayClick(display, click);
  }
  headless::pushCloseWindow(EditorWindow);
  headless::pushProcessAnswer(answer);
  runEditor({root + "/main.prime"});
}
} // namespace

TEST_CASE("Toggle Breakpoint sends the caret line, the stop shows its reason and a second toggle "
          "removes it") {
  const std::string root = makeProject("toggle");
  toggleSession(root,
                session({{2, framesOf("bp_stop.frames")}}),
                {CommandToggleBreakpoint, CommandContinue, CommandToggleBreakpoint});
  const std::string written = writtenToProcess();
  // The first toggle sent line 24 of the file; the second, with nothing left set, sent an empty list.
  CHECK(occurrences(written, "\\\"command\\\":\\\"setBreakpoints\\\"") == 2);
  CHECK(written.find("\\\"path\\\":\\\"" + root + "/main.prime\\\"") != std::string::npos);
  CHECK(written.find("\\\"breakpoints\\\":[{\\\"line\\\":24}]") != std::string::npos);
  CHECK(written.find("\\\"breakpoints\\\":[]") != std::string::npos);
  const uint64_t display = headless::windowDisplay(EditorWindow);
  REQUIRE(display != 0);
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "text \"Stopped at a breakpoint\"") > 0);
  CHECK(lineWith(nodes, "id=dbg-bp:") < 0);
}

// The window and the text view of the tab of `title`, found in a window of the last run (0 when there is none).
std::pair<uint64_t, uint64_t> tabOf(const std::string &title) {
  for (const uint64_t handle : headless::windowHandles()) {
    const auto state = headless::windowState(handle);
    if (state.exists && state.title == title) {
      return {handle, state.content};
    }
  }
  return {0, 0};
}

TEST_CASE("a new session starts with the breakpoints of every file, one request per file") {
  namespace fs = std::filesystem;
  const std::string root = makeProject("two_files");
  fs::copy_file(root + "/main.prime", root + "/other.prime");
  // A first run learns the handles of the second tab.
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushOpenFile(root + "/other.prime");
  headless::pushCloseWindow(EditorWindow);
  runEditor({root + "/main.prime"});
  const auto other = tabOf(root + "/other.prime");
  REQUIRE(other.first != 0);
  // Toggles in both tabs while no session goes, then Inspect Program: both lines are sent at `initialized`.
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushOpenFile(root + "/other.prime");
  headless::pushActivateWindow(EditorWindow);
  headless::pushSelectText(EditorView, Line24, Line24);
  headless::pushCommand(CommandToggleBreakpoint);
  headless::pushActivateWindow(other.first);
  headless::pushSelectText(other.second, 4, 4);
  headless::pushCommand(CommandToggleBreakpoint);
  headless::pushCommand(CommandInspect);
  headless::pushCloseWindow(EditorWindow);
  headless::pushProcessAnswer(session({}));
  runEditor({root + "/main.prime"});
  const std::string written = writtenToProcess();
  CHECK(occurrences(written, "\\\"command\\\":\\\"setBreakpoints\\\"") == 2);
  CHECK(written.find("\\\"path\\\":\\\"" + root +
                     "/main.prime\\\"},\\\"breakpoints\\\":[{\\\"line\\\":24}]") !=
        std::string::npos);
  CHECK(written.find("\\\"path\\\":\\\"" + root +
                     "/other.prime\\\"},\\\"breakpoints\\\":[{\\\"line\\\":3}]") !=
        std::string::npos);
}

TEST_CASE("a set breakpoint is listed in the inspector and a click on its row removes it") {
  const std::string root = makeProject("row");
  toggleSession(root, session({}), {CommandToggleBreakpoint});
  const uint64_t display = headless::windowDisplay(EditorWindow);
  REQUIRE(display != 0);
  std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "text \"main.prime:24\"") > 0);
  CHECK(lineWith(nodes, "id=dbg-bp:0") > 0);
  toggleSession(root, session({}), {CommandToggleBreakpoint}, display, {"dbg-bp:0"});
  nodes = headless::displayNodes(headless::windowDisplay(EditorWindow));
  CHECK(lineWith(nodes, "id=dbg-bp:") < 0);
  CHECK(occurrences(writtenToProcess(), "\\\"breakpoints\\\":[]") == 1);
}

TEST_CASE("a line the adapter calls ambiguous is sent again with the first column it names") {
  const std::string root = makeProject("ambiguous");
  toggleSession(root, session({{1, framesOf("bp_ambiguous.frames")}}), {CommandToggleBreakpoint});
  const std::string written = writtenToProcess();
  CHECK(occurrences(written, "\\\"command\\\":\\\"setBreakpoints\\\"") == 2);
  CHECK(written.find("\\\"breakpoints\\\":[{\\\"line\\\":24,\\\"column\\\":3}]") !=
        std::string::npos);
}

TEST_CASE("a click in the gutter toggles the breakpoint of its line and marks it") {
  constexpr int32_t CommandLineNumbers = 1000005;
  const std::string root = makeProject("gutter");
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandLineNumbers);
  headless::pushCommand(CommandInspect);
  headless::pushGutterClick(EditorView, 24);
  headless::pushGutterClick(EditorView, 24);
  headless::pushGutterClick(EditorView, 25);
  headless::pushCloseWindow(EditorWindow);
  headless::pushProcessAnswer(session({}));
  runEditor({root + "/main.prime"});
  const std::string written = writtenToProcess();
  // The first click sets line 24, the second removes it, the third sets line 25: three requests.
  CHECK(occurrences(written, "\\\"command\\\":\\\"setBreakpoints\\\"") == 3);
  CHECK(written.find("\\\"breakpoints\\\":[{\\\"line\\\":24}]") != std::string::npos);
  CHECK(written.find("\\\"breakpoints\\\":[]") != std::string::npos);
  CHECK(written.find("\\\"breakpoints\\\":[{\\\"line\\\":25}]") != std::string::npos);
  // The gutter shows what is set: line 24, then none, then line 25.
  CHECK(countCalls("ps_ui_text_view_set_gutter_marks(2, \"24\")") == 1);
  CHECK(countCalls("ps_ui_text_view_set_gutter_marks(2, \"\")") >= 1);
  CHECK(countCalls("ps_ui_text_view_set_gutter_marks(2, \"25\")") == 1);
}

TEST_CASE("a click in the gutter outside development mode sends nothing") {
  constexpr int32_t CommandLineNumbers = 1000005;
  const std::string root = makeProject("gutter_plain");
  headless::reset();
  headless::pushCommand(CommandLineNumbers);
  headless::pushGutterClick(EditorView, 24);
  headless::pushCloseWindow(EditorWindow);
  runEditor({root + "/main.prime"});
  CHECK(countCalls("ps_ui_process_start(") == 0);
  CHECK(countCalls("ps_ui_text_view_set_gutter_marks(") == 0);
}

TEST_CASE("Toggle Breakpoint on a tab with no file or outside development mode sends nothing") {
  const std::string root = makeProject("none");
  // A project is open, but the tab is the untitled one: no breakpoint, no request.
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandInspect);
  headless::pushCommand(CommandToggleBreakpoint);
  headless::pushCloseWindow(EditorWindow);
  headless::pushProcessAnswer(session({}));
  runEditor({});
  CHECK(writtenToProcess().find("setBreakpoints") == std::string::npos);
  // No folder: not development mode.
  headless::reset();
  headless::pushSelectText(EditorView, Line24, Line24);
  headless::pushCommand(CommandToggleBreakpoint);
  headless::pushCloseWindow(EditorWindow);
  runEditor({root + "/main.prime"});
  CHECK(countCalls("ps_ui_process_start(") == 0);
  CHECK(countCalls("ps_ui_process_write(") == 0);
}

TEST_SUITE_END();
