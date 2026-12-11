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

// The box view of the editor's development mode (examples/apps/text_editor/main.prime, docs/architecture/AiWorkflowPlan.md section 4): the
// outline of an opened project, described by /std/outline, drawn with native display components in the development area,
// entered by a click on a box, a leaf opening its source at its line, and redrawn when a new outline arrives. The headless
// backend starts no process: each start gets a scripted answer, here an outline. Every case runs the editor on the VM and
// again as the compiled programs (the mirror); no window is opened.
TEST_SUITE_BEGIN("primestruct.ui.editor_boxview");

namespace {
constexpr int32_t CommandNewTab = 1000000;
constexpr int32_t CommandOpenFolder = 1000073;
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

// A project: a main.prime and src/lib.prime with five short lines (line 3 is "l3"). Each case gets its own folder.
std::string makeProject(const std::string &name) {
  namespace fs = std::filesystem;
  const fs::path root = primec::testing::testScratchDir("native_ui_editor_boxview_" + name);
  fs::remove_all(root);
  fs::create_directories(root / "src");
  std::ofstream(root / "main.prime") << "main\n";
  std::ofstream(root / "src" / "lib.prime") << "l1\nl2\nl3\nl4\nl5\n";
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

// One definition of an outline (the output of `primec --emit=outline`, version 1).
struct Def {
  std::string path;
  std::string kind;
  std::string visibility; // "" for none
  std::string summary;
  std::string file;
  int line = 1;
  std::string signature; // "" for none, else the text of the JSON object
  std::string effects;   // the inferred effects as JSON array text
  std::string callees = "[]";
  std::string callers = "[]";
  std::string children = "[]";
  std::string hash = ""; // "" for none, else the whole-definition hash
  std::string unit = "primary";
  int instances = 0;
  int endLine = 0; // the closing line of the source span; 0 for none
};

std::string outlineJson(const std::vector<Def> &defs) {
  std::string out = "{\"outlineVersion\": 1, \"entry\": \"/app/serve\", \"definitions\": [\n";
  for (size_t i = 0; i < defs.size(); ++i) {
    const Def &d = defs[i];
    out += "{\"path\": \"" + d.path + "\", \"kind\": \"" + d.kind + "\", \"visibility\": " +
           (d.visibility.empty() ? std::string("null") : "\"" + d.visibility + "\"") +
           ", \"signature\": " + (d.signature.empty() ? std::string("null") : d.signature) +
           ", \"summary\": \"" + d.summary + "\", \"source\": {\"unit\": \"" + d.unit +
           "\", \"file\": \"" + d.file + "\", \"line\": " + std::to_string(d.line) +
           ", \"column\": 1, \"endLine\": " + std::to_string(d.endLine) +
           ", \"endColumn\": 1}, \"effects\": {\"declared\": null, \"inferred\": " + d.effects +
           "}, \"callees\": " + d.callees + ", \"callers\": " + d.callers +
           ", \"children\": " + d.children +
           ", \"descendants\": 0, \"instances\": " + std::to_string(d.instances) + ", \"hash\": " +
           (d.hash.empty() ? std::string("null")
                           : "{\"scheme\": \"canonical-ast-1\", \"signature\": \"s\", \"body\": "
                             "\"b\", \"whole\": \"" +
                                 d.hash + "\"}") +
           "}";
    out += i + 1 < defs.size() ? ",\n" : "\n";
  }
  return out + "]}\n";
}

// /app (a namespace) holds /app/open_port (in src/lib.prime line 3, touches the network, called by serve) and
// /app/serve (in main.prime line 7).
std::string appOutline(const std::string &openName) {
  const std::string open = "/app/" + openName;
  return outlineJson({{"/app",
                       "namespace",
                       "",
                       "",
                       "main.prime",
                       1,
                       "",
                       "[\"net_io\"]",
                       "[]",
                       "[]",
                       "[\"" + open + "\", \"/app/serve\"]"},
                      {open,
                       "function",
                       "public",
                       "Opens the port.",
                       "src/lib.prime",
                       3,
                       "{\"parameters\": [\"[i32] number\"], \"returns\": \"i32\"}",
                       "[\"net_io\"]",
                       "[]",
                       "[\"/app/serve\"]",
                       "[]"},
                      {"/app/serve",
                       "function",
                       "public",
                       "",
                       "main.prime",
                       7,
                       "{\"parameters\": [], \"returns\": \"i32\"}",
                       "[\"net_io\"]",
                       "[\"" + open + "\"]",
                       "[]",
                       "[]"}});
}

headless::ProcessAnswer succeeds(const std::string &outline) {
  headless::ProcessAnswer answer;
  answer.output = outline;
  return answer;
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

// Opens `root` (scripted answers first) and returns the display the editor made for its window after the scripted
// `clicks`, which name boxes of the display; the scenario shape is the same with or without them, so the display handle is
// the same in a first run that learns it.
uint64_t displayHandleOf(const std::string &root, const std::string &outline) {
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  return headless::windowDisplay(EditorWindow);
}
// The same program with the facts the review marks need: /app/open_port has the hash `openHash` and the summary
// `openSummary`, /app/serve the hash "h-serve" and no summary, /app/helper (in the standard library) a summary and a hash
// the review must leave alone.
std::string reviewOutline(const std::string &openHash, const std::string &openSummary) {
  return outlineJson({{"/app",
                       "namespace",
                       "",
                       "",
                       "main.prime",
                       1,
                       "",
                       "[]",
                       "[]",
                       "[]",
                       "[\"/app/open_port\", \"/app/serve\"]"},
                      {"/app/open_port",
                       "function",
                       "public",
                       openSummary,
                       "src/lib.prime",
                       3,
                       "{\"parameters\": [], \"returns\": \"i32\"}",
                       "[]",
                       "[]",
                       "[]",
                       "[]",
                       openHash},
                      {"/app/serve",
                       "function",
                       "public",
                       "",
                       "main.prime",
                       7,
                       "{\"parameters\": [], \"returns\": \"i32\"}",
                       "[]",
                       "[]",
                       "[]",
                       "[]",
                       "h-serve"},
                      {"/std/helper",
                       "function",
                       "public",
                       "Helps.",
                       "std/helper.prime",
                       1,
                       "{\"parameters\": [], \"returns\": \"i32\"}",
                       "[]",
                       "[]",
                       "[]",
                       "[]",
                       "h-helper",
                       "stdlib"}});
}

std::string metadataOf(const std::string &root) {
  std::ifstream file(root + "/.ps/metadata.json", std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

// Opens `root` with `outline` once more (the display is the one learned before), after the scripted `clicks`.
void openAgain(const std::string &root,
               const std::string &outline,
               uint64_t display,
               const std::vector<std::string> &clicks = {}) {
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  for (const std::string &click : clicks) {
    headless::pushDisplayClick(display, click);
  }
  headless::pushCloseWindow(EditorWindow);
  runEditor();
}
} // namespace

TEST_CASE("the box view draws the description of the outline with native components") {
  const std::string root = makeProject("draws");
  const uint64_t display = displayHandleOf(root, appOutline("open_port"));
  REQUIRE(display != 0);
  CHECK(headless::windowState(EditorWindow).developmentArea);
  const std::vector<std::string> nodes = headless::displayNodes(display);
  // The view box holds the report and the boxes of the definitions; each box with an id can be clicked.
  CHECK(nodes.front().find("box 0,28 480x") == 0);
  CHECK(nodes.front().find("background") != std::string::npos);
  CHECK(lineWith(nodes, "header") > 0);
  CHECK(lineWith(nodes, "label ") > 0);
  CHECK(lineWith(nodes, "label 16,44 56x16 title \"program\"") > 0);
  CHECK(lineWith(nodes, "id=/app") > 0);
  CHECK(lineWith(nodes, "namespace id=/app") > 0);
  CHECK(lineWith(nodes, "function id=/app/open_port") > 0);
  CHECK(lineWith(nodes, "function id=/app/serve") > 0);
  // Text and badges: the name, the kind, the visibility mark, the network badge of the namespace and of its definitions.
  CHECK(lineWith(nodes, "title \"open_port\"") > 0);
  CHECK(lineWith(nodes, "muted \"function\"") > 0);
  CHECK(lineWith(nodes, "text \"open_port([i32] number) -> i32\"") > 0);
  CHECK(lineWith(nodes, "badge ") > 0);
  CHECK(lineWith(nodes, "public \"public\"") > 0);
  CHECK(lineWith(nodes, "network \"touches the network\"") > 0);
  CHECK(headless::displaySize(display).first == 480);
  CHECK(headless::displaySize(display).second > 100);
  CHECK(countCalls("ps_ui_display_clear(") == 2); // the note while the run goes, then the outline
}

TEST_CASE("a click on a box that holds others enters it, and the row at the top goes back") {
  const std::string root = makeProject("enters");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "/app");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  std::vector<std::string> nodes = headless::displayNodes(display);
  // Entered: the row to go up first, then the report of /app on top of its definitions.
  CHECK(nodes.front().find("link id=..") != std::string::npos);
  CHECK(lineWith(nodes, "link \"< program\"") > 0);
  CHECK(lineWith(nodes, "title \"/app\"") > 0);
  CHECK(lineWith(nodes, "muted \"source main.prime:1\"") > 0);
  CHECK(lineWith(nodes, "function id=/app/open_port") > 0);
  CHECK(countCalls("ps_ui_display_clear(") == 3);
  // Back up: the whole program again, with no row at the top.
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "/app");
  headless::pushDisplayClick(display, "..");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  nodes = headless::displayNodes(display);
  CHECK(nodes.front().find("box 0,28 480x") == 0);
  CHECK(lineWith(nodes, "id=..") < 0);
  CHECK(lineWith(nodes, "title \"program\"") > 0);
  CHECK(countCalls("ps_ui_display_clear(") == 4);
  // A link row of the report names a definition: a click on a leaf there opens its source, as on the leaf's own box.
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "/app");
  headless::pushDisplayClick(display, "/app/open_port");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(headless::windowPath(EditorWindow) == root + "/src/lib.prime");
}

TEST_CASE("the view is described for the width of its area and again when the area is resized") {
  const std::string root = makeProject("resized");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  // The area starts 480 wide, and the description fills it.
  CHECK(headless::displayNodes(display).front().find("box 0,28 480x") == 0);
  CHECK(countCalls("ps_ui_display_clear(") == 2);
  // A scripted drag of the divider: the resizes before the editor's next turn make one description, for the last width.
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayResize(display, 700);
  headless::pushDisplayResize(display, 900);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(nodes.front().find("box 0,28 900x") == 0);
  CHECK(headless::displaySize(display).first == 900);
  CHECK(countCalls("ps_ui_display_clear(") == 3);
  CHECK(headless::pushedScenario().find("dresize:" + std::to_string(display) + ":700;dresize:") !=
        std::string::npos);
  // A narrow area is described for the narrowest width the boxes can use and scrolls sideways.
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayResize(display, 100);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  nodes = headless::displayNodes(display);
  CHECK(nodes.front().find("box 0,28 320x") == 0);
  CHECK(headless::displaySize(display).first == 320);
  CHECK(countCalls("ps_ui_display_clear(") == 3);
}

TEST_CASE("a click on a leaf opens its source file at its line") {
  const std::string root = makeProject("leaf");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "/app/open_port");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(headless::windowPath(EditorWindow) == root + "/src/lib.prime");
  CHECK(std::string(ps_ui_text_view_get_text(EditorView)) == "l1\nl2\nl3\nl4\nl5\n");
  // Line 3 is selected: "l3", bytes 6 to 8.
  CHECK(headless::selection(EditorView) == std::make_pair(6, 8));
  CHECK_FALSE(ps_ui_text_view_is_modified(EditorView));
  CHECK(countCalls("ps_ui_text_view_goto_line(2, 3)") == 1);
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE("a leaf whose file is not on disk opens nothing") {
  const std::string root = makeProject("missing");
  // /app/serve is in main.prime, which exists; point the outline at a file that does not.
  std::string outline = appOutline("open_port");
  const size_t at = outline.find("src/lib.prime");
  REQUIRE(at != std::string::npos);
  outline.replace(at, std::string("src/lib.prime").size(), "src/gone.prime");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "/app/open_port");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_text_view_goto_line(") == 0);
  CHECK(headless::windowPath(EditorWindow) != root + "/src/gone.prime");
  CHECK(countCalls("ps_ui_alert(") == 0);
}

TEST_CASE("a new outline replaces the view") {
  const std::string root = makeProject("replaces");
  // The handle of the folder watch depends only on what the editor creates before it.
  headless::reset();
  headless::pushProcessAnswer(succeeds(appOutline("open_port")));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const uint64_t watch = returnedHandle("ps_ui_folder_watch(");
  REQUIRE(watch != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(appOutline("open_port")));
  headless::pushProcessAnswer(succeeds(appOutline("listen")));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushFolderChange(watch, PS_UI_FOLDER_CHANGED, root + "/src/lib.prime");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes =
      headless::displayNodes(headless::windowDisplay(EditorWindow));
  CHECK(lineWith(nodes, "function id=/app/listen") > 0);
  CHECK(lineWith(nodes, "title \"listen\"") > 0);
  CHECK(lineWith(nodes, "open_port") < 0);
  CHECK(countCalls("ps_ui_display_clear(") == 4); // note, outline, running again, new outline
}

TEST_CASE("the lens choice redraws the view once with the chosen lens and a new outline keeps it") {
  const std::string root = makeProject("lens");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  // The effects lens is the one in use: the boxes are colored by kind, and the choice of lenses is at the top.
  std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "link id=lens-effects") > 0);
  CHECK(lineWith(nodes, "link id=lens-structure") > 0);
  CHECK(lineWith(nodes, "title \"effects\"") > 0);
  CHECK(lineWith(nodes, "link \"structure\"") > 0);
  CHECK(lineWith(nodes, "function id=/app/open_port") > 0);
  // A click on the structure lens draws once more, colored by state; the choice shows the lens in use.
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-structure");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  nodes = headless::displayNodes(display);
  CHECK(countCalls("ps_ui_display_clear(") == 3); // note, outline, lens
  CHECK(lineWith(nodes, "ok id=/app/open_port") > 0);
  CHECK(lineWith(nodes, "function id=/app/open_port") < 0);
  CHECK(lineWith(nodes, "title \"structure\"") > 0);
  CHECK(lineWith(nodes, "link \"effects\"") > 0);
  // And back to the effects lens.
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-structure");
  headless::pushDisplayClick(display, "lens-effects");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(lineWith(headless::displayNodes(display), "function id=/app/open_port") > 0);
}

