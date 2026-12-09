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

// Run > Format Document of the editor's development mode (examples/apps/text_editor/main.prime, TODO-7141): the active
// tab's saved file is formatted by `primec --format` in a process, and the output replaces the text as one edit. The
// headless backend starts no process: each start gets a scripted answer (the formatted text, or a failure with the
// compiler's message). Every case runs the editor on the VM and again as the compiled programs (the mirror); no window is
// opened.
TEST_SUITE_BEGIN("primestruct.ui.editor_format");

namespace {
constexpr int32_t CommandOpen = 1000001;
constexpr int32_t CommandOpenFolder = 1000073;
constexpr int32_t CommandFormatDocument = 1000079;
constexpr uint64_t EditorWindow = 1;
constexpr uint64_t EditorView = 2;
const char *const Untidy = "[return<int>]\nmain( ) {\nreturn(1)\n}\n";
const char *const Tidy = "[return<int>]\nmain() {\n  return(1)\n}\n";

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

// A project: a main.prime in an untidy layout. Each case gets its own folder.
std::string makeProject(const std::string &name) {
  namespace fs = std::filesystem;
  const fs::path root = primec::testing::testScratchDir("native_ui_editor_format_" + name);
  fs::remove_all(root);
  fs::create_directories(root);
  std::ofstream(root / "main.prime") << Untidy;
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

bool logHolds(const std::string &prefix, const std::string &part) {
  for (const auto &entry : headless::callLog()) {
    if (entry.rfind(prefix, 0) == 0 && entry.find(part) != std::string::npos) {
      return true;
    }
  }
  return false;
}

headless::ProcessAnswer outlineRuns() {
  headless::ProcessAnswer answer;
  answer.output = "{\"outlineVersion\": 1, \"entry\": \"/main\", \"definitions\": []}\n";
  return answer;
}

// Opens the project and its main.prime in the tab, then formats it; `answer` is what the compiler says. `typed` is text the
// user types before the command.
void formatDocument(const std::string &root,
                    const headless::ProcessAnswer &answer,
                    const std::string &typed = "") {
  headless::reset();
  headless::pushProcessAnswer(outlineRuns());
  headless::pushProcessAnswer(answer);
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushOpenPanelAnswer(root + "/main.prime");
  headless::pushCommand(CommandOpen);
  if (!typed.empty()) {
    headless::pushTypeText(EditorView, typed);
  }
  headless::pushCommand(CommandFormatDocument);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
}
} // namespace

TEST_CASE(
    "Format Document runs primec --format on the saved file and replaces the text in one edit") {
  const std::string root = makeProject("replaces");
  headless::ProcessAnswer answer;
  answer.output = Tidy;
  formatDocument(root, answer);
  CHECK(countCalls("ps_ui_process_start(\"primec\", \"--format\\n--import-path\\n" + root + "\\n" +
                   root + "/main.prime\"") == 1);
  CHECK(countCalls("ps_ui_text_view_replace_range(") == 1);
  CHECK(logHolds("ps_ui_text_view_replace_range(", "main() {\\n  return(1)"));
  CHECK(countCalls("ps_ui_alert(\"The document could not be formatted.\"") == 0);
}

TEST_CASE("Format Document keeps the text and shows the compiler's message when the format fails") {
  const std::string root = makeProject("fails");
  headless::ProcessAnswer answer;
  answer.status = 2;
  answer.errors = "Format error: main.prime:1:1: the file has a comment\n";
  formatDocument(root, answer);
  CHECK(countCalls("ps_ui_process_start(\"primec\", \"--format") == 1);
  CHECK(countCalls("ps_ui_text_view_replace_range(") == 0);
  CHECK(countCalls("ps_ui_alert(\"The document could not be formatted.\"") == 1);
  CHECK(logHolds("ps_ui_alert(", "the file has a comment"));
}

TEST_CASE("Format Document refuses a tab with unsaved edits and starts no process") {
  const std::string root = makeProject("unsaved");
  headless::ProcessAnswer answer;
  answer.output = Tidy;
  formatDocument(root, answer, "x");
  CHECK(countCalls("ps_ui_process_start(\"primec\", \"--format") == 0);
  CHECK(countCalls("ps_ui_text_view_replace_range(") == 0);
  CHECK(countCalls("ps_ui_alert(\"Save the document before formatting it.\"") == 1);
}

TEST_CASE("Format Document of a text that is already formatted changes nothing") {
  const std::string root = makeProject("already");
  std::ofstream(root + "/main.prime", std::ios::trunc) << Tidy;
  headless::ProcessAnswer answer;
  answer.output = Tidy;
  formatDocument(root, answer);
  CHECK(countCalls("ps_ui_process_start(\"primec\", \"--format") == 1);
  CHECK(countCalls("ps_ui_text_view_replace_range(") == 0);
}

TEST_SUITE_END();
