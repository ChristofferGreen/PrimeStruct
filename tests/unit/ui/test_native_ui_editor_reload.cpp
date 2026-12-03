#include "primec/embed/ScriptEngine.h"
#include "primec/testing/TestScratch.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "tests/unit/ui/CompiledEditorMirror.h"

#include "third_party/doctest.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace headless = primec::ui::headless;
using primec::embed::Script;
using primec::embed::ScriptEngine;

// File > Reload of the editor (examples/apps/text_editor/main.prime): the current tab reads its file again from disk.
// Opening a file that a tab already holds checks it against the disk the same way.
// Every case runs the editor on the VM and again as the compiled programs (the mirror).
TEST_SUITE_BEGIN("primestruct.ui.editor_reload");

namespace {
constexpr int32_t CommandOpen = 1000001;
constexpr int32_t CommandRecent = 1000062;
constexpr int32_t CommandReload = 1000074;
constexpr uint64_t EditorWindow = 1;
constexpr uint64_t EditorView = 2;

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
  compiled_editor::Mirror mirror;
  const auto result = compileEditor().run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 0);
  mirror.expectSame(result.exitCode);
}

std::string writeScratch(const std::string &name, const std::string &contents) {
  const std::filesystem::path path = primec::testing::testScratchDir("native_ui_editor_reload") / name;
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << contents;
  return path.string();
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

int countContaining(const std::string &text) {
  int count = 0;
  for (const auto &entry : headless::callLog()) {
    if (entry.find(text) != std::string::npos) {
      ++count;
    }
  }
  return count;
}

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string viewText(uint64_t view) {
  return ps_ui_text_view_get_text(view);
}

// Opens `file` in the first tab (the open panel answers with it).
void openFile(const std::string &file) {
  headless::pushCommand(CommandOpen);
  headless::pushOpenPanelAnswer(file);
}
} // namespace

TEST_CASE("editor reload shows the new disk text of a clean tab and enables its menu item") {
  const std::string file = writeScratch("clean.txt", "old\n");
  headless::reset();
  openFile(file);
  headless::pushDiskWrite(file, "new text\n");
  headless::pushCommand(CommandReload);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "new text\n");
  CHECK(countCalls("ps_ui_text_view_load_file(") == 2);
  CHECK(headless::windowState(EditorWindow).title == file);
  CHECK_FALSE(headless::windowState(EditorWindow).edited);
  CHECK(countCalls("ps_ui_alert(") == 0);
  // The untitled tab disabled the item; opening the file enabled it (and the closed window disabled it again).
  CHECK(countContaining(", 1000074, false)") >= 1);
  CHECK(countContaining(", 1000074, true)") == 1);
}

TEST_CASE("editor reload of a tab with unsaved edits keeps them when the user cancels") {
  const std::string file = writeScratch("cancel.txt", "old\n");
  headless::reset();
  openFile(file);
  headless::pushTypeText(0, "my edit");
  headless::pushDiskWrite(file, "disk\n");
  headless::pushCommand(CommandReload);
  headless::pushAlertAnswer(1); // Cancel
  headless::pushAlertAnswer(1); // Don't Save when the tab closes
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "old\nmy edit");
  CHECK(countCalls("ps_ui_text_view_load_file(") == 1);
  CHECK(countCalls("ps_ui_alert(\"Do you want to reload the file?\"") == 1);
}

TEST_CASE("editor reload of a tab with unsaved edits shows the disk text when the user chooses Reload") {
  const std::string file = writeScratch("discard.txt", "old\n");
  headless::reset();
  openFile(file);
  headless::pushTypeText(0, "my edit");
  headless::pushDiskWrite(file, "disk\n");
  headless::pushCommand(CommandReload);
  headless::pushAlertAnswer(0); // Reload
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "disk\n");
  CHECK(countCalls("ps_ui_text_view_load_file(") == 2);
  CHECK_FALSE(headless::windowState(EditorWindow).edited);
  CHECK(countCalls("ps_ui_alert(") == 1); // the question; closing the clean tab asks nothing
  CHECK(headless::windowState(EditorWindow).closed);
}

TEST_CASE("editor reload is disabled for a tab with no file and does nothing there") {
  headless::reset();
  headless::pushTypeText(0, "draft");
  headless::pushCommand(CommandReload);
  headless::pushAlertAnswer(1); // Don't Save when the tab closes
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countContaining(", 1000074, false)") == 1);
  CHECK(countCalls("ps_ui_text_view_load_file(") == 0);
  CHECK(countCalls("ps_ui_alert(\"Do you want to reload the file?\"") == 0);
  CHECK(headless::windowState(EditorWindow).title == "Untitled");
}

TEST_CASE("editor reload of a file that is gone leaves the tab as it was and says so") {
  const std::string file = writeScratch("gone.txt", "old\n");
  headless::reset();
  openFile(file);
  headless::pushDiskRemove(file);
  headless::pushCommand(CommandReload);
  headless::pushAlertAnswer(0); // OK
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "old\n");
  CHECK(headless::windowState(EditorWindow).title == file);
  CHECK(countCalls("ps_ui_alert(\"The file could not be reloaded.\", \"cannot open " + file) == 1);
  CHECK(headless::windowState(EditorWindow).closed);
}