TEST_CASE("the structure lens gives each box its tooltip and the effects lens gives none") {
  const std::string root = makeProject("tooltips");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  CHECK(countCalls("ps_ui_display_set_tooltip(") == 0);
  CHECK(lineWith(headless::displayNodes(display), "tooltip=") < 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-structure");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  // The box of a definition names the definition and why; the texts inside it have none.
  CHECK(lineWith(nodes, "ok id=/app/open_port tooltip=\"/app/open_port: ") > 0);
  CHECK(lineWith(nodes, "ok id=/app tooltip=\"/app: ") > 0);
  CHECK(lineWith(nodes, "title \"open_port\" tooltip=") < 0);
  CHECK(countCalls("ps_ui_display_set_tooltip(") > 0);
}

TEST_CASE("the purity lens is a choice of the lens row and colors the boxes by level") {
  const std::string root = makeProject("purity_lens");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  CHECK(lineWith(headless::displayNodes(display), "link id=lens-purity") > 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-purity");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  // The lens in use is the title of the row, and a definition is drawn by its level with the level as its tooltip.
  CHECK(lineWith(nodes, "title \"purity\"") > 0);
  CHECK(lineWith(nodes, "pure id=/app/open_port tooltip=\"pure\"") > 0);
  CHECK(lineWith(nodes, "ok id=/app/open_port") < 0);
}

TEST_CASE("a new outline is drawn in the lens that was chosen") {
  const std::string root = makeProject("lens_new_outline");
  headless::reset();
  headless::pushProcessAnswer(succeeds(appOutline("open_port")));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const uint64_t watch = returnedHandle("ps_ui_folder_watch(");
  const uint64_t display = headless::windowDisplay(EditorWindow);
  REQUIRE(watch != 0);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(appOutline("open_port")));
  headless::pushProcessAnswer(succeeds(appOutline("listen")));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-structure");
  headless::pushFolderChange(watch, PS_UI_FOLDER_CHANGED, root + "/src/lib.prime");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "ok id=/app/listen") > 0);
  CHECK(lineWith(nodes, "title \"structure\"") > 0);
  CHECK(lineWith(nodes, "open_port") < 0);
}

