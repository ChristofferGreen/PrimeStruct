#include "primec/embed/ScriptEngine.h"
#include "primec/testing/TestScratch.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "third_party/doctest.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace headless = primec::ui::headless;
using primec::embed::Script;
using primec::embed::ScriptEngine;

TEST_SUITE_BEGIN("primestruct.ui.stdlib");

namespace {
// The example compiles once per process: three cases run it, each after `headless::reset()`, and a compile of the native
// module costs about 4 s of CPU.
const Script &compileExample() {
  static const Script script = [] {
    ScriptEngine engine;
    primec::ui::bindNativeUi(engine);
    return engine.compileFile(std::string(PRIMESTRUCT_SOURCE_DIR) +
                              "/examples/native_ui/hello_window.prime");
  }();
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  return script;
}

Script compileSource(const std::string &source) {
  ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  Script script = engine.compileSource("/native_ui_stdlib_test.prime", source);
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  return script;
}
} // namespace

TEST_CASE("native ui example builds its window and menu before the loop") {
  const Script &script = compileExample();
  headless::reset();
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 0);
  const std::vector<std::string> expected{
      "ps_ui_init(\"Hello\") -> true",
      "ps_ui_window_create(\"Untitled\", 720, 480) -> 1",
      "ps_ui_text_view_create() -> 2",
      "ps_ui_window_set_content(1, 2) -> true",
      "ps_ui_text_view_set_text(2, \"Hello, native UI\") -> true",
      "ps_ui_menu_create(\"File\") -> 3",
      "ps_ui_menu_add_item(3, \"Save\", \"cmd+s\", 7) -> true",
      "ps_ui_menu_bar_add(3) -> true",
      "ps_ui_window_show(1) -> true",
      "ps_ui_wait_event() -> quit_requested",
  };
  CHECK(headless::callLog() == expected);
  const auto window = headless::windowState(1);
  CHECK(window.shown);
  CHECK(window.content == 2);
  CHECK(headless::menuBarItems() == std::vector<std::string>{"File>Save (cmd+s) #7"});
}

TEST_CASE("native ui example handles commands typing and close requests with pick") {
  const Script &script = compileExample();
  headless::reset();
  headless::pushCommand(7);
  headless::pushTypeText(0, " more");
  headless::pushCommand(3);
  headless::pushCloseWindow(1);
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 10);
  const auto window = headless::windowState(1);
  CHECK(window.edited);
  CHECK(window.closed);
  const auto &log = headless::callLog();
  CHECK(log.back() == "ps_ui_window_close(1) -> true");
}

TEST_CASE("native ui quit request ends the loop without closing the window") {
  const Script &script = compileExample();
  headless::reset();
  headless::pushCommand(5);
  headless::pushQuit();
  headless::pushCommand(100);
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 5);
  CHECK_FALSE(headless::windowState(1).closed);
}