TEST_CASE("opening a file that is already in a tab and unchanged on disk only selects the tab") {
  const std::string file = writeScratch("reopen_same.txt", "old\n");
  headless::reset();
  openFile(file);
  openFile(file);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "old\n");
  CHECK(countCalls("ps_ui_text_view_load_file(") == 1);
  CHECK(countCalls("ps_ui_window_create(\"Untitled\"") == 1);
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE("opening a changed file that is already in a clean tab reloads it") {
  const std::string file = writeScratch("reopen_clean.txt", "old\n");
  headless::reset();
  openFile(file);
  headless::pushDiskWrite(file, "new text\n");
  openFile(file);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "new text\n");
  CHECK(countCalls("ps_ui_text_view_load_file(") == 2);
  CHECK(countCalls("ps_ui_window_create(\"Untitled\"") == 1);
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE("reopening a file with unsaved edits and a changed disk saves on Save") {
  const std::string file = writeScratch("reopen_save.txt", "old\n");
  headless::reset();
  openFile(file);
  headless::pushTypeText(0, "my edit");
  headless::pushDiskWrite(file, "disk\n");
  openFile(file);
  headless::pushAlertAnswer(0); // Save
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(readFile(file) == "old\nmy edit");
  CHECK(viewText(EditorView) == "old\nmy edit");
  CHECK(countCalls("ps_ui_alert(") == 1);
  CHECK_FALSE(headless::windowState(EditorWindow).edited);
}

TEST_CASE("reopening a file with unsaved edits and a changed disk reloads on Reload") {
  const std::string file = writeScratch("reopen_reload.txt", "old\n");
  headless::reset();
  openFile(file);
  headless::pushTypeText(0, "my edit");
  headless::pushDiskWrite(file, "disk\n");
  openFile(file);
  headless::pushAlertAnswer(1); // Reload
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "disk\n");
  CHECK(readFile(file) == "disk\n");
  CHECK(countCalls("ps_ui_alert(") == 1);
  CHECK_FALSE(headless::windowState(EditorWindow).edited);
  CHECK(headless::windowState(EditorWindow).title == file);
}

TEST_CASE("reopening a file with unsaved edits and a changed disk changes nothing on Cancel") {
  const std::string file = writeScratch("reopen_cancel.txt", "old\n");
  headless::reset();
  openFile(file);
  headless::pushTypeText(0, "my edit");
  headless::pushDiskWrite(file, "disk\n");
  openFile(file);
  headless::pushAlertAnswer(2); // Cancel
  headless::pushAlertAnswer(1); // Don't Save when the tab closes
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "old\nmy edit");
  CHECK(readFile(file) == "disk\n");
  CHECK(headless::windowState(EditorWindow).title == file + " - changed on disk");
  CHECK(countCalls("ps_ui_text_view_load_file(") == 1);
}

TEST_CASE("opening a changed file from the recent files checks the tab that holds it") {
  const std::string file = writeScratch("reopen_recent.txt", "old\n");
  headless::reset();
  openFile(file);
  headless::pushDiskWrite(file, "new text\n");
  headless::pushCommand(CommandRecent);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "new text\n");
  CHECK(countCalls("ps_ui_text_view_load_file(") == 2);
  CHECK(countCalls("ps_ui_window_create(\"Untitled\"") == 1);
}

namespace {
// `count` numbered lines, each ending in a line break.
std::string numberedLines(const std::string &prefix, int count) {
  std::string text;
  for (int at = 1; at <= count; ++at) {
    text += prefix + std::to_string(at) + "\n";
  }
  return text;
}
} // namespace

TEST_CASE("editor reload of a scrolled tab keeps its first visible line") {
  const std::string file = writeScratch("scrolled.txt", numberedLines("old ", 100));
  headless::reset();
  openFile(file);
  headless::pushScrollTo(EditorView, 40);
  headless::pushDiskWrite(file, numberedLines("new ", 120));
  headless::pushCommand(CommandReload);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == numberedLines("new ", 120));
  CHECK(countCalls("ps_ui_text_view_load_file(") == 2);
  CHECK(countCalls("ps_ui_text_view_set_first_line(2, 40) -> true") == 1);
  CHECK(ps_ui_text_view_first_line(EditorView) == 40);
}

TEST_CASE("editor reload to a shorter file shows the last line at the top") {
  const std::string file = writeScratch("shorter.txt", numberedLines("old ", 100));
  headless::reset();
  openFile(file);
  headless::pushScrollTo(EditorView, 60);
  headless::pushDiskWrite(file, numberedLines("new ", 10));
  headless::pushCommand(CommandReload);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == numberedLines("new ", 10));
  CHECK(ps_ui_text_view_first_line(EditorView) == 10);
}

TEST_CASE("editor reload of a tab scrolled to its start stays at the start") {
  const std::string file = writeScratch("unscrolled.txt", numberedLines("old ", 50));
  headless::reset();
  openFile(file);
  headless::pushDiskWrite(file, numberedLines("new ", 50));
  headless::pushCommand(CommandReload);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(ps_ui_text_view_first_line(EditorView) == 1);
}

TEST_CASE("opening a changed file again reloads a clean tab at its first visible line") {
  const std::string file = writeScratch("reopen_scrolled.txt", numberedLines("old ", 100));
  headless::reset();
  openFile(file);
  headless::pushScrollTo(EditorView, 25);
  headless::pushDiskWrite(file, numberedLines("new ", 100));
  openFile(file);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == numberedLines("new ", 100));
  CHECK(countCalls("ps_ui_text_view_load_file(") == 2);
  CHECK(ps_ui_text_view_first_line(EditorView) == 25);
}

TEST_CASE("editor reload of a file that is gone does not move the scroll position") {
  const std::string file = writeScratch("gone_scrolled.txt", numberedLines("old ", 100));
  headless::reset();
  openFile(file);
  headless::pushScrollTo(EditorView, 30);
  headless::pushDiskRemove(file);
  headless::pushCommand(CommandReload);
  headless::pushAlertAnswer(0); // OK
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(ps_ui_text_view_first_line(EditorView) == 30);
  CHECK(countCalls("ps_ui_text_view_set_first_line(") == 0);
}

TEST_SUITE_END();