TEST_CASE(
    "a new or changed summary is stamped and saved, and an unchanged project writes nothing") {
  namespace fs = std::filesystem;
  const std::string root = makeProject("review_stamp");
  const uint64_t display = displayHandleOf(root, reviewOutline("h1", "Opens the port."));
  REQUIRE(display != 0);
  const std::string saved = metadataOf(root);
  // The summary of the project's definition is stamped with its hash; the standard library's is not recorded.
  CHECK(
      saved.find(
          "\"/app/open_port\": {\"summary\": {\"hash\": \"h1\", \"text\": \"Opens the port.\"}}") !=
      std::string::npos);
  CHECK(saved.find("/std/helper") == std::string::npos);
  CHECK(saved.find("/app/serve") == std::string::npos);
  CHECK(countCalls("ps_ui_write_text(") == 1);
  // The same outline again: the file is read and not written.
  openAgain(root, reviewOutline("h1", "Opens the port."), display);
  CHECK(metadataOf(root) == saved);
  CHECK(countCalls("ps_ui_read_text(") == 1);
  CHECK(countCalls("ps_ui_write_text(") == 0);
  // A project with no summary has no metadata file at all.
  const std::string bare = makeProject("review_none");
  displayHandleOf(bare, appOutline("open_port"));
  CHECK_FALSE(fs::exists(bare + "/.ps"));
  CHECK(countCalls("ps_ui_write_text(") == 0);
  CHECK(countCalls("ps_ui_read_text(") == 0);
}

TEST_CASE("a summary text that changes with the same hash is stamped again and is not stale") {
  const std::string root = makeProject("review_text");
  const uint64_t display = displayHandleOf(root, reviewOutline("h1", "Opens the port."));
  REQUIRE(display != 0);
  openAgain(root, reviewOutline("h1", "Opens the listening port."), display);
  CHECK(metadataOf(root).find("{\"hash\": \"h1\", \"text\": \"Opens the listening port.\"}") !=
        std::string::npos);
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "muted \"Opens the listening port.\"") > 0);
  CHECK(lineWith(nodes, "stale") < 0);
}

TEST_CASE("mark reviewed stores the hash and the date, an edit clears the mark and a respelling "
          "does not") {
  const std::string root = makeProject("review_mark");
  const uint64_t display = displayHandleOf(root, reviewOutline("h1", "Opens the port."));
  REQUIRE(display != 0);
  std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "link id=mark-reviewed/app/open_port") > 0);
  CHECK(lineWith(nodes, "id=mark-reviewed/app/helper") < 0);
  CHECK(lineWith(nodes, "id=mark-reviewed/app ") < 0);
  openAgain(root, reviewOutline("h1", "Opens the port."), display, {"mark-reviewed/app/open_port"});
  const std::string saved = metadataOf(root);
  CHECK(saved.find("\"reviewed\": {\"date\": \"2000-01-01\", \"hash\": \"h1\", \"scheme\": "
                   "\"canonical-ast-1\"}") != std::string::npos);
  nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "badge ") > 0);
  CHECK(lineWith(nodes, "reviewed \"reviewed\"") > 0);
  CHECK(lineWith(nodes, "id=mark-reviewed/app/open_port") < 0);
  // The same hash again (a respelling of the source): still reviewed, nothing written.
  openAgain(root, reviewOutline("h1", "Opens the port."), display);
  CHECK(metadataOf(root) == saved);
  CHECK(lineWith(headless::displayNodes(display), "reviewed \"reviewed\"") > 0);
  // Another hash (an edit of the body): the mark is not trusted, the view says so, and the action comes back.
  openAgain(root, reviewOutline("h2", "Opens the port."), display);
  nodes = headless::displayNodes(display);
  CHECK(metadataOf(root) == saved);
  CHECK(lineWith(nodes, "changed \"changed since review\"") > 0);
  CHECK(lineWith(nodes, "reviewed \"reviewed\"") < 0);
  CHECK(lineWith(nodes, "link id=mark-reviewed/app/open_port") > 0);
}

TEST_CASE("the entered box offers the mark and a reviewed one shows its date") {
  const std::string root = makeProject("review_header");
  const uint64_t display = displayHandleOf(root, reviewOutline("h1", "Opens the port."));
  REQUIRE(display != 0);
  openAgain(root,
            reviewOutline("h1", "Opens the port."),
            display,
            {"mark-reviewed/app/open_port", "/app"});
  std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "muted \"source main.prime:1\"") > 0);
  CHECK(lineWith(nodes, "id=mark-reviewed/app/serve") > 0);
  CHECK(lineWith(nodes, "id=mark-reviewed/app/open_port") < 0);
  // A leaf cannot be entered, but a namespace has no hash and offers no mark.
  CHECK(lineWith(nodes, "id=mark-reviewed/app\"") < 0);
}

