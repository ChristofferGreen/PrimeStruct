#include "primec/embed/ScriptEngine.h"
#include "primec/testing/TestScratch.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "tests/unit/ui/CompiledEditorMirror.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace headless = primec::ui::headless;
using primec::embed::Script;
using primec::embed::ScriptEngine;

// File > Open Folder... of the editor (examples/apps/text_editor/main.prime): the folder as a file tree beside the tabs,
// watched for changes. Every case runs the editor on the VM and again as the compiled programs (the mirror).
TEST_SUITE_BEGIN("primestruct.ui.editor_folder");

namespace {
constexpr int32_t CommandSave = 1000002;
constexpr int32_t CommandRecent = 1000062;
constexpr int32_t CommandOpenFolder = 1000073;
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

// A folder with docs/guide.md, src/main.prime and readme.md; each case gets its own.
std::string makeFolder(const std::string &name) {
  namespace fs = std::filesystem;
  const fs::path root = primec::testing::testScratchDir("native_ui_editor_folder_" + name);
  fs::remove_all(root);
  fs::create_directories(root / "docs");
  fs::create_directories(root / "src");
  std::ofstream(root / "docs" / "guide.md") << "# guide\n";
  std::ofstream(root / "src" / "main.prime") << "main\n";
  std::ofstream(root / "readme.md") << "readme\n";
  return root.string();
}

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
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

// The handle the last logged call that starts with `prefix` returned ("ps_ui_tree_create() -> 7" is 7); 0 for none.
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

std::string viewText(uint64_t view) {
  return ps_ui_text_view_get_text(view);
}

// The handles of the tree and of the watch of the folder, which the editor makes when the folder opens. They depend only
// on what the editor creates before that, so one run finds them for the scenarios that name them in advance.
struct FolderHandles {
  uint64_t tree = 0;
  uint64_t watch = 0;
};

FolderHandles folderHandles() {
  static const FolderHandles handles = [] {
    const std::string root = makeFolder("handles");
    headless::reset();
    headless::pushOpenFolderPanelAnswer(root);
    headless::pushCommand(CommandOpenFolder);
    headless::pushCloseWindow(EditorWindow);
    runEditorOn(compileEditor(), false);
    FolderHandles found;
    found.tree = returnedHandle("ps_ui_tree_create()");
    found.watch = returnedHandle("ps_ui_folder_watch(");
    return found;
  }();
  REQUIRE(handles.tree != 0);
  REQUIRE(handles.watch != 0);
  return handles;
}

std::vector<std::string> rows(uint64_t tree) {
  return headless::treeRows(tree);
}
} // namespace

TEST_CASE("editor shows the folder it opens as a tree beside its tab and keeps it") {
  const std::string root = makeFolder("opens");
  const std::string name = std::filesystem::path(root).filename().string();
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const uint64_t tree = returnedHandle("ps_ui_tree_create()");
  REQUIRE(tree != 0);
  CHECK(headless::windowState(EditorWindow).sidebar == tree);
  CHECK(rows(tree) == std::vector<std::string>{name + "/", "  docs/", "  src/", "  readme.md"});
  // The folder is watched, kept for the next launch, and the newest of the recent files.
  CHECK(headless::watchedFolders() == std::vector<std::pair<uint64_t, std::string>>{
                                          {returnedHandle("ps_ui_folder_watch("), root}});
  CHECK(headless::prefList("session.folder") == std::vector<std::string>{root});
  REQUIRE_FALSE(headless::recentFiles().empty());
  CHECK(headless::recentFiles().front() == root);
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE("editor opens a file chosen in the tree as a tab with the tree beside it") {
  const FolderHandles handles = folderHandles();
  const std::string root = makeFolder("choose");
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeExpand(handles.tree, root + "/src", true);
  headless::pushTreeFile(handles.tree, root + "/src/main.prime");
  headless::pushTreeFile(handles.tree, root + "/readme.md");
  headless::pushTreeFile(handles.tree,
                         root + "/src/main.prime"); // already open: its tab is selected
  headless::pushQuit();                             // every tab closes
  runEditor();
  // The first tab was untouched, so the first file takes it; the second file opens a tab of its own, which has the tree
  // too.
  CHECK(headless::windowPath(EditorWindow) == root + "/src/main.prime");
  const uint64_t other = returnedHandle("ps_ui_window_create(\"Untitled\"");
  REQUIRE(other != 0);
  CHECK(other != EditorWindow);
  CHECK(headless::windowPath(other) == root + "/readme.md");
  CHECK(headless::windowState(other).sidebar == handles.tree);
  CHECK(countCalls("ps_ui_window_create(\"Untitled\"") == 2);
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE(
    "editor shows the new text of a file that changed on disk in a tab with no unsaved edits") {
  const FolderHandles handles = folderHandles();
  const std::string root = makeFolder("reload");
  const std::string file = root + "/readme.md";
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeFile(handles.tree, file);
  headless::pushDiskWrite(file, "written by someone else\n");
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, file);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "written by someone else\n");
  CHECK(countCalls("ps_ui_text_view_load_file(") == 2);
  CHECK(headless::windowState(EditorWindow).title == file);
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE("editor checks a file against the disk when the folder tree opens it again") {
  const FolderHandles handles = folderHandles();
  const std::string root = makeFolder("reopen");
  const std::string file = root + "/readme.md";
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeFile(handles.tree, file);
  headless::pushTypeText(0, "my edit");
  headless::pushDiskWrite(file, "written by someone else\n");
  headless::pushTreeFile(handles.tree, file);
  headless::pushAlertAnswer(1); // Reload
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "written by someone else\n");
  CHECK(countCalls("ps_ui_window_create(\"Untitled\"") == 1);
  CHECK(countCalls("ps_ui_alert(") == 1);
}

