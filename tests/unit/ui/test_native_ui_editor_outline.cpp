#include "primec/embed/ScriptEngine.h"
#include "tests/support/TestScratch.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "tests/unit/ui/CompiledEditorMirror.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace headless = primec::ui::headless;
using primec::embed::Script;
using primec::embed::ScriptEngine;

// The editor rebuilds the outline of an opened project in a background process (examples/apps/text_editor/main.prime,
// docs/architecture/AiWorkflowPlan.md section 4.1): the compiler starts when a project opens, when a source file in it is saved and when
// one changes on disk; a newer run replaces an older one; a folder that is no project starts nothing. The headless backend
// starts no process: it answers each start with a scripted answer, and the log shows the calls. Every case runs the editor on
// the VM and again as the compiled programs (the mirror).
TEST_SUITE_BEGIN("primestruct.ui.editor_outline");

namespace {
constexpr int32_t CommandSave = 1000002;
constexpr int32_t CommandOpenFolder = 1000073;
constexpr uint64_t EditorWindow = 1;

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

void runEditorOn(const Script &script, bool mirrored) {
  compiled_editor::Mirror mirror;
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 0);
  if (mirrored) {
    mirror.expectSame(result.exitCode);
  }
}

void runEditor() {
  runEditorOn(compileEditor(), true);
}

// A project: a main.prime and a library file under it, and a note that is no source. Each case gets its own folder.
std::string makeProject(const std::string &name) {
  namespace fs = std::filesystem;
  const fs::path root = primec::testing::testScratchDir("native_ui_editor_outline_" + name);
  fs::remove_all(root);
  fs::create_directories(root / "src");
  std::ofstream(root / "main.prime") << "main\n";
  std::ofstream(root / "src" / "lib.prime") << "lib\n";
  std::ofstream(root / "notes.md") << "notes\n";
  return root.string();
}

// A folder that is no project: no main.prime or make.prime at its root and no .ps folder.
std::string makePlainFolder(const std::string &name) {
  namespace fs = std::filesystem;
  const fs::path root = primec::testing::testScratchDir("native_ui_editor_outline_" + name);
  fs::remove_all(root);
  fs::create_directories(root / "src");
  std::ofstream(root / "readme.md") << "readme\n";
  std::ofstream(root / "src" / "lib.prime") << "lib\n";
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

uint64_t returnedHandle(const std::string &prefix) {
  uint64_t found = 0;
  for (const auto &entry : headless::callLog()) {
    const size_t arrow = entry.rfind(" -> ");
    if (entry.rfind(prefix, 0) == 0 && arrow != std::string::npos) {
      found = std::strtoull(entry.c_str() + arrow + 4, nullptr, 10);
    }
  }
  return found;
}

// The call that starts the compiler on the outline of `root`.
std::string outlineStart(const std::string &root, const std::string &entry = "main.prime") {
  return "ps_ui_process_start(\"primec\", \"--emit=outline\\n--import-path\\n" + root + "\\n" +
         root + "/" + entry + "\", \"" + root + "\", 60000) -> ";
}

// The handles of the tree and the watch the editor makes when a project opens; they depend only on what it creates before.
struct Handles {
  uint64_t tree = 0;
  uint64_t watch = 0;
};

Handles projectHandles() {
  static const Handles handles = [] {
    const std::string root = makeProject("handles");
    headless::reset();
    headless::pushOpenFolderPanelAnswer(root);
    headless::pushCommand(CommandOpenFolder);
    headless::pushCloseWindow(EditorWindow);
    runEditorOn(compileEditor(), false);
    Handles found;
    found.tree = returnedHandle("ps_ui_tree_create()");
    found.watch = returnedHandle("ps_ui_folder_watch(");
    return found;
  }();
  REQUIRE(handles.tree != 0);
  REQUIRE(handles.watch != 0);
  return handles;
}

headless::ProcessAnswer succeeds(const std::string &outline) {
  headless::ProcessAnswer answer;
  answer.output = outline;
  return answer;
}

headless::ProcessAnswer hangs() {
  headless::ProcessAnswer answer;
  answer.hangs = true;
  return answer;
}

// How many process events the editor took off the queue.
int deliveredExits() {
  return countCalls("ps_ui_wait_event() -> process_exit");
}
int deliveredOutputs() {
  return countCalls("ps_ui_wait_event() -> process_output");
}
} // namespace