TEST_CASE("stale and missing summaries are listed in path order, a stale one drawn apart") {
  const std::string root = makeProject("review_stale");
  const uint64_t display = displayHandleOf(root, reviewOutline("h1", "Opens the port."));
  REQUIRE(display != 0);
  // The body changed (another hash) while the summary text did not: the summary is stale.
  openAgain(root, reviewOutline("h2", "Opens the port."), display);
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "stale \"Opens the port.\"") > 0);
  const int staleHead = lineWith(nodes, "muted \"stale summaries\"");
  const int missingHead = lineWith(nodes, "muted \"missing summaries\"");
  REQUIRE(staleHead > 0);
  REQUIRE(missingHead > staleHead);
  // Under the headings: /app/open_port is stale; /app and /app/serve have no summary, in path order.
  CHECK(lineWith(nodes, "link id=/app/open_port") > staleHead);
  CHECK(lineWith(nodes, "link id=/app/open_port") < missingHead);
  const int missingApp = lineWith(nodes, "link \"/app\"");
  CHECK(lineWith(nodes, "no summary") > 0);
  CHECK(missingApp > missingHead);
  CHECK(lineWith(nodes, "link \"/app/serve\"") > missingApp);
  CHECK(lineWith(nodes, "link \"/std/helper\"") < 0);
  CHECK(lineWith(nodes, "mark-reviewed/std/helper") < 0);
  // The stamp of the old hash stays in the file: the text did not change.
  CHECK(metadataOf(root).find("{\"hash\": \"h1\", \"text\": \"Opens the port.\"}") !=
        std::string::npos);
}

TEST_CASE("a metadata file of another version is reported, never overwritten, and takes no mark") {
  namespace fs = std::filesystem;
  const std::string root = makeProject("review_newer");
  fs::create_directories(root + "/.ps");
  const std::string newer = "{\"definitions\": {}, \"formatVersion\": 2}\n";
  std::ofstream(root + "/.ps/metadata.json", std::ios::binary) << newer;
  const uint64_t display = displayHandleOf(root, reviewOutline("h1", "Opens the port."));
  REQUIRE(display != 0);
  openAgain(root, reviewOutline("h1", "Opens the port."), display, {"mark-reviewed/app/open_port"});
  CHECK(metadataOf(root) == newer);
  CHECK(lineWith(headless::displayNodes(display), "reviewed \"reviewed\"") < 0);
}

TEST_CASE("until an outline arrives the view says so, and a failing run says that") {
  const std::string root = makeProject("note");
  headless::reset();
  headless::ProcessAnswer failing;
  failing.errors = "main.prime:1: error";
  failing.status = 1;
  headless::pushProcessAnswer(failing);
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  std::vector<std::string> nodes = headless::displayNodes(headless::windowDisplay(EditorWindow));
  CHECK(lineWith(nodes, "muted \"The outline could not be built.\"") == 0);
  CHECK(nodes.size() == 1);
  // A project with only a make.prime has no source to compile.
  namespace fs = std::filesystem;
  const fs::path built = primec::testing::testScratchDir("native_ui_editor_boxview_make_only");
  fs::remove_all(built);
  fs::create_directories(built);
  std::ofstream(built / "make.prime") << "make\n";
  headless::reset();
  headless::pushOpenFolderPanelAnswer(built.string());
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  nodes = headless::displayNodes(headless::windowDisplay(EditorWindow));
  CHECK(lineWith(nodes, "There is no .prime file to build at the top of the project") >= 0);
}

TEST_CASE("a tab opened in development mode draws the view too") {
  const std::string root = makeProject("tabs");
  headless::reset();
  headless::pushProcessAnswer(succeeds(appOutline("open_port")));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandNewTab);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  int drawn = 0;
  for (const uint64_t window : headless::windowHandles()) {
    const uint64_t display = headless::windowDisplay(window);
    if (display != 0 && lineWith(headless::displayNodes(display), "function id=/app/serve") > 0) {
      ++drawn;
    }
  }
  CHECK(drawn == 2);
}

TEST_CASE("two windows share one description of the outline") {
  const std::string root = makeProject("shared");
  headless::reset();
  headless::pushProcessAnswer(succeeds(appOutline("open_port")));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandNewTab);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  int drawn = 0;
  for (const uint64_t window : headless::windowHandles()) {
    const uint64_t display = headless::windowDisplay(window);
    if (display != 0 && lineWith(headless::displayNodes(display), "function id=/app/serve") > 0) {
      ++drawn;
    }
  }
  // One outline is described once, though two windows draw it: three clears are the note and the two windows' pictures.
  CHECK(countCalls("ps_ui_note_step(\"describe box view\")") == 1);
  CHECK(countCalls("ps_ui_display_clear(") == 3);
  CHECK(drawn == 2);
}

TEST_CASE("a window opened after the outline arrived draws it from the description already made") {
  const std::string root = makeProject("late");
  headless::reset();
  headless::pushProcessAnswer(succeeds(appOutline("open_port")));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCommand(CommandNewTab);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  // The outline was delivered before the new tab was asked for: the first window drew it, the late one did not describe it.
  const auto &log = headless::callLog();
  size_t described = log.size();
  size_t secondWindow = log.size();
  int windows = 0;
  for (size_t i = 0; i < log.size(); ++i) {
    if (log[i].rfind("ps_ui_note_step(\"describe box view\")", 0) == 0 && described == log.size()) {
      described = i;
    }
    if (log[i].rfind("ps_ui_window_create(", 0) == 0 && ++windows == 2) {
      secondWindow = i;
    }
  }
  CHECK(described < secondWindow);
  CHECK(countCalls("ps_ui_note_step(\"describe box view\")") == 1);
  int drawn = 0;
  for (const uint64_t window : headless::windowHandles()) {
    const uint64_t display = headless::windowDisplay(window);
    if (display != 0 && lineWith(headless::displayNodes(display), "function id=/app/serve") > 0) {
      ++drawn;
    }
  }
  CHECK(drawn == 2);
}

namespace {
// A project that is a git repository as far as the editor can tell (a `.git` folder with a file in it).
std::string makeGitProject(const std::string &name) {
  const std::string root = makeProject(name);
  std::filesystem::create_directories(root + "/.git");
  std::ofstream(root + "/.git/HEAD") << "ref: refs/heads/main\n";
  return root;
}

// What `git archive` and `tar` would have made: the committed tree, which the scripted processes do not write.
void makeBaseTree(const std::string &root, const std::string &commit) {
  std::filesystem::create_directories(root + "/.ps/base/" + commit);
  std::ofstream(root + "/.ps/base/" + commit + "/main.prime") << "main\n";
}

headless::ProcessAnswer ends(int status = 0) {
  headless::ProcessAnswer answer;
  answer.status = status;
  return answer;
}

// Pushes the answers of one base run: the commit, the archive, the unpacking, the removal of the archive and the outline.
void pushBaseRun(const std::string &commit, const std::string &baseOutline) {
  headless::pushProcessAnswer(succeeds(commit + "\n"));
  headless::pushProcessAnswer(ends());
  headless::pushProcessAnswer(ends());
  headless::pushProcessAnswer(ends());
  headless::pushProcessAnswer(succeeds(baseOutline));
}

// Actions that do nothing but let the loop turn, so the processes started one after another end before the run does.
void pushIdleTurns(uint64_t display, int turns) {
  for (int i = 0; i < turns; ++i) {
    headless::pushDisplayClick(display, "nothing");
  }
}

std::string
startOf(const std::string &program, const std::string &arguments, const std::string &folder) {
  return "ps_ui_process_start(\"" + program + "\", \"" + arguments + "\", \"" + folder + "\"";
}
} // namespace