TEST_CASE("native ui app wraps dialogs and text views") {
  const Script script = compileSource(R"(
import /std/text/*
import /std/ui/native/*

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("Dialogs")}
  [TextView] view{app.textView()}
  view.setText(app.openPanel("Open"))
  [Window] window{app.window("Untitled", 100i32, 100i32)}
  window.setTitle(app.savePanel("Save As", "a.txt"))
  window.setContent(view)
  return(app.alert("Discard changes?", stringFrom("Unsaved text"), "Save\nDiscard"))
}
)");
  headless::reset();
  headless::pushOpenPanelAnswer("/docs/a.txt");
  headless::pushSavePanelAnswer("/out/b.txt");
  headless::pushAlertAnswer(1);
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 1);
  CHECK(headless::windowState(2).title == "/out/b.txt");
  CHECK(headless::callLog().at(3) == "ps_ui_text_view_set_text(1, \"/docs/a.txt\") -> true");
}

TEST_CASE("native ui menus offer the standard edit items") {
  const Script script = compileSource(R"(
import /std/ui/native/*

[return<int>]
main() {
  [App] app{start_app("Menus")}
  [Menu] edit{app.menu("Edit")}
  edit.undo()
  edit.redo()
  edit.separator()
  edit.cut()
  edit.copy()
  edit.paste()
  edit.selectAll()
  edit.find()
  edit.addToBar()
  [Menu] file{app.menu("File")}
  file.quit()
  file.about()
  file.addToBar()
  return(0i32)
}
)");
  headless::reset();
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  const std::vector<std::string> expected{"Edit>standard 1", "Edit>standard 2", "Edit>-",        "Edit>standard 3",
                                          "Edit>standard 4", "Edit>standard 5", "Edit>standard 6", "Edit>standard 7",
                                          "File>standard 8", "File>standard 9"};
  CHECK(headless::menuBarItems() == expected);
}

TEST_CASE("native ui start reports a backend that cannot start") {
  const Script script = compileSource(R"(
import /std/ui/native/*

[return<int>]
main() {
  [App] first{start_app("One")}
  [App] second{start_app("Two")}
  if(second.started) {
    return(2i32)
  }
  if(first.started) {
    return(1i32)
  }
  return(0i32)
}
)");
  headless::reset();
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 1);
}

TEST_CASE("a settings window built from the stdlib controls reports what the user changes") {
  const std::string source = R"(
import /std/ui/native/*

[return<int>]
main() {
  [App] app{start_app("Settings")}
  [Window] window{app.window("Settings", 420i32, 300i32)}
  window.setSettingsStyle()
  [Tabs] tabs{app.tabs()}
  [Form] general{app.form()}
  general.heading("Startup")
  [CheckBox] restore{app.checkBox("Reopen the last session", true)}
  general.control(restore.widget())
  [Popup] size{app.popup()}
  size.addItem("12")
  size.addItem("14")
  general.row("Font size", size.widget())
  tabs.add("General", general.widget())
  window.setContentWidget(tabs.widget())
  window.show()
  [mut] changes{0i32}
  [mut] running{true}
  while(running) {
    pick(app.waitEvent()) {
      command(id) {
        changes = changes + 0i32
      }
      windowCloseRequested(w) {
        running = false
      }
      textChanged(w) {
        changes = changes + 0i32
      }
      controlChanged(widget) {
        changes = changes + 1i32
      }
      openFile(request) {
        changes = changes + 0i32
      }
      quitRequested {
        running = false
      }
    }
  }
  [i32] checkedValue{if(restore.isChecked(), then() { 10i32 }, else() { 0i32 })}
  return(changes * 100i32 + checkedValue + size.selected())
}
)";
  const Script script = compileSource(source);
  headless::reset();
  // Handles in creation order: the window 1, tabs 2, form 3, check box 4, pop-up 5.
  headless::pushToggleCheckBox(4);
  headless::pushSelectPopupItem(5, 1);
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 201); // two changes, the box unchecked, the second item chosen
  CHECK(headless::windowState(1).style == PS_UI_WINDOW_SETTINGS);
  const std::vector<std::string> outline{"tabs selected=0",
                                         "  page \"General\":",
                                         "    form",
                                         "      heading \"Startup\"",
                                         "      control: checkbox \"Reopen the last session\"",
                                         "      row \"Font size\": popup [12|14] selected=1"};
  CHECK(headless::controlOutline(2) == outline);
}

TEST_CASE("native ui handlers deliver watched folder changes as FolderChange values") {
  const Script script = compileSource(R"(
import /std/text/*
import /std/ui/native/*

[struct]
Seen() {
  [Window] window{Window{}}
  [i32 mut] count{0i32}
  [i32 mut] kinds{0i32}

  [mut effects(heap_alloc)]
  note([FolderChange] change) {
    this.count = this.count + 1i32
    if(change.kind == FolderChangeKind.created) {
      this.kinds = this.kinds + 1i32
    }
    if(change.kind == FolderChangeKind.changed) {
      this.kinds = this.kinds + 2i32
    }
    if(change.kind == FolderChangeKind.deleted) {
      this.kinds = this.kinds + 3i32
    }
    this.window.setTitle(change.path)
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("Folders")}
  [Window] window{app.window("Folders", 400i32, 300i32)}
  [String] chosen{app.chooseFolder("Open Folder")}
  [FolderWatch] watch{app.watchFolder(chosen)}
  [AppHandlers<Seen> mut] handlers{AppHandlers<Seen>{[state] Seen{[window] window}}}
  handlers.onFolderChange([]([Reference<Seen>] seen, [FolderChange] change) {
    seen.note(change)
  })
  app.run(handlers)
  [i32] started{if(watch.started(), then() { 1i32 }, else() { 0i32 })}
  [bool] stopped{watch.stop()}
  return(handlers.state.kinds * 1000i32 + handlers.state.count * 10i32 + started + if(stopped, then() { 100i32 }, else() { 0i32 }))
}
)");
  headless::reset();
  headless::pushOpenFolderPanelAnswer("/work/project");
  // The window is handle 1 and the watch handle 2.
  headless::pushFolderChange(2, PS_UI_FOLDER_CREATED, "/work/project/new.prime");
  headless::pushFolderChange(2, PS_UI_FOLDER_DELETED, "/work/project/old.prime");
  headless::pushFolderChange(2, PS_UI_FOLDER_CHANGED, "/work/project/main.prime");
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 6131);
  CHECK(headless::windowState(1).title == "/work/project/main.prime");
  CHECK(headless::watchedFolders().empty());
}

TEST_CASE("native ui folder watch is not started by the app unless the program asks") {
  const Script script = compileSource(R"(
import /std/ui/native/*

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("Folders")}
  [Window] window{app.window("Folders", 400i32, 300i32)}
  window.show()
  return(0i32)
}
)");
  headless::reset();
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  for (const std::string &call : headless::callLog()) {
    CHECK(call.find("folder") == std::string::npos);
  }
}

TEST_CASE(
    "native ui handlers deliver a file chosen in a folder tree and the tree follows the program") {
  const Script script = compileSource(R"(
import /std/text/*
import /std/ui/native/*

[struct]
Seen() {
  [Window] window{Window{}}
  [i32 mut] count{0i32}

  [mut effects(heap_alloc)]
  choose([String] path) {
    this.count = this.count + 1i32
    this.window.setTitle(path)
  }
}

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("Trees")}
  [Window] window{app.window("Trees", 400i32, 300i32)}
  [String] chosen{app.chooseFolder("Open Folder")}
  [FolderTree] tree{app.folderTree()}
  [bool] rooted{tree.setRoot(chosen)}
  [bool] shown{window.setSidebar(tree)}
  [bool] isFolder{app.isFolder(chosen)}
  [AppHandlers<Seen> mut] handlers{AppHandlers<Seen>{[state] Seen{[window] window}}}
  handlers.onTreeFile([]([Reference<Seen>] seen, [String] path) {
    seen.choose(path)
  })
  app.run(handlers)
  [bool] listed{tree.itemChanged(chosen)}
  [bool] opened{tree.setExpanded(chosen, true)}
  [bool] hidden{window.hideSidebar()}
  return(handlers.state.count * 100i32 + if(rooted, then() { 1i32 }, else() { 0i32 }) +
         if(shown, then() { 2i32 }, else() { 0i32 }) + if(isFolder, then() { 4i32 }, else() { 0i32 }) +
         if(hidden, then() { 8i32 }, else() { 0i32 }) + if(tree.started(), then() { 16i32 }, else() { 0i32 }))
}
)");
  namespace fs = std::filesystem;
  const fs::path root = primec::testing::testScratchDir("native_ui_stdlib_tree");
  fs::remove_all(root);
  fs::create_directories(root / "src");
  std::ofstream(root / "src" / "main.prime") << "main\n";
  headless::reset();
  headless::pushOpenFolderPanelAnswer(root.string());
  // The window is handle 1 and the tree handle 2.
  headless::pushTreeExpand(2, (root / "src").string(), true);
  headless::pushTreeFile(2, (root / "src" / "main.prime").string());
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 100 + 1 + 2 + 4 + 8 + 16);
  CHECK(headless::windowState(1).title == (root / "src" / "main.prime").string());
  CHECK(headless::windowState(1).sidebar == 0);
  CHECK(headless::treeRows(2).size() == 3); // the root, src and main.prime
}

TEST_CASE("native ui folder tree is not made unless the program asks") {
  const Script script = compileSource(R"(
import /std/ui/native/*

[return<int> effects(heap_alloc)]
main() {
  [App] app{start_app("Trees")}
  [Window] window{app.window("Trees", 400i32, 300i32)}
  window.show()
  return(0i32)
}
)");
  headless::reset();
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  for (const std::string &call : headless::callLog()) {
    CHECK(call.find("_tree_") == std::string::npos);
    CHECK(call.find("sidebar") == std::string::npos);
  }
}