TEST_CASE("editor keeps the unsaved text of a tab whose file changed on disk and says so") {
  const FolderHandles handles = folderHandles();
  const std::string root = makeFolder("dirty");
  const std::string file = root + "/readme.md";
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeFile(handles.tree, file);
  headless::pushTypeText(0, "my edit");
  headless::pushDiskWrite(file, "written by someone else\n");
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, file);
  headless::pushAlertAnswer(1); // Don't Save when the tab closes
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "readme\nmy edit");
  CHECK(countCalls("ps_ui_text_view_load_file(") == 1);
  CHECK(headless::windowState(EditorWindow).title == file + " - changed on disk");
  CHECK(readFile(file) == "written by someone else\n"); // nothing was saved over it
}

TEST_CASE("editor does not reload a file it saved itself") {
  const FolderHandles handles = folderHandles();
  const std::string root = makeFolder("saved");
  const std::string file = root + "/readme.md";
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeFile(handles.tree, file);
  headless::pushTypeText(0, "my edit");
  headless::pushCommand(CommandSave);
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, file);
  headless::pushTypeText(0, " more"); // typing after the save; the report of the save comes then
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, file);
  headless::pushAlertAnswer(1);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(readFile(file) == "readme\nmy edit");
  CHECK(viewText(EditorView) == "readme\nmy edit more");
  CHECK(countCalls("ps_ui_text_view_load_file(") == 1);
  CHECK(headless::windowState(EditorWindow).title ==
        file); // not marked: the file is what the tab saved
}

TEST_CASE("editor's tree follows files created and deleted under the folder") {
  const FolderHandles handles = folderHandles();
  const std::string root = makeFolder("follows");
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeExpand(handles.tree, root + "/src", true);
  headless::pushDiskWrite(root + "/src/extra.prime", "extra\n");
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CREATED, root + "/src/extra.prime");
  headless::pushDiskRemove(root + "/readme.md");
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_DELETED, root + "/readme.md");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::string name = std::filesystem::path(root).filename().string();
  CHECK(rows(handles.tree) ==
        std::vector<std::string>{
            name + "/", "  docs/", "  src/", "    extra.prime", "    main.prime"});
  CHECK(countCalls("ps_ui_text_view_load_file(") == 0);
}