TEST_CASE("the change lens runs git, tar and the compiler once per commit and colors the boxes by "
          "class") {
  const std::string root = makeGitProject("change_lens");
  makeBaseTree(root, "abc123");
  const std::string current = appOutline("open_port");
  const std::string base = appOutline("listen");
  const uint64_t display = displayHandleOf(root, current);
  REQUIRE(display != 0);
  // Nothing of the base runs while the effects lens is in use.
  CHECK(countCalls("ps_ui_process_start(") == 1);
  headless::reset();
  headless::pushProcessAnswer(succeeds(current));
  pushBaseRun("abc123", base);
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-change");
  pushIdleTurns(display, 40);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "title \"change\"") > 0);
  CHECK(lineWith(nodes, "added id=/app/open_port tooltip=\"/app/open_port: added\"") > 0);
  CHECK(lineWith(nodes, "reinstantiated id=/app/serve") > 0); // its callee is another one now
  // The namespace lost /app/listen, the loudest class, and says which child.
  CHECK(lineWith(nodes, "removed id=/app tooltip=\"/app: removed (/app/listen)\"") > 0);
  // The processes: the outline, then the commit, the archive of it, its unpacking, the removal of the archive and the outline of
  // the unpacked tree, each in the project (or the unpacked tree for the last).
  CHECK(countCalls("ps_ui_process_start(") == 6);
  CHECK(countCalls(startOf("/usr/bin/git", "rev-parse\\nHEAD", root)) == 1);
  CHECK(countCalls(startOf("/usr/bin/git",
                           "archive\\n--format=tar\\n--prefix=abc123/\\n--output=" + root +
                               "/.ps/base/abc123.tar\\nHEAD",
                           root)) == 1);
  CHECK(countCalls(startOf("/usr/bin/tar",
                           "-xf\\n" + root + "/.ps/base/abc123.tar\\n-C\\n" + root + "/.ps/base",
                           root)) == 1);
  CHECK(countCalls(startOf("/bin/rm", "-f\\n" + root + "/.ps/base/abc123.tar", root)) == 1);
  CHECK(countCalls(startOf("primec",
                           "--emit=outline\\n--import-path\\n" + root + "/.ps/base/abc123\\n" +
                               root + "/.ps/base/abc123/main.prime",
                           root + "/.ps/base/abc123")) == 1);
  // The outline of the commit is kept by commit hash.
  std::ifstream kept(root + "/.ps/base/abc123.outline.json", std::ios::binary);
  CHECK(kept.good());
}

TEST_CASE("a new outline reads the commit again, and the same commit builds nothing more") {
  const std::string root = makeGitProject("change_commit");
  makeBaseTree(root, "abc123");
  const std::string current = appOutline("open_port");
  headless::reset();
  headless::pushProcessAnswer(succeeds(current));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const uint64_t watch = returnedHandle("ps_ui_folder_watch(");
  const uint64_t display = headless::windowDisplay(EditorWindow);
  REQUIRE(watch != 0);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(current));
  pushBaseRun("abc123", appOutline("listen"));
  headless::pushProcessAnswer(succeeds(appOutline("open_port")));
  headless::pushProcessAnswer(succeeds("abc123\n"));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-change");
  pushIdleTurns(display, 40);
  headless::pushFolderChange(watch, PS_UI_FOLDER_CHANGED, root + "/src/lib.prime");
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  // The outline of the base is made once; the second outline cost one more run of git to name the commit.
  CHECK(countCalls("ps_ui_process_start(\"/usr/bin/git\", \"archive") == 1);
  CHECK(countCalls("ps_ui_process_start(\"/usr/bin/git\", \"rev-parse") == 2);
  CHECK(countCalls("ps_ui_process_start(\"primec\"") == 3);
  CHECK(lineWith(headless::displayNodes(display), "added id=/app/open_port") > 0);
}

TEST_CASE("the change lens of a project outside git says no base and starts no process") {
  const std::string root = makeProject("change_no_git");
  const std::string current = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, current);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(current));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-change");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "no base: not a git repository") > 0);
  CHECK(lineWith(nodes, "title \"change\"") > 0);
  CHECK(countCalls("ps_ui_process_start(") == 1);
  // The other lenses are still there.
  headless::reset();
  headless::pushProcessAnswer(succeeds(current));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-change");
  headless::pushDisplayClick(display, "lens-structure");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "ok id=/app/open_port") > 0);
  CHECK(lineWith(nodes, "no base") < 0);
}

TEST_CASE("a base run that fails shows no base and keeps the other lenses") {
  const std::string root = makeGitProject("change_failing");
  const std::string current = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, current);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(current));
  headless::pushProcessAnswer(ends(128));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-change");
  pushIdleTurns(display, 12);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "no base: a step of reading the last commit failed") > 0);
  CHECK(lineWith(nodes, "title \"change\"") > 0);
  CHECK(countCalls("ps_ui_process_start(") == 2);
  headless::reset();
  headless::pushProcessAnswer(succeeds(current));
  headless::pushProcessAnswer(ends(128));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-change");
  pushIdleTurns(display, 12);
  headless::pushDisplayClick(display, "lens-purity");
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "pure id=/app/open_port") > 0);
}

namespace {
std::string
loweredStart(const std::string &root, const std::string &path, const std::string &instance = "") {
  return startOf("primec",
                 "--emit=vm\\n--dump-stage\\nir-lowered\\n--dump-definition\\n" + path +
                     (instance.empty() ? "" : "\\n--dump-instance\\n" + instance) +
                     "\\n--import-path\\n" + root + "\\n" + root + "/main.prime",
                 root);
}

headless::ProcessAnswer lowered(const std::string &text) {
  return succeeds(text);
}

headless::ProcessAnswer loweredFails() {
  headless::ProcessAnswer answer;
  answer.status = 2;
  answer.errors = "Dump definition error: no lowered function\n";
  return answer;
}
} // namespace

