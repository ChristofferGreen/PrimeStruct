#include "primec/embed/ScriptEngine.h"
#include "primec/testing/TestScratch.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "tests/unit/ui/CompiledEditorMirror.h"

#include "third_party/doctest.h"

#include <filesystem>
#include <fstream>
#include <string>

namespace headless = primec::ui::headless;
using primec::embed::Script;
using primec::embed::ScriptEngine;

// File > Reload of the editor (examples/apps/text_editor/main.prime): the current tab reads its file again from disk.
// Every case runs the editor on the VM and again as the compiled programs (the mirror).
TEST_SUITE_BEGIN("primestruct.ui.editor_reload");

namespace {
constexpr int32_t CommandOpen = 1000001;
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

TEST_SUITE_END();