TEST_CASE("editor brings the folder back with the last session, after its first frame") {
  const std::string root = makeFolder("session");
  headless::reset();
  headless::setPrefList("session.folder", {root});
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const auto &log = headless::callLog();
  const auto at = [&](const std::string &prefix) {
    return std::find_if(log.begin(),
                        log.end(),
                        [&](const std::string &entry) { return entry.rfind(prefix, 0) == 0; }) -
           log.begin();
  };
  CHECK(at("ps_ui_wait_event() -> first_frame") < at("ps_ui_tree_create()"));
  const uint64_t tree = returnedHandle("ps_ui_tree_create()");
  REQUIRE(tree != 0);
  CHECK(headless::windowState(EditorWindow).sidebar == tree);
  CHECK(rows(tree).size() == 4);
  CHECK(headless::watchedFolders().size() == 1);
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE("editor leaves the folder of the last session closed when it is told not to restore") {
  const std::string root = makeFolder("norestore");
  headless::reset();
  headless::setPrefList("session.folder", {root});
  headless::setBoolPref("restoreSession", false);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_tree_create(") == 0);
  CHECK(headless::windowState(EditorWindow).sidebar == 0);
}

TEST_CASE("editor opens a folder from the recent files and not as a document") {
  const std::string root = makeFolder("recent");
  headless::reset();
  headless::pushRecentFile(root);
  headless::pushCommand(CommandRecent);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const uint64_t tree = returnedHandle("ps_ui_tree_create()");
  REQUIRE(tree != 0);
  CHECK(headless::windowState(EditorWindow).sidebar == tree);
  CHECK(countCalls("ps_ui_text_view_load_file(") == 0);
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE("editor refuses a path that is not a folder and ignores a cancelled panel") {
  const std::string root = makeFolder("refuse");
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root + "/readme.md"); // a file
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandOpenFolder); // cancelled: no answer left
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_alert(") == 1);
  CHECK(countCalls("ps_ui_tree_create(") == 0);
  CHECK(countCalls("ps_ui_folder_watch(") == 0);
  CHECK(headless::windowState(EditorWindow).sidebar == 0);
  CHECK(headless::prefList("session.folder").empty());
}

TEST_CASE("editor with no folder opened makes no tree, no watch and no sidebar") {
  headless::reset();
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  for (const std::string &call : headless::callLog()) {
    CHECK(call.find("_tree_") == std::string::npos);
    CHECK(call.find("sidebar") == std::string::npos);
    CHECK(call.find("folder_watch") == std::string::npos);
    CHECK(call.find("changed_on_disk") == std::string::npos);
    CHECK(call.find("path_is_folder") == std::string::npos);
    CHECK(call.find("path_is_file") == std::string::npos);
    CHECK(call.find("development_area") == std::string::npos);
    CHECK(call.find("ps_ui_process") == std::string::npos);
  }
}

TEST_CASE("editor reload takes the changed on disk mark off a tab and shows the disk text") {
  const FolderHandles handles = folderHandles();
  const std::string root = makeFolder("reload");
  const std::string file = root + "/readme.md";
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushTreeFile(handles.tree, file);
  headless::pushTypeText(0, "my edit");
  headless::pushDiskWrite(file, "written by someone else\n");
  headless::pushFolderChange(handles.watch, PS_UI_FOLDER_CHANGED, file);
  headless::pushCommand(CommandReload);
  headless::pushAlertAnswer(0); // Reload
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(viewText(EditorView) == "written by someone else\n");
  CHECK(headless::windowState(EditorWindow).title == file);
  CHECK_FALSE(headless::windowState(EditorWindow).edited);
  CHECK(countCalls("ps_ui_alert(") == 1);
}

namespace {
// Whether the editor window has the development area after the folder `root` was opened with File > Open Folder...
bool developmentAreaAfterOpening(const std::string &root) {
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(headless::windowState(EditorWindow).sidebar != 0);
  return headless::windowState(EditorWindow).developmentArea;
}
} // namespace

TEST_CASE("editor turns development mode on for a folder with a main.prime") {
  const std::string root = makeFolder("dev_main");
  std::ofstream(root + "/main.prime") << "main\n";
  CHECK(developmentAreaAfterOpening(root));
  CHECK(countCalls("ps_ui_window_set_development_area(1, true)") > 0);
}

TEST_CASE("editor turns development mode on for a folder with a make.prime or a .ps folder") {
  const std::string build = makeFolder("dev_make");
  std::ofstream(build + "/make.prime") << "make\n";
  CHECK(developmentAreaAfterOpening(build));
  const std::string marked = makeFolder("dev_marked");
  std::filesystem::create_directories(marked + "/.ps");
  CHECK(developmentAreaAfterOpening(marked));
}

TEST_CASE("editor shows only the file tree for a folder of plain text files") {
  // makeFolder has src/main.prime one folder down, and a folder named like the marker file is not the file.
  const std::string root = makeFolder("dev_plain");
  std::filesystem::create_directories(root + "/main.prime.d");
  CHECK_FALSE(developmentAreaAfterOpening(root));
  CHECK(countCalls("ps_ui_window_set_development_area(") == 0);
}

TEST_CASE("editor takes development mode away when a folder that is no project is opened next") {
  const std::string project = makeFolder("dev_project");
  std::ofstream(project + "/main.prime") << "main\n";
  const std::string plain = makeFolder("dev_after");
  headless::reset();
  headless::pushOpenFolderPanelAnswer(project);
  headless::pushCommand(CommandOpenFolder);
  headless::pushOpenFolderPanelAnswer(plain);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_window_set_development_area(1, true)") > 0);
  CHECK(countCalls("ps_ui_window_set_development_area(1, false)") > 0);
  CHECK_FALSE(headless::windowState(EditorWindow).developmentArea);
}

TEST_CASE("editor brings development mode back with the folder of the last session") {
  const std::string root = makeFolder("dev_session");
  std::ofstream(root + "/main.prime") << "main\n";
  headless::reset();
  headless::setPrefList("session.folder", {root});
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(headless::windowState(EditorWindow).developmentArea);
}