TEST_CASE("the lowered pane asks for the chosen definition, a choice of another replaces it and a "
          "failing run keeps the text") {
  const std::string root = makeProject("lowered");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(
      lowered("function 1 /app/open_port parameters=1\n  0000  PushI32 1\n"));
  headless::pushProcessAnswer(lowered("function 2 /app/serve parameters=0\n  0000  PushI32 7\n"));
  headless::pushProcessAnswer(loweredFails());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "/app");
  // Nothing is chosen yet: the pane says so and no process runs.
  headless::pushDisplayClick(display, "lowered-toggle");
  headless::pushDisplayClick(display, "lowered-toggle");
  headless::pushDisplayClick(display, "/app/open_port");
  headless::pushDisplayClick(display, "lowered-toggle");
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(countCalls("ps_ui_process_start(") == 2);
  CHECK(countCalls(loweredStart(root, "/app/open_port")) == 1);
  CHECK(lineWith(nodes, "title \"/app/open_port\"") > 0);
  CHECK(lineWith(nodes, "muted \"function 1 /app/open_port parameters=1\"") > 0);
  CHECK(lineWith(nodes, "0000  PushI32 1\"") > 0);
  CHECK(lineWith(nodes, "title \"lowered\"") > 0);
  // Another definition replaces the text.
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(
      lowered("function 1 /app/open_port parameters=1\n  0000  PushI32 1\n"));
  headless::pushProcessAnswer(lowered("function 2 /app/serve parameters=0\n  0000  PushI32 7\n"));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "/app");
  headless::pushDisplayClick(display, "/app/open_port");
  headless::pushDisplayClick(display, "lowered-toggle");
  pushIdleTurns(display, 6);
  headless::pushDisplayClick(display, "lowered-toggle");
  headless::pushDisplayClick(display, "/app/serve");
  headless::pushDisplayClick(display, "lowered-toggle");
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  nodes = headless::displayNodes(display);
  CHECK(countCalls(loweredStart(root, "/app/serve")) == 1);
  CHECK(lineWith(nodes, "title \"/app/serve\"") > 0);
  CHECK(lineWith(nodes, "muted \"function 2 /app/serve parameters=0\"") > 0);
  CHECK(lineWith(nodes, "/app/open_port parameters=1") < 0);
  // A run that fails keeps the text of the last one and says so.
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(lowered("function 2 /app/serve parameters=0\n  0000  PushI32 7\n"));
  headless::pushProcessAnswer(loweredFails());
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "/app");
  headless::pushDisplayClick(display, "/app/serve");
  headless::pushDisplayClick(display, "lowered-toggle");
  pushIdleTurns(display, 6);
  headless::pushDisplayClick(display, "lowered-toggle");
  headless::pushDisplayClick(display, "/app/open_port");
  headless::pushDisplayClick(display, "lowered-toggle");
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "title \"/app/open_port\"") > 0);
  CHECK(lineWith(nodes, "muted \"function 2 /app/serve parameters=0\"") > 0);
  CHECK(lineWith(nodes, "The last run failed") > 0);
}

TEST_CASE("the lowered pane of a template lists its instances and asks for the one chosen") {
  const std::string root = makeProject("lowered_instances");
  Def larger{"/app/larger",
             "function",
             "public",
             "",
             "main.prime",
             3,
             "{\"parameters\": [\"[i32] a\"], \"returns\": \"i32\"}",
             "[]"};
  larger.instances = 2;
  const std::string outline = outlineJson({larger});
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(lowered("function 1 /app/larger__ta parameters=1\n"));
  headless::pushProcessAnswer(lowered("function 1 /app/larger__tb parameters=1\n"));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "/app/larger");
  headless::pushDisplayClick(display, "lowered-toggle");
  pushIdleTurns(display, 6);
  headless::pushDisplayClick(display, "instance-1");
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(countCalls(loweredStart(root, "/app/larger")) == 1);
  CHECK(countCalls(loweredStart(root, "/app/larger", "1")) == 1);
  CHECK(lineWith(nodes, "link id=instance-0") > 0);
  CHECK(lineWith(nodes, "title \"instance 1\"") > 0);
  CHECK(lineWith(nodes, "muted \"function 1 /app/larger__tb parameters=1\"") > 0);
}

TEST_CASE("a launch with no folder and a folder that is no project make no display call") {
  headless::reset();
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  for (const std::string &call : headless::callLog()) {
    CHECK(call.find("ps_ui_display") == std::string::npos);
    CHECK(call.find("goto_line") == std::string::npos);
    CHECK(call.find("display_click") == std::string::npos);
  }
  namespace fs = std::filesystem;
  const fs::path plain = primec::testing::testScratchDir("native_ui_editor_boxview_plain");
  fs::remove_all(plain);
  fs::create_directories(plain / "src");
  std::ofstream(plain / "readme.md") << "readme\n";
  headless::reset();
  headless::pushOpenFolderPanelAnswer(plain.string());
  headless::pushCommand(CommandOpenFolder);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_tree_create(") == 1);
  CHECK(countCalls("ps_ui_display") == 0);
  // Without a project there is no pane and so no process for it.
  CHECK(countCalls("ps_ui_process_start(") == 0);
}

namespace {
// An outline made with the raise lint: /app/f (src/lib.prime line 1) holds one raisable construct, the literal `0i32` at
// columns 3 to 7 of its first line, and /app, which holds it, sums it.
std::string levelOutlineJson(const std::string &original) {
  const std::string common = "\"visibility\": \"public\", \"signature\": {\"parameters\": [], "
                             "\"returns\": \"i32\"}, \"summary\": \"\", ";
  const std::string tail =
      "\"effects\": {\"declared\": null, \"inferred\": []}, \"callees\": [], \"callers\": [], ";
  return "{\"outlineVersion\": 1, \"entry\": \"/app/f\", \"definitions\": [\n"
         "{\"path\": \"/app\", \"kind\": \"namespace\", \"visibility\": null, \"signature\": null, "
         "\"summary\": \"\", "
         "\"source\": null, " +
         tail +
         "\"children\": [\"/app/f\"], \"descendants\": 1, \"instances\": 0, "
         "\"hash\": null, \"raisable\": 1, \"lowLevel\": 0},\n"
         "{\"path\": \"/app/f\", \"kind\": \"function\", " +
         common +
         "\"source\": {\"unit\": \"primary\", \"file\": \"src/lib.prime\", \"line\": 1, "
         "\"column\": 1, "
         "\"endLine\": 1, \"endColumn\": 9}, " +
         tail +
         "\"children\": [], \"descendants\": 0, \"instances\": 0, "
         "\"hash\": null, \"raisable\": 1, \"lowLevel\": 0}\n"
         "], \"lint\": {\"rule\": \"raise\", \"findings\": [\n"
         "{\"code\": \"PSL0001\", \"rule\": \"literal-suffix\", \"definition\": \"/app/f\", "
         "\"file\": \"src/lib.prime\", "
         "\"line\": 1, \"column\": 3, \"endLine\": 1, \"endColumn\": 7, \"original\": \"" +
         original + "\", \"replacement\": \"0\"}]}}\n";
}

std::string libText(const std::string &root) {
  std::ifstream file(root + "/src/lib.prime", std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

} // namespace

TEST_CASE("Fix all applies the lint's replacement through one edit of the tab, saves it and builds "
          "again") {
  const std::string root = makeProject("fix_all");
  std::ofstream(root + "/src/lib.prime") << "a 0i32 b\n";
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(succeeds(levelOutlineJson("0i32")));
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(succeeds(levelOutlineJson("0")));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-level");
  pushIdleTurns(display, 6);
  headless::pushDisplayClick(display, "fix-all");
  pushIdleTurns(display, 10);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "title \"level\"") > 0);
  // One edit of the range of the finding, and the file is what the lint's replacement makes of it.
  CHECK(countCalls("ps_ui_text_view_replace_range(") == 1);
  CHECK(libText(root) == "a 0 b\n");
  // The outline and the lint run again: the project's outline, then the lint run, twice.
  CHECK(countCalls("ps_ui_process_start(\"primec\"") == 4);
  CHECK(countCalls(
            "ps_ui_process_start(\"primec\", \"--emit=outline\\n--lint=raise\\n--import-path\\n") ==
        2);
}

TEST_CASE("Fix all changes nothing when the file is not what the lint read") {
  const std::string root = makeProject("fix_all_stale");
  std::ofstream(root + "/src/lib.prime") << "a 9i32 b\n";
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(succeeds(levelOutlineJson("0i32")));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-level");
  pushIdleTurns(display, 6);
  headless::pushDisplayClick(display, "fix-all");
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_text_view_replace_range(") == 0);
  CHECK(libText(root) == "a 9i32 b\n");
  CHECK(countCalls("ps_ui_process_start(\"primec\"") == 2);
}

TEST_CASE("Fix all refuses a tab with unsaved edits") {
  const std::string root = makeProject("fix_all_unsaved");
  std::ofstream(root + "/src/lib.prime") << "a 0i32 b\n";
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(succeeds(levelOutlineJson("0i32")));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  // The leaf opens src/lib.prime in the tab; the user types into it, then asks for the fix.
  headless::pushDisplayClick(display, "/app/open_port");
  headless::pushTypeText(EditorView, "x");
  headless::pushDisplayClick(display, "lens-level");
  pushIdleTurns(display, 6);
  headless::pushDisplayClick(display, "fix-all");
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls("ps_ui_text_view_replace_range(") == 0);
  // (closing the window saved the typed text; the lint's replacement was not applied to it)
  CHECK(libText(root) == "a 0i32 b\nx");
  CHECK(countCalls("ps_ui_process_start(\"primec\"") == 2);
}

namespace {
// Two functions of src/lib.prime: /open_port on lines 3 and 4, /serve on line 5.
std::string cursorOutline() {
  return outlineJson({{"/open_port",
                       "function",
                       "public",
                       "",
                       "src/lib.prime",
                       3,
                       "{\"parameters\": [], \"returns\": \"i32\"}",
                       "[]",
                       "[]",
                       "[]",
                       "[]",
                       "",
                       "primary",
                       0,
                       4},
                      {"/serve",
                       "function",
                       "public",
                       "",
                       "src/lib.prime",
                       5,
                       "{\"parameters\": [], \"returns\": \"i32\"}",
                       "[]",
                       "[]",
                       "[]",
                       "[]",
                       "",
                       "primary",
                       0,
                       5}});
}
} // namespace

TEST_CASE("the lowered pane follows the text cursor into another definition and not within one") {
  const std::string root = makeProject("cursor_follow");
  const std::string outline = cursorOutline();
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(lowered("function 1 /open_port parameters=0\n  0000  PushI32 1\n"));
  headless::pushProcessAnswer(lowered("function 2 /serve parameters=0\n  0000  PushI32 7\n"));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  pushIdleTurns(display, 12);
  // A click on the leaf opens src/lib.prime at line 3 and chooses /open_port; the pane then shows it (the pane replaces the
  // boxes, so the leaf is clicked first).
  headless::pushDisplayClick(display, "/open_port");
  pushIdleTurns(display, 6);
  headless::pushDisplayClick(display, "lowered-toggle");
  pushIdleTurns(display, 6);
  // Line 4 is still /open_port: nothing starts.
  headless::pushSelectText(EditorView, 9, 9);
  pushIdleTurns(display, 6);
  // Line 5 is /serve.
  headless::pushSelectText(EditorView, 12, 12);
  pushIdleTurns(display, 6);
  // Line 1 is in no definition: the pane keeps /serve and starts nothing.
  headless::pushSelectText(EditorView, 0, 0);
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  CHECK(countCalls(loweredStart(root, "/open_port")) == 1);
  CHECK(countCalls(loweredStart(root, "/serve")) == 1);
  CHECK(countCalls("ps_ui_process_start(") == 3);
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "title \"/serve\"") > 0);
  CHECK(lineWith(nodes, "muted \"function 2 /serve parameters=0\"") > 0);
}