TEST_CASE("opening a project starts the compiler once on its main.prime with the folder as an "
          "import root") {
  const std::string root = makeProject("opens");
  headless::reset();
  headless::pushProcessAnswer(succeeds("{}"));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_process_start(") == 1);
  const uint64_t process = returnedHandle("ps_ui_process_start(");
  REQUIRE(process != 0);
  const auto &log = headless::callLog();
  CHECK(std::find(log.begin(), log.end(), outlineStart(root) + std::to_string(process)) !=
        log.end());
  // The run ended with its answer: its output and exit reached the editor, which stopped nothing.
  CHECK(deliveredOutputs() == 1);
  CHECK(deliveredExits() == 1);
  CHECK(countCalls("ps_ui_process_stop(") == 0);
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE("a launch with no folder, a folder with no project and a cancelled panel make no process "
          "call") {
  headless::reset();
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  for (const std::string &call : headless::callLog()) {
    CHECK(call.find("ps_ui_process") == std::string::npos);
    CHECK(call.find("process_exit") == std::string::npos);
  }
  const std::string plain = makePlainFolder("plain");
  headless::reset();
  headless::pushOpenFolderPanelAnswer(plain);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandOpenFolder); // cancelled
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_tree_create(") == 1);
  CHECK(countCalls("ps_ui_process") == 0);
}

// Opens `root` and returns after the editor closed; the call log tells what ran.
void openProjectFolder(const std::string &root) {
  headless::reset();
  headless::pushProcessAnswer(succeeds("{}"));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
}

TEST_CASE("a project without main.prime starts its run on the file make.prime names") {
  namespace fs = std::filesystem;
  const std::string root = makePlainFolder("make_names");
  fs::create_directories(root + "/src");
  std::ofstream(root + "/src/app.prime") << "app\n";
  std::ofstream(root + "/lib.prime") << "lib\n";
  std::ofstream(root + "/make.prime")
      << "build(b) { b.library(\"core\", cc, \"src/app.prime\") }\n";
  openProjectFolder(root);
  CHECK(countCalls("ps_ui_process_start(") == 1);
  const auto &log = headless::callLog();
  CHECK(std::find(log.begin(),
                  log.end(),
                  outlineStart(root, "src/app.prime") +
                      std::to_string(returnedHandle("ps_ui_process_start("))) != log.end());
}

TEST_CASE("a project without main.prime and with a make.prime that names no file starts on the "
          "first top file") {
  const std::string root = makePlainFolder("make_first");
  std::ofstream(root + "/zeta.prime") << "z\n";
  std::ofstream(root + "/alpha.prime") << "a\n";
  std::ofstream(root + "/make.prime")
      << "build(b) { b.library(\"core\", cc, \"../outside.prime\") }\n";
  openProjectFolder(root);
  CHECK(countCalls("ps_ui_process_start(") == 1);
  const auto &log = headless::callLog();
  CHECK(std::find(log.begin(),
                  log.end(),
                  outlineStart(root, "alpha.prime") +
                      std::to_string(returnedHandle("ps_ui_process_start("))) != log.end());
}

TEST_CASE("a project folder with no .prime file at its top starts no run") {
  const std::string root = makePlainFolder("no_source");
  std::ofstream(root + "/make.prime") << "build(b) { }\n";
  openProjectFolder(root);
  CHECK(headless::windowState(EditorWindow).developmentArea);
  CHECK(countCalls("ps_ui_process") == 0);
}

TEST_CASE("a project with make.prime or a .ps folder but no main.prime has nothing to compile") {
  namespace fs = std::filesystem;
  const std::string built = makePlainFolder("make_only");
  std::ofstream(built + "/make.prime") << "make\n";
  const std::string marked = makePlainFolder("ps_only");
  fs::create_directories(marked + "/.ps");
  for (const std::string &root : {built, marked}) {
    headless::reset();
    headless::pushOpenFolderPanelAnswer(root);
    headless::pushCommand(CommandOpenFolder);
    headless::pushCloseWindow(EditorWindow);
    runEditor();
    CHECK(headless::windowState(EditorWindow).developmentArea);
    CHECK(countCalls("ps_ui_process") == 0);
  }
}

TEST_CASE("saving a source file of the project starts another run, saving a file outside it starts "
          "none") {
  const Handles handles = projectHandles();
  const std::string root = makeProject("save");
  const std::string outside = makePlainFolder("save_outside") + "/other.prime";
  std::ofstream(outside) << "other\n";
  headless::reset();
  headless::pushProcessAnswer(succeeds("first"));
  headless::pushProcessAnswer(succeeds("second"));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeExpand(handles.tree, root + "/src", true);
  headless::pushTreeFile(handles.tree, root + "/src/lib.prime");
  headless::pushCommand(CommandSave);
  headless::pushOpenFile(outside);
  headless::pushCommand(CommandSave);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_text_view_save_file(") == 2);
  CHECK(countCalls("ps_ui_process_start(") == 2);
  CHECK(deliveredExits() == 2);
  CHECK(countCalls("ps_ui_process_stop(") == 0);
}

TEST_CASE(
    "a change to a source file under the watched folder starts a run, other changes start none") {
  const Handles handles = projectHandles();
  const std::string root = makeProject("watch");
  const std::string elsewhere = makePlainFolder("watch_elsewhere");
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, root + "/notes.md");
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, elsewhere + "/src/lib.prime");
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, root); // the folder itself
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, root + "/src/lib.prime");
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_DELETED, root + "/src/gone.prime");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  // Opening, the library file's change and the deleted source file.
  CHECK(countCalls("ps_ui_process_start(") == 3);
  CHECK(countCalls("ps_ui_process_stop(") ==
        2); // each run was still going when the next one started
}