TEST_CASE("the lowered pane does not follow the cursor while it is off") {
  const std::string root = makeProject("cursor_off");
  const std::string outline = cursorOutline();
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  pushIdleTurns(display, 12);
  headless::pushDisplayClick(display, "/open_port");
  headless::pushSelectText(EditorView, 12, 12);
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  // Only the outline ran, and the cursor was not even read.
  CHECK(countCalls("ps_ui_process_start(") == 1);
  CHECK(countCalls("ps_ui_text_view_cursor_line(") == 0);
}

namespace {
constexpr int32_t CommandRunTests = 1000080;

// The coverage document of `primec --test --emit-coverage` for /app/f: `reached` of `total` instructions, reached by /t1.
std::string coverageDocument(int reached) {
  return "{\"coverageVersion\": 1, \"tests\": [\"/t1\"], \"definitions\": [{\"path\": \"/app/f\", "
         "\"reached\": " +
         std::to_string(reached) + ", \"total\": 4, \"hits\": 9, \"tests\": [\"/t1\"]}]}\n";
}

// An outline of /app/f (src/lib.prime line 1) made with `--coverage`: `reached` of 4 instructions, reached by /t1; /app has
// the sum.
std::string coverageOutlineJson(int reached, bool withTrust = false) {
  const std::string coverage =
      "{\"reached\": " + std::to_string(reached) + ", \"total\": 4, \"tests\": [\"/t1\"]}";
  const std::string tail =
      "\"effects\": {\"declared\": null, \"inferred\": []}, \"callees\": [], \"callers\": [], ";
  return "{\"outlineVersion\": 1, \"entry\": \"/app/f\", \"definitions\": [\n"
         "{\"path\": \"/app\", \"kind\": \"namespace\", \"visibility\": null, \"signature\": null, "
         "\"summary\": \"\", \"source\": null, " +
         tail +
         "\"children\": [\"/app/f\"], \"descendants\": 1, \"instances\": 0, \"hash\": null, "
         "\"coverage\": " +
         coverage + (withTrust ? ", \"trust\": \"tested\", \"trustCause\": \"/app/f\"" : "") +
         "},\n"
         "{\"path\": \"/app/f\", \"kind\": \"function\", \"visibility\": \"public\", "
         "\"signature\": {\"parameters\": [], "
         "\"returns\": \"i32\"}, \"summary\": \"\", \"source\": {\"unit\": \"primary\", \"file\": "
         "\"src/lib.prime\", "
         "\"line\": 1, \"column\": 1, \"endLine\": 1, \"endColumn\": 9}, " +
         tail +
         "\"children\": [], \"descendants\": 0, \"instances\": 0, \"hash\": null, \"coverage\": " +
         coverage + (withTrust ? ", \"trust\": \"tested\", \"trustCause\": null" : "") +
         "}\n"
         "]}\n";
}

std::string coverageFileText(const std::string &root) {
  std::ifstream file(root + "/.ps/coverage.json", std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

headless::ProcessAnswer failsWith(const std::string &output) {
  headless::ProcessAnswer answer;
  answer.output = output;
  answer.status = 1;
  return answer;
}
} // namespace

TEST_CASE("Run Tests runs the tests once, writes the coverage and the coverage lens colors by it") {
  const std::string root = makeProject("coverage_lens");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(succeeds(coverageDocument(2)));
  headless::pushProcessAnswer(succeeds(coverageOutlineJson(2)));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  // Before any test run the lens says there is no coverage, and nothing ran for it.
  headless::pushDisplayClick(display, "lens-coverage");
  pushIdleTurns(display, 4);
  headless::pushCommand(CommandRunTests);
  pushIdleTurns(display, 12);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "title \"coverage\"") > 0);
  CHECK(lineWith(nodes,
                 "partial id=/app/f tooltip=\"/app/f: 2 of 4 instructions reached by /t1\"") > 0);
  CHECK(lineWith(nodes, "partial id=/app tooltip=\"/app: 2 of 4 instructions reached by /t1\"") >
        0);
  // The outline, one test run and one outline with the coverage; the document is the file the third run read.
  CHECK(countCalls("ps_ui_process_start(\"primec\"") == 3);
  CHECK(countCalls(
            "ps_ui_process_start(\"primec\", \"--test\\n--emit-coverage\\n--import-path\\n") == 1);
  CHECK(countCalls("ps_ui_process_start(\"primec\", \"--emit=outline\\n--coverage\\n") == 1);
  CHECK(coverageFileText(root) == coverageDocument(2));
}

TEST_CASE(
    "the trust lens runs the tests on Run Tests only and colors by the trust of the outline") {
  const std::string root = makeProject("trust_lens");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(succeeds(coverageDocument(2)));
  headless::pushProcessAnswer(succeeds(coverageOutlineJson(2, true)));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  // Before any test run the lens says there is no coverage, and nothing ran for it.
  headless::pushDisplayClick(display, "lens-trust");
  pushIdleTurns(display, 4);
  headless::pushCommand(CommandRunTests);
  pushIdleTurns(display, 12);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "title \"trust\"") > 0);
  CHECK(lineWith(nodes, "tested id=/app/f tooltip=\"/app/f: tested\"") > 0);
  CHECK(lineWith(nodes, "tested id=/app tooltip=\"/app: tested, lowered by /app/f\"") > 0);
  CHECK(countCalls("ps_ui_process_start(\"primec\"") == 3);
  CHECK(countCalls("ps_ui_process_start(\"primec\", \"--emit=outline\\n--coverage\\n") == 1);
}

TEST_CASE("the trust lens before any test run says there is no coverage and starts no test run") {
  const std::string root = makeProject("trust_idle");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-trust");
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "no coverage") > 0);
  CHECK(lineWith(nodes, "tooltip=\"/app/f: tested\"") < 0);
  CHECK(countCalls("ps_ui_process_start(") == 1);
}

namespace {
// `base` (one node per line) with the members `--coverage` adds: every function allocates and has trust `none`, the
// namespace the same through /app/open_port.
std::string withQueueMembers(const std::string &base) {
  std::string out;
  size_t from = 0;
  while (from < base.size()) {
    size_t end = base.find('\n', from);
    end = end == std::string::npos ? base.size() : end;
    std::string line = base.substr(from, end - from);
    const size_t at = line.find("\"descendants\"");
    if (at != std::string::npos) {
      const bool space = line.find("\"kind\": \"namespace\"") != std::string::npos;
      line.insert(at,
                  std::string("\"purity\": \"allocates\", \"trust\": \"none\", \"trustCause\": ") +
                      (space ? "\"/app/open_port\"" : "null") + ", ");
    }
    out += line + "\n";
    from = end + 1;
  }
  return out;
}
} // namespace

TEST_CASE("the review queue lists impure, unreviewed functions and Mark reviewed removes one") {
  const std::string root = makeProject("review_queue");
  const std::string base = reviewOutline("h1", "Opens the port.");
  const uint64_t display = displayHandleOf(root, base);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(base));
  headless::pushProcessAnswer(succeeds(coverageDocument(2)));
  headless::pushProcessAnswer(succeeds(withQueueMembers(base)));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-queue");
  headless::pushCommand(CommandRunTests);
  pushIdleTurns(display, 12);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  std::vector<std::string> nodes = headless::displayNodes(display);
  // The two functions of the project are listed with their reasons; the standard library's helper and the namespace are not.
  CHECK(lineWith(nodes, "title \"queue\"") > 0);
  CHECK(lineWith(nodes, "text \"review queue 2\"") > 0);
  CHECK(lineWith(nodes, "link id=/app/open_port") > 0);
  CHECK(lineWith(nodes, "link id=/app/serve") > 0);
  CHECK(lineWith(nodes, "link id=/std/helper") < 0);
  CHECK(lineWith(nodes, "muted \"impure: allocates, trust none, unreviewed\"") > 0);
  CHECK(lineWith(nodes, "link id=mark-reviewed/app/open_port") > 0);
  // Marking one reviewed removes it from the queue on the next description.
  headless::reset();
  headless::pushProcessAnswer(succeeds(base));
  headless::pushProcessAnswer(succeeds(coverageDocument(2)));
  headless::pushProcessAnswer(succeeds(withQueueMembers(base)));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-queue");
  headless::pushCommand(CommandRunTests);
  pushIdleTurns(display, 12);
  headless::pushDisplayClick(display, "mark-reviewed/app/open_port");
  pushIdleTurns(display, 4);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "text \"review queue 1\"") > 0);
  CHECK(lineWith(nodes, "link id=/app/open_port") < 0);
  CHECK(lineWith(nodes, "link id=/app/serve") > 0);
}

TEST_CASE("the review queue before any test run says there is no coverage") {
  const std::string root = makeProject("review_queue_idle");
  const std::string base = reviewOutline("h1", "Opens the port.");
  const uint64_t display = displayHandleOf(root, base);
  REQUIRE(display != 0);
  openAgain(root, base, display, {"lens-queue"});
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "no coverage") > 0);
  CHECK(lineWith(nodes, "review queue") < 0);
}

TEST_CASE("opening a project and choosing the coverage lens start no test run") {
  const std::string root = makeProject("coverage_idle");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-coverage");
  pushIdleTurns(display, 6);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes, "no coverage") > 0);
  CHECK(countCalls("ps_ui_process_start(") == 1);
  CHECK(coverageFileText(root).empty());
}

TEST_CASE("a failing test run keeps the coverage of the last good run and says so") {
  const std::string root = makeProject("coverage_failing");
  const std::string outline = appOutline("open_port");
  const uint64_t display = displayHandleOf(root, outline);
  REQUIRE(display != 0);
  headless::reset();
  headless::pushProcessAnswer(succeeds(outline));
  headless::pushProcessAnswer(succeeds(coverageDocument(2)));
  headless::pushProcessAnswer(succeeds(coverageOutlineJson(2)));
  headless::pushProcessAnswer(failsWith(coverageDocument(4)));
  headless::pushOpenFolderPanelAnswer(root);
  headless::pushCommand(CommandOpenFolder);
  headless::pushDisplayClick(display, "lens-coverage");
  headless::pushCommand(CommandRunTests);
  pushIdleTurns(display, 12);
  headless::pushCommand(CommandRunTests);
  pushIdleTurns(display, 12);
  headless::pushCloseWindow(EditorWindow);
  runEditor();
  const std::vector<std::string> nodes = headless::displayNodes(display);
  CHECK(lineWith(nodes,
                 "partial id=/app/f tooltip=\"/app/f: 2 of 4 instructions reached by /t1\"") > 0);
  CHECK(lineWith(nodes, "tests failed, coverage of the last good run") > 0);
  // Two test runs, and the failing one started no outline: the file is still the good run's.
  CHECK(countCalls(
            "ps_ui_process_start(\"primec\", \"--test\\n--emit-coverage\\n--import-path\\n") == 2);
  CHECK(countCalls("ps_ui_process_start(\"primec\", \"--emit=outline\\n--coverage\\n") == 1);
  CHECK(coverageFileText(root) == coverageDocument(2));
}

TEST_SUITE_END();