TEST_CASE("the watch report of the editor's own save starts no second run, a write by another "
          "program starts one") {
  const Handles handles = projectHandles();
  const std::string root = makeProject("own_save");
  const std::string file = root + "/src/lib.prime";
  headless::reset();
  headless::pushProcessAnswer(succeeds("opened"));
  headless::pushProcessAnswer(succeeds("saved"));
  headless::pushProcessAnswer(succeeds("written elsewhere"));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeExpand(handles.tree, root + "/src", true);
  headless::pushTreeFile(handles.tree, file);
  headless::pushCommand(CommandSave);
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, file); // the editor's own write
  headless::pushDiskWrite(file, "written by another program\n");
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, file);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_text_view_save_file(") == 1);
  // Opening the project, the save, and the other program's write.
  CHECK(countCalls("ps_ui_process_start(") == 3);
  CHECK(deliveredExits() == 3);
  CHECK(countCalls("ps_ui_process_stop(") == 0);
}

TEST_CASE(
    "two quick saves leave one result: the run of the first is replaced and reports nothing") {
  const Handles handles = projectHandles();
  const std::string root = makeProject("quick");
  headless::reset();
  headless::pushProcessAnswer(hangs()); // the run of opening the project never ends
  headless::ProcessAnswer second = succeeds("second");
  second.after = 1; // it would answer after the second save
  headless::pushProcessAnswer(second);
  headless::pushProcessAnswer(succeeds("third")); // the run of the second save
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeExpand(handles.tree, root + "/src", true);
  headless::pushTreeFile(handles.tree, root + "/src/lib.prime");
  headless::pushCommand(CommandSave);
  headless::pushCommand(CommandSave);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_process_start(") == 3);
  CHECK(countCalls("ps_ui_process_stop(") == 2);
  CHECK(deliveredOutputs() == 1);
  CHECK(deliveredExits() == 1);
}

TEST_CASE("a failing run is no event the editor trips over, and the next change runs again") {
  const Handles handles = projectHandles();
  const std::string root = makeProject("failing");
  headless::reset();
  headless::ProcessAnswer failing;
  failing.errors = "main.prime:1: error";
  failing.status = 1;
  headless::pushProcessAnswer(failing);
  headless::pushProcessAnswer(succeeds("fixed"));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, root + "/main.prime");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_process_start(") == 2);
  CHECK(deliveredExits() == 2);
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE("a compiler that never answers does not stop the editor from handling the next events") {
  const Handles handles = projectHandles();
  const std::string root = makeProject("hung");
  headless::reset();
  headless::pushProcessAnswer(hangs());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeExpand(handles.tree, root + "/src", true);
  headless::pushTreeFile(handles.tree, root + "/src/lib.prime");
  headless::pushTypeText(0, "typed");
  headless::pushAlertAnswer(
      1); // Don't Save when the tab closes: without an answer a scenario that never closes loops
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(headless::windowPath(EditorWindow) == root + "/src/lib.prime");
  CHECK(headless::windowState(EditorWindow).closed);
  CHECK(deliveredExits() == 0);
}

TEST_CASE("opening a folder that is no project ends the run of the project before it") {
  const std::string project = makeProject("replaced");
  const std::string plain = makePlainFolder("replaced_plain");
  headless::reset();
  headless::pushProcessAnswer(hangs());
  headless::pushOpenFolderPanelAnswer(project);
  headless::pushCommand(CommandOpenFolder);
  headless::pushOpenFolderPanelAnswer(plain);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_process_start(") == 1);
  CHECK(countCalls("ps_ui_process_stop(") == 1);
  CHECK_FALSE(headless::windowState(EditorWindow).developmentArea);
}

TEST_CASE("opening the same project again starts a new run and the session brings a project back "
          "with one") {
  const std::string root = makeProject("again");
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_process_start(") == 2);
  const std::string restored = makeProject("restored");
  headless::reset();
  headless::setPrefList("session.folder", {restored});
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_process_start(") == 1);
}

TEST_SUITE_END();
