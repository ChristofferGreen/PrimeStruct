// /std/outline (docs/spec/stdlib-reference.md, docs/architecture/AiWorkflowPlan.md section 4.2): the display description of an
// outline, as deterministic JSON. The outlines are the goldens of `primec --emit=outline` in tests/fixtures/outline/;
// the descriptions are tests/fixtures/display/*.display.json. Run with PRIMESTRUCT_UPDATE_DISPLAY_GOLDENS set to
// rewrite them and read the diff. No window is opened: a description is text.
#include "primec/embed/Script.h"
#include "primec/embed/ScriptEngine.h"
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using primec::embed::ScriptEngine;

TEST_SUITE_BEGIN("primestruct.backend.outline_display");

namespace {
const std::string Fixtures = std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/";

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string scratch(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("outline_display");
  std::filesystem::create_directories(dir);
  return (dir / name).string();
}

struct Job {
  std::string outlinePath;
  // The path of the box to enter, or empty for the whole program.
  std::string entered;
  // The lens, or empty for `describe` without one.
  std::string lens;
  // The file of the review notes, or empty for none.
  std::string notesPath = "";
  // The file of the base outline the change lens compares with, or empty for none.
  std::string basePath = "";
};

// Describes each job on the VM, in one small program that reads the outline files and writes the descriptions to files,
// so a case compiles the standard library once. `runs` runs the compiled program that many times; the result is the
// descriptions of the last run, and every run must write the same bytes.
std::vector<std::string> describeOnVm(const std::vector<Job> &jobs, int runs = 1) {
  std::string source =
      "import /std/outline/*\n"
      "import /std/text/*\n"
      "import /std/text/view/*\n"
      "\n"
      "[return<int> effects(file_read, file_write, heap_alloc)]\n"
      "describe_to([StringView] outlinePath, [StringView] entered, [StringView] "
      "lens, [StringView] notesPath, [StringView] basePath, [StringView] resultPath) {\n"
      "  [String mut] outline{String{}}\n"
      "  if(readTextInto(outlinePath, outline) != 0i32) {\n"
      "    return(1i32)\n"
      "  }\n"
      "  [String mut] text{String{}}\n"
      "  if(lens.equalsText(\"queue-json\")) {\n"
      "    [String mut] queueNotes{String{}}\n"
      "    if(!notesPath.empty() && readTextInto(notesPath, queueNotes) != 0i32) {\n"
      "      return(1i32)\n"
      "    }\n"
      "    return(writeText(resultPath, reviewQueue(outline.view(), queueNotes.view()).view()))\n"
      "  }\n"
      "  if(lens.empty()) {\n"
      "    text = describe(outline.view(), entered, 960i32)\n"
      "  } else {\n"
      "    text = describe(outline.view(), entered, 960i32, lens)\n"
      "  }\n"
      "  if(!notesPath.empty()) {\n"
      "    [String mut] notes{String{}}\n"
      "    if(readTextInto(notesPath, notes) != 0i32) {\n"
      "      return(1i32)\n"
      "    }\n"
      "    text = describe(outline.view(), entered, 960i32, lens, notes.view())\n"
      "  }\n"
      "  if(!basePath.empty()) {\n"
      "    [String mut] base{String{}}\n"
      "    if(readTextInto(basePath, base) != 0i32) {\n"
      "      return(1i32)\n"
      "    }\n"
      "    [String] compared{changes(base.view(), outline.view())}\n"
      "    text = describe(outline.view(), entered, 960i32, lens, \"\", compared.view())\n"
      "  }\n"
      "  return(writeText(resultPath, text.view()))\n"
      "}\n"
      "\n"
      "[return<int> effects(file_read, file_write, heap_alloc)]\n"
      "main() {\n"
      "  [i32 mut] failed{0i32}\n";
  std::vector<std::string> resultPaths;
  for (size_t i = 0; i < jobs.size(); ++i) {
    resultPaths.push_back(scratch("description" + std::to_string(i) + ".json"));
    source += "  failed = failed + describe_to(\"" + jobs[i].outlinePath + "\", \"" +
              jobs[i].entered + "\", \"" + jobs[i].lens + "\", \"" + jobs[i].notesPath + "\", \"" +
              jobs[i].basePath + "\", \"" + resultPaths[i] + "\")\n";
  }
  source += "  return(failed)\n}\n";
  const std::string programPath = scratch("describe.prime");
  std::ofstream(programPath, std::ios::binary) << source;
  ScriptEngine engine;
  const auto script = engine.compileFile(programPath);
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  std::vector<std::string> descriptions;
  for (int run = 0; run < runs; ++run) {
    const auto result = script.run();
    REQUIRE_MESSAGE(result.ok, result.diagnostics);
    REQUIRE(result.exitCode == 0);
    std::vector<std::string> now;
    for (const std::string &path : resultPaths) {
      now.push_back(readFile(path));
    }
    if (run > 0) {
      CHECK_MESSAGE(now == descriptions,
                    "run " << run << " wrote other bytes than run " << run - 1);
    }
    descriptions = now;
  }
  return descriptions;
}

// Compares with the golden; with PRIMESTRUCT_UPDATE_DISPLAY_GOLDENS set it writes the golden instead.
void checkGolden(const std::string &actual, const std::string &goldenName) {
  const std::string golden = Fixtures + "display/" + goldenName;
  if (std::getenv("PRIMESTRUCT_UPDATE_DISPLAY_GOLDENS") != nullptr) {
    std::ofstream(golden, std::ios::binary) << actual;
    return;
  }
  CHECK_MESSAGE(actual == readFile(golden),
                goldenName << " differs from the description printed by /std/outline");
}
} // namespace

TEST_CASE("the description of the shapes outline matches the golden on the VM") {
  checkGolden(describeOnVm({{Fixtures + "outline/shapes.outline.json", "", ""}})[0],
              "shapes.display.json");
}

TEST_CASE("the description of the chain outline matches the golden on the VM") {
  checkGolden(describeOnVm({{Fixtures + "outline/chain.outline.json", "", ""}})[0],
              "chain.display.json");
}

TEST_CASE("an entered namespace has a report with effects, callers and callees") {
  checkGolden(describeOnVm({{Fixtures + "outline/chain.outline.json", "/app", ""}})[0],
              "chain_app.display.json");
}

TEST_CASE("an entered leaf has a report with its signature and no boxes below") {
  checkGolden(
      describeOnVm({{Fixtures + "outline/shapes.outline.json", "/geometry/double_it", ""}})[0],
      "shapes_double_it.display.json");
}

TEST_CASE("review notes draw the mark, the stale summary and the action, and the report lists the "
          "summaries") {
  const std::string notes = Fixtures + "outline/chain.review_notes.json";
  checkGolden(describeOnVm({{Fixtures + "outline/chain.outline.json", "", "effects", notes}})[0],
              "chain_review.display.json");
  checkGolden(
      describeOnVm({{Fixtures + "outline/chain.outline.json", "/app", "effects", notes}})[0],
      "chain_app_review.display.json");
}

TEST_CASE("an entered definition that is reviewed says so and offers no action") {
  const std::string notes = Fixtures + "outline/chain.review_notes.json";
  const std::string text = describeOnVm(
      {{Fixtures + "outline/chain.outline.json", "/app/clamp_port", "effects", notes}})[0];
  CHECK(text.find("\"text\":\"reviewed 2026-12-09\"") != std::string::npos);
  CHECK(text.find("mark-reviewed") == std::string::npos);
}

TEST_CASE("notes that are not review notes draw nothing of the review") {
  const std::string notes = scratch("not_notes.json");
  std::ofstream(notes, std::ios::binary) << "{\"hello\": 1}\n";
  const std::string plain =
      describeOnVm({{Fixtures + "outline/chain.outline.json", "/app", "effects"}})[0];
  const std::string withNotes =
      describeOnVm({{Fixtures + "outline/chain.outline.json", "/app", "effects", notes}})[0];
  CHECK(withNotes == plain);
}

TEST_CASE("a description is identical across runs") {
  const auto descriptions = describeOnVm({{Fixtures + "outline/chain.outline.json", "/app", ""},
                                          {Fixtures + "outline/shapes.outline.json", "", ""}},
                                         3);
  CHECK(!descriptions[0].empty());
  CHECK(descriptions[0] != descriptions[1]);
}

TEST_CASE("text that is not an outline, and a path with no definition, give one error text") {
  const std::string notJson = scratch("not_an_outline.json");
  std::ofstream(notJson, std::ios::binary) << "{\"outlineVersion\": ";
  const auto descriptions =
      describeOnVm({{notJson, "", ""}, {Fixtures + "outline/shapes.outline.json", "/nowhere", ""}});
  CHECK(descriptions[0].find("\"color\":\"error\"") != std::string::npos);
  CHECK(descriptions[0].find("unexpected end of input") != std::string::npos);
  CHECK(descriptions[1].find("\"color\":\"error\"") != std::string::npos);
  CHECK(descriptions[1].find("no definition at the entered path") != std::string::npos);
}

// The `height` of the box of `id` in a description (one node per line), or -1.
int heightOfBox(const std::string &description, const std::string &id) {
  const size_t at = description.find("\"id\":\"" + id + "\",");
  if (at == std::string::npos) {
    return -1;
  }
  const size_t height = description.find("\"height\":", at);
  return std::stoi(description.substr(height + 9));
}

// The text of the line of the box `id`.
std::string boxLine(const std::string &description, const std::string &id) {
  const size_t at = description.find("\"id\":\"" + id + "\",");
  if (at == std::string::npos) {
    return {};
  }
  const size_t start = description.rfind('\n', at);
  return description.substr(start == std::string::npos ? 0 : start,
                            description.find('\n', at) - start);
}

TEST_CASE("the structure lens colors dead code, duplicates and large definitions and names why") {
  const std::string outline = Fixtures + "outline/structure.outline.json";
  const std::string described = describeOnVm({{outline, "", "structure"}})[0];
  checkGolden(described, "structure_structure.display.json");
  // By state: not reached, the same twice, long, and plain.
  CHECK(boxLine(described, "/tools/dead_helper").find("\"color\":\"dead\"") != std::string::npos);
  CHECK(boxLine(described, "/tools/copy_a").find("\"color\":\"duplicate\"") != std::string::npos);
  CHECK(boxLine(described, "/tools/copy_b").find("\"color\":\"duplicate\"") != std::string::npos);
  CHECK(boxLine(described, "/tools/big").find("\"color\":\"large\"") != std::string::npos);
  CHECK(boxLine(described, "/tools/used").find("\"color\":\"ok\"") != std::string::npos);
  // Each tooltip names the definition responsible.
  CHECK(boxLine(described, "/tools/dead_helper")
            .find("\"tooltip\":\"/tools/dead_helper: dead, not reached") != std::string::npos);
  CHECK(boxLine(described, "/tools/copy_a")
            .find("\"tooltip\":\"/tools/copy_a: duplicate of /tools/copy_b\"") !=
        std::string::npos);
  CHECK(boxLine(described, "/tools/copy_b")
            .find("\"tooltip\":\"/tools/copy_b: duplicate of /tools/copy_a\"") !=
        std::string::npos);
  CHECK(boxLine(described, "/tools/big").find("\"tooltip\":\"/tools/big: 54 lines, large\"") !=
        std::string::npos);
  // The namespace takes the worst state of what is inside it, and its tooltip names the definition that makes it so.
  CHECK(boxLine(described, "/tools").find("\"color\":\"dead\"") != std::string::npos);
  CHECK(boxLine(described, "/tools").find("\"tooltip\":\"/tools/dead_helper: dead") !=
        std::string::npos);
  // Size: a box with no boxes inside it is as tall as its code asks.
  CHECK(heightOfBox(described, "/tools/big") > heightOfBox(described, "/tools/used") + 40);
  CHECK(heightOfBox(described, "/tools/big") > heightOfBox(described, "/tools/copy_a") + 40);
}

TEST_CASE(
    "the purity lens colors boxes by level, and the tooltip and the report name who makes it") {
  const std::string outline = Fixtures + "outline/purity.outline.json";
  const auto descriptions =
      describeOnVm({{outline, "", "purity"}, {outline, "/chain_world", "purity"}});
  checkGolden(descriptions[0], "purity_purity.display.json");
  CHECK(boxLine(descriptions[0], "/double_it").find("\"color\":\"pure\"") != std::string::npos);
  CHECK(boxLine(descriptions[0], "/double_it").find("\"tooltip\":\"pure\"") != std::string::npos);
  // The boxes of /count_items and /report that matter are the definitions' own, not the links of the report above them.
  CHECK(descriptions[0].find("\"color\":\"allocates\",\"tooltip\":\"allocates\"") !=
        std::string::npos);
  CHECK(boxLine(descriptions[0], "/add_one").find("\"color\":\"mutates_arguments\"") !=
        std::string::npos);
  // A definition that is not the one responsible says which one is.
  CHECK(boxLine(descriptions[0], "/chain_world").find("\"color\":\"touches_world\"") !=
        std::string::npos);
  CHECK(boxLine(descriptions[0], "/chain_world")
            .find("\"tooltip\":\"touches_world, made by /report\"") != std::string::npos);
  CHECK(descriptions[0].find("\"color\":\"touches_world\",\"tooltip\":\"touches_world\",") !=
        std::string::npos);
  // The report of an entered box gives the level and a link to the definition that makes it.
  CHECK(descriptions[1].find("\"text\":\"purity touches_world\"") != std::string::npos);
  CHECK(descriptions[1].find("\"id\":\"/report\"") != std::string::npos);
}

TEST_CASE(
    "the purity lens of a pure definition has no cause row, and the effects lens has no purity") {
  const std::string outline = Fixtures + "outline/purity.outline.json";
  const auto descriptions =
      describeOnVm({{outline, "/chain_pure", "purity"}, {outline, "/chain_pure", ""}});
  CHECK(descriptions[0].find("\"text\":\"purity pure\"") != std::string::npos);
  CHECK(descriptions[0].find("made by") == std::string::npos);
  CHECK(descriptions[1].find("\"text\":\"purity ") == std::string::npos);
  CHECK(descriptions[1].find("tooltip") == std::string::npos);
}

TEST_CASE("the effects lens is the default and the structure lens is only for a description that "
          "asks for it") {
  const std::string outline = Fixtures + "outline/structure.outline.json";
  const auto descriptions =
      describeOnVm({{outline, "", ""}, {outline, "", "effects"}, {outline, "/tools", "structure"}});
  CHECK(descriptions[0] == descriptions[1]);
  CHECK(descriptions[0].find("tooltip") == std::string::npos);
  CHECK(descriptions[0].find("\"color\":\"dead\"") == std::string::npos);
  // An entered box is described in the lens too, with the tooltip of its definitions.
  CHECK(descriptions[2].find("\"entered\":\"/tools\"") != std::string::npos);
  CHECK(boxLine(descriptions[2], "/tools/big").find("\"color\":\"large\"") != std::string::npos);
}

TEST_CASE("the structure lens of an outline without hashes finds no duplicates, and an unknown "
          "lens is an error") {
  // The shapes golden has hashes: remove them to read an outline from before hashes existed.
  std::string text = readFile(Fixtures + "outline/shapes.outline.json");
  for (size_t at = text.find(",\n      \"hash\": "); at != std::string::npos;
       at = text.find(",\n      \"hash\": ")) {
    // Keep the comma that ends the line before: the keys that follow the hash stay valid JSON.
    text.erase(at + 1, text.find('\n', at + 3) - at - 1);
  }
  REQUIRE(text.find("\"hash\"") == std::string::npos);
  const std::string unhashed = scratch("shapes_without_hashes.json");
  std::ofstream(unhashed, std::ios::binary) << text;
  const auto descriptions = describeOnVm(
      {{unhashed, "", "structure"}, {Fixtures + "outline/shapes.outline.json", "", "colorful"}});
  CHECK(descriptions[0].find("\"color\":\"duplicate\"") == std::string::npos);
  CHECK(descriptions[0].find("\"tooltip\"") != std::string::npos);
  CHECK(descriptions[1].find("\"color\":\"error\"") != std::string::npos);
  CHECK(descriptions[1].find("no such lens") != std::string::npos);
}

namespace {
// The outline of a source of tests/fixtures/outline/changes/, from the compiler.
std::string compilerOutline(const std::string &source, const std::string &name) {
  const std::string out = scratch(name);
  const std::string command = "cd '" + Fixtures + "outline/changes' && '" +
                              std::string(PRIMESTRUCT_PRIMEC_PATH) + "' --emit=outline " + source +
                              " > '" + out + "' 2> '" + out + ".err'";
  REQUIRE_MESSAGE(std::system(command.c_str()) == 0, readFile(out + ".err"));
  return out;
}
} // namespace

TEST_CASE("the change lens colors boxes by class, names the definition and its class, and a "
          "namespace its loudest child") {
  const std::string base = compilerOutline("base.prime", "change_base.outline.json");
  const std::string current = compilerOutline("current.prime", "change_current.outline.json");
  const auto descriptions = describeOnVm(
      {{current, "", "change", "", base}, {current, "/shop/util", "change", "", base}});
  checkGolden(descriptions[0], "changes_change.display.json");
  const std::string &whole = descriptions[0];
  // A respelling is unchanged; an edited body, a flipped inferred type and a printing body each have their class.
  CHECK(boxLine(whole, "/shop/util/plus_one").find("\"color\":\"unchanged\"") != std::string::npos);
  CHECK(boxLine(whole, "/shop/util/double_it").find("\"color\":\"body_changed\"") !=
        std::string::npos);
  CHECK(boxLine(whole, "/shop/ratio").find("\"color\":\"signature_changed\"") != std::string::npos);
  // (the report of the whole program links /shop/tick first, hence the search for the box's own color and tooltip)
  CHECK(whole.find("\"color\":\"effects_changed\",\"tooltip\":\"/shop/tick: effects_changed\"") !=
        std::string::npos);
  CHECK(boxLine(whole, "/shop/run").find("\"color\":\"reinstantiated\"") != std::string::npos);
  CHECK(boxLine(whole, "/shop/fresh").find("\"color\":\"added\"") != std::string::npos);
  // Each tooltip names the definition and its class; a namespace's also the child that makes it.
  CHECK(boxLine(whole, "/shop/util")
            .find("\"tooltip\":\"/shop/util: body_changed (/shop/util/double_it)\"") !=
        std::string::npos);
  // The namespace that lost a definition is colored removed, and its report says which child.
  CHECK(boxLine(whole, "/shop").find("\"color\":\"removed\"") != std::string::npos);
  CHECK(descriptions[1].find("\"text\":\"change body_changed\"") != std::string::npos);
  CHECK(descriptions[1].find("\"id\":\"/shop/util/double_it\"") != std::string::npos);
}

TEST_CASE("the change lens without a base says so, and the other lenses are unchanged") {
  const std::string current = compilerOutline("current.prime", "change_none.outline.json");
  const auto descriptions = describeOnVm({{current, "", "change"}, {current, "", "effects"}});
  CHECK(descriptions[0].find("\"color\":\"error\"") != std::string::npos);
  CHECK(descriptions[0].find("no base") != std::string::npos);
  CHECK(descriptions[0].find("body_changed") == std::string::npos);
  CHECK(descriptions[1].find("no base") == std::string::npos);
  CHECK(descriptions[1].find("tooltip") == std::string::npos);
}

namespace {
// The outline of tests/fixtures/outline/level/main.prime made with the raise lint (`--lint=raise`), or without it.
std::string levelOutline(const std::string &name, bool linted) {
  const std::string out = scratch(name);
  const std::string command = "cd '" + Fixtures + "outline/level' && '" +
                              std::string(PRIMESTRUCT_PRIMEC_PATH) + "' --emit=outline " +
                              (linted ? "--lint=raise " : "") + "main.prime > '" + out + "' 2> '" +
                              out + ".err'";
  REQUIRE_MESSAGE(std::system(command.c_str()) == 0, readFile(out + ".err"));
  return out;
}

// What `fix_files` and `fix_edit` make for the box and the file: one line each of the files, then `ok`, the counts, the
// range and the new text of the range.
std::string fixesOnVm(const std::string &outlinePath,
                      const std::string &box,
                      const std::string &file,
                      const std::string &sourcePath) {
  const std::string resultPath = scratch("fixes_result.txt");
  const std::string programPath = scratch("fixes.prime");
  std::ofstream(programPath, std::ios::binary)
      << "import /std/outline/*\n"
         "import /std/collections/*\n"
         "import /std/text/*\n"
         "import /std/text/view/*\n"
         "\n"
         "[return<int> effects(file_read, file_write, heap_alloc)]\n"
         "main() {\n"
         "  [String mut] outline{String{}}\n"
         "  [String mut] source{String{}}\n"
         "  if(readTextInto(\"" +
             outlinePath + "\", outline) != 0i32 || readTextInto(\"" + sourcePath +
             "\", source) != 0i32) {\n"
             "    return(1i32)\n"
             "  }\n"
             "  [String mut] report{String{}}\n"
             "  [vector<String>] files{fix_files(outline.view(), \"" +
             box +
             "\")}\n"
             "  for([i32 mut] i{0i32}, i < files.count(), i++) {\n"
             "    report.append(\"file \")\n"
             "    appendView(report, files[i].view())\n"
             "    report.append(\"\\n\")\n"
             "  }\n"
             "  [RangeEdit] edit{fix_edit(outline.view(), \"" +
             box + "\", \"" + file +
             "\", source.view())}\n"
             "  report.append(\"ok \")\n"
             "  [i32 mut] okFlag{0i32}\n"
             "  if(edit.ok) {\n"
             "    okFlag = 1i32\n"
             "  }\n"
             "  report.appendI64(convert<i64>(okFlag))\n"
             "  report.append(\" count \")\n"
             "  report.appendI64(convert<i64>(edit.count))\n"
             "  report.append(\" skipped \")\n"
             "  report.appendI64(convert<i64>(edit.skipped))\n"
             "  report.append(\" range \")\n"
             "  report.appendI64(convert<i64>(edit.startLine))\n"
             "  report.append(\":\")\n"
             "  report.appendI64(convert<i64>(edit.startColumn))\n"
             "  report.append(\"-\")\n"
             "  report.appendI64(convert<i64>(edit.endLine))\n"
             "  report.append(\":\")\n"
             "  report.appendI64(convert<i64>(edit.endColumn))\n"
             "  report.append(\"\\n\")\n"
             "  appendView(report, edit.text.view())\n"
             "  return(writeText(\"" +
             resultPath +
             "\", report.view()))\n"
             "}\n";
  ScriptEngine engine;
  const auto script = engine.compileFile(programPath);
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  REQUIRE(result.exitCode == 0);
  return readFile(resultPath);
}
} // namespace

TEST_CASE(
    "the level lens colors boxes by raisable and low-level constructs and names the first one") {
  const std::string outline = levelOutline("level.outline.json", true);
  const auto descriptions = describeOnVm({{outline, "", "level"}, {outline, "/app", "level"}});
  checkGolden(descriptions[0], "level_level.display.json");
  const std::string &whole = descriptions[0];
  // (the report links the definitions first, hence the search for the box's own color and tooltip)
  CHECK(whole.find("\"color\":\"raisable\",\"tooltip\":\"/app/first: 1 raisable, 0 low-level\"") !=
        std::string::npos);
  CHECK(whole.find("\"color\":\"raisable\",\"tooltip\":\"/app/second: 2 raisable, 0 low-level\"") !=
        std::string::npos);
  CHECK(whole.find("\"color\":\"low_level\",\"tooltip\":\"/app/widen: 0 raisable, 1 low-level\"") !=
        std::string::npos);
  CHECK(whole.find("\"color\":\"plain\",\"tooltip\":\"/app/clean: 0 raisable, 0 low-level\"") !=
        std::string::npos);
  // The namespace has the sum, and its tooltip leads to the first definition that holds a raisable construct.
  CHECK(boxLine(whole, "/app").find("\"color\":\"raisable\"") != std::string::npos);
  CHECK(boxLine(whole, "/app")
            .find("\"tooltip\":\"/app: 3 raisable, 1 low-level, first in /app/first\"") !=
        std::string::npos);
  // The report offers Fix all for the box that is entered, and the program's for the whole program.
  CHECK(whole.find("\"id\":\"fix-all\"") != std::string::npos);
  CHECK(descriptions[1].find("\"id\":\"fix-all/app\"") != std::string::npos);
  CHECK(descriptions[1].find("\"text\":\"level 3 raisable, 1 low-level\"") != std::string::npos);
}

TEST_CASE(
    "the level lens of an outline without lint counts says so, and a clean box offers no fix") {
  const auto described =
      describeOnVm({{levelOutline("level_plain.outline.json", false), "", "level"},
                    {levelOutline("level_clean.outline.json", true), "/app/clean", "level"}});
  CHECK(described[0].find("\"color\":\"error\"") != std::string::npos);
  CHECK(described[0].find("no lint counts") != std::string::npos);
  CHECK(described[1].find("fix-all") == std::string::npos);
  CHECK(described[1].find("\"text\":\"level 0 raisable, 0 low-level\"") != std::string::npos);
}

namespace {
// The outline of tests/fixtures/outline/coverage/main.prime with the coverage of its tests merged in, or without it.
std::string
coverageOutline(const std::string &name, bool covered, const std::string &fixture = "coverage") {
  const std::string document = scratch(name + ".coverage.json");
  const std::string out = scratch(name);
  const std::string primec = std::string(PRIMESTRUCT_PRIMEC_PATH);
  const std::string directory = "cd '" + Fixtures + "outline/" + fixture + "' && '" + primec + "' ";
  REQUIRE_MESSAGE(std::system((directory + "--test --emit-coverage -o '" + document +
                               "' main.prime > '" + out + ".log' 2>&1")
                                  .c_str()) == 0,
                  readFile(out + ".log"));
  const std::string command = directory + "--emit=outline " +
                              (covered ? "--coverage '" + document + "' " : std::string()) +
                              "main.prime > '" + out + "' 2> '" + out + ".err'";
  REQUIRE_MESSAGE(std::system(command.c_str()) == 0, readFile(out + ".err"));
  return out;
}
} // namespace

TEST_CASE("the coverage lens colors boxes by the share of instructions the tests reached") {
  const std::string outline = coverageOutline("coverage.outline.json", true);
  const auto descriptions =
      describeOnVm({{outline, "", "coverage"}, {outline, "/app/second", "coverage"}});
  checkGolden(descriptions[0], "coverage_coverage.display.json");
  const std::string &whole = descriptions[0];
  // (the report links the definitions first, hence the search for the box's own color and tooltip)
  CHECK(whole.find("\"color\":\"covered\",\"tooltip\":\"/app/first: 2 of 2 instructions reached by "
                   "/reaches_both, /reaches_first\"") != std::string::npos);
  CHECK(
      whole.find("\"color\":\"partial\",\"tooltip\":\"/app/second: 7 of 14 instructions reached by "
                 "/reaches_both\"") != std::string::npos);
  CHECK(
      whole.find(
          "\"color\":\"uncovered\",\"tooltip\":\"/app/never: 0 of 2 instructions reached, no test "
          "reaches it\"") != std::string::npos);
  // A namespace sums what is inside it; a definition the document does not list is unknown.
  CHECK(whole.find("\"color\":\"partial\",\"tooltip\":\"/app: 9 of 18 instructions reached by "
                   "/reaches_both, /reaches_first\"") != std::string::npos);
  CHECK(whole.find("\"color\":\"unknown\",\"tooltip\":\"/reaches_first: no coverage\"") !=
        std::string::npos);
  CHECK(whole.find("\"text\":\"coverage 9 of 20 instructions reached\"") != std::string::npos);
  // The report of an entered box names the tests that reach it and the program's lists what nothing reaches.
  CHECK(descriptions[1].find("\"text\":\"reached by\"") != std::string::npos);
  CHECK(descriptions[1].find("\"id\":\"/reaches_both\"") != std::string::npos);
  CHECK(whole.find("\"text\":\"not reached in\"") != std::string::npos);
  CHECK(whole.find("\"id\":\"/app/never\"") != std::string::npos);
}

TEST_CASE("the coverage lens of an outline made without coverage says so") {
  const auto described =
      describeOnVm({{coverageOutline("coverage_plain.outline.json", false), "", "coverage"}});
  CHECK(described[0].find("\"color\":\"error\"") != std::string::npos);
  CHECK(described[0].find("no coverage") != std::string::npos);
  CHECK(described[0].find("\"color\":\"covered\"") == std::string::npos);
}

TEST_CASE("the trust lens colors boxes by machine trust and a namespace by its lowest function") {
  const std::string outline = coverageOutline("trust.outline.json", true, "trust");
  const auto descriptions = describeOnVm({{outline, "", "trust"}, {outline, "/app", "trust"}});
  checkGolden(descriptions[0], "trust_trust.display.json");
  const std::string &whole = descriptions[0];
  CHECK(whole.find("\"color\":\"contracted\",\"tooltip\":\"/app/guarded: contracted\"") !=
        std::string::npos);
  CHECK(whole.find("\"color\":\"tested\",\"tooltip\":\"/app/reached: tested\"") !=
        std::string::npos);
  CHECK(whole.find("\"color\":\"none\",\"tooltip\":\"/app/bare: none\"") != std::string::npos);
  CHECK(whole.find("\"color\":\"none\",\"tooltip\":\"/app: none, lowered by /app/bare\"") !=
        std::string::npos);
  CHECK(whole.find("\"color\":\"contracted\",\"tooltip\":\"/safe: contracted\"") !=
        std::string::npos);
  // A test is no function that trust speaks of.
  CHECK(whole.find("\"color\":\"unknown\",\"tooltip\":\"/reaches_one: no function\"") !=
        std::string::npos);
  CHECK(whole.find("\"text\":\"3 contracted, 1 tested, 2 none\"") != std::string::npos);
  // The report of an entered namespace gives the level and links the function that sets it.
  CHECK(descriptions[1].find("\"text\":\"trust none\"") != std::string::npos);
  CHECK(descriptions[1].find("\"id\":\"/app/bare\"") != std::string::npos);
}

TEST_CASE("the trust lens shows Reviewed next to the machine level") {
  const std::string outline = coverageOutline("trust_review.outline.json", true, "trust");
  const std::string notes = Fixtures + "outline/trust.review_notes.json";
  const std::string text = describeOnVm({{outline, "", "trust", notes}})[0];
  checkGolden(text, "trust_review.display.json");
  // Tested but unreviewed: the level without the mark, and the action that makes one.
  CHECK(text.find("\"color\":\"tested\",\"tooltip\":\"/app/reached: tested\"") !=
        std::string::npos);
  CHECK(text.find("\"id\":\"mark-reviewed/app/reached\"") != std::string::npos);
  // Contracted and reviewed: both are said, the level in the color and the mark in the tooltip and a badge.
  CHECK(text.find("\"color\":\"contracted\",\"tooltip\":\"/app/guarded: contracted, reviewed\"") !=
        std::string::npos);
  CHECK(text.find("\"id\":\"mark-reviewed/app/guarded\"") == std::string::npos);
}

TEST_CASE("the review queue lists impure, unreviewed functions with trust none or tested") {
  const std::string outline = coverageOutline("queue.outline.json", true, "queue");
  const std::string notes = Fixtures + "outline/queue.review_notes.json";
  const std::string text = describeOnVm({{outline, "", "queue", notes}})[0];
  checkGolden(text, "queue_queue.display.json");
  CHECK(text.find("\"text\":\"review queue 3\"") != std::string::npos);
  // Impure and not contracted: the allocating function (never reached) and the one a test reaches; main is impure too.
  CHECK(text.find("\"text\":\"impure: allocates, trust none, unreviewed\"") != std::string::npos);
  CHECK(text.find("\"text\":\"impure: touches_world, trust tested, changed since review\"") !=
        std::string::npos);
  // Left out: contracted, reviewed, pure, a test and the namespace; each entry has one line of reasons.
  size_t reasons = 0;
  for (size_t at = text.find("\"text\":\"impure: "); at != std::string::npos;
       at = text.find("\"text\":\"impure: ", at + 1)) {
    ++reasons;
  }
  CHECK(reasons == 3);
  CHECK(text.find("\"id\":\"mark-reviewed/app/count_items\"") != std::string::npos);
  CHECK(text.find("\"id\":\"mark-reviewed/app/signed_off\"") == std::string::npos);
}

TEST_CASE("the review queue entries are sorted by path with their reasons, and without notes all "
          "are unreviewed") {
  const std::string outline = coverageOutline("queue_json.outline.json", true, "queue");
  const std::string notes = Fixtures + "outline/queue.review_notes.json";
  const auto queues =
      describeOnVm({{outline, "", "queue-json", notes}, {outline, "", "queue-json"}});
  CHECK(queues[0] ==
        "{\"queueVersion\":1,\"entries\":[{\"path\":\"/app/count_items\",\"reasons\":[\"impure: "
        "allocates\","
        "\"trust none\",\"unreviewed\"]},{\"path\":\"/app/report\",\"reasons\":[\"impure: "
        "touches_world\","
        "\"trust tested\",\"changed since review\"]},{\"path\":\"/main\",\"reasons\":[\"impure: "
        "touches_world\",\"trust none\",\"unreviewed\"]}]}");
  // No notes: the reviewed one is listed too.
  CHECK(queues[1].find("/app/signed_off") != std::string::npos);
  // A plain outline has no trust: a problem, no entries.
  const auto plain = describeOnVm(
      {{coverageOutline("queue_plain.outline.json", false, "queue"), "", "queue-json"}});
  CHECK(plain[0] == "{\"queueVersion\": 1, \"problem\": \"no coverage\"}");
}

TEST_CASE("the trust lens of an outline made without coverage says so") {
  const auto described =
      describeOnVm({{coverageOutline("trust_plain.outline.json", false, "trust"), "", "trust"}});
  CHECK(described[0].find("\"color\":\"error\"") != std::string::npos);
  CHECK(described[0].find("no coverage") != std::string::npos);
  CHECK(described[0].find("\"color\":\"tested\"") == std::string::npos);
}

TEST_CASE("the trust lens shows Proved only when proof_status is proved and trust_debt is zero") {
  const std::string outlinePath = scratch("trust_badges.outline.json");
  std::ofstream(outlinePath, std::ios::binary)
      << "{\n"
         "  \"outlineVersion\": 1,\n"
         "  \"entry\": \"/clean\",\n"
         "  \"definitions\": [\n"
         "    {\"path\": \"/clean\", \"kind\": \"function\", \"visibility\": \"public\", "
         "\"signature\": null, \"summary\": \"\", \"source\": null, "
         "\"effects\": {\"declared\": null, \"inferred\": []}, "
         "\"callees\": [], \"callers\": [], \"children\": [], \"descendants\": 0, "
         "\"instances\": 0, \"templateParameters\": [], \"hash\": null, "
         "\"purity\": \"pure\", \"purityCause\": null, \"pure\": true, \"contracts\": [], "
         "\"proof_status\": \"proved\", \"vacuity_status\": \"checked\", \"trust_debt\": 0, "
         "\"coverage\": {\"reached\": 1, \"total\": 1, \"tests\": []}, "
         "\"trust\": \"contracted\", \"trustCause\": null},\n"
         "    {\"path\": \"/indebted\", \"kind\": \"function\", \"visibility\": \"public\", "
         "\"signature\": null, \"summary\": \"\", \"source\": null, "
         "\"effects\": {\"declared\": null, \"inferred\": []}, "
         "\"callees\": [], \"callers\": [], \"children\": [], \"descendants\": 0, "
         "\"instances\": 0, \"templateParameters\": [], \"hash\": null, "
         "\"purity\": \"pure\", \"purityCause\": null, \"pure\": true, \"contracts\": [], "
         "\"proof_status\": \"proved\", \"vacuity_status\": \"vacuous\", \"trust_debt\": 2, "
         "\"coverage\": {\"reached\": 1, \"total\": 1, \"tests\": []}, "
         "\"trust\": \"contracted\", \"trustCause\": null},\n"
         "    {\"path\": \"/prop\", \"kind\": \"function\", \"visibility\": \"private\", "
         "\"signature\": null, \"summary\": \"\", \"source\": null, "
         "\"effects\": {\"declared\": null, \"inferred\": []}, "
         "\"callees\": [], \"callers\": [], \"children\": [], \"descendants\": 0, "
         "\"instances\": 0, \"templateParameters\": [], \"hash\": null, "
         "\"purity\": \"pure\", \"purityCause\": null, \"pure\": false, \"contracts\": [], "
         "\"proof_status\": \"property_tested\", \"vacuity_status\": \"none\", \"trust_debt\": 0, "
         "\"coverage\": {\"reached\": 0, \"total\": 1, \"tests\": []}, "
         "\"trust\": \"none\", \"trustCause\": null}\n"
         "  ]\n"
         "}\n";
  const std::string text = describeOnVm({{outlinePath, "", "trust"}})[0];
  // /clean has proof_status=proved and trust_debt=0 -> green Proved box and badge.
  CHECK(boxLine(text, "/clean").find("\"color\":\"proved\"") != std::string::npos);
  CHECK(text.find("\"color\":\"proved\",\"tooltip\":null,\"text\":\"Proved\"") !=
        std::string::npos);
  // /indebted has proof_status=proved but trust_debt=2 -> NOT green Proved; shows Trust Debt and Vacuous badges.
  CHECK(boxLine(text, "/indebted").find("\"color\":\"proved\"") == std::string::npos);
  CHECK(boxLine(text, "/indebted").find("\"color\":\"contracted\"") != std::string::npos);
  CHECK(boxLine(text, "/indebted").find("trust debt 2") != std::string::npos);
  CHECK(text.find("\"color\":\"trust_debt\",\"tooltip\":null,\"text\":\"Trust Debt: 2\"") !=
        std::string::npos);
  CHECK(text.find("\"color\":\"vacuous\",\"tooltip\":null,\"text\":\"Vacuous\"") !=
        std::string::npos);
  // /prop has proof_status=property_tested -> Property-tested badge.
  CHECK(boxLine(text, "/prop").find("\"color\":\"property_tested\"") != std::string::npos);
  CHECK(text.find("\"color\":\"property_tested\",\"tooltip\":null,\"text\":\"Property-tested\"") !=
        std::string::npos);
  // Report summary includes proved, property-tested, and total trust debt.
  CHECK(text.find("\"text\":\"1 proved, 1 property-tested, trust debt 2\"") != std::string::npos);
}

TEST_CASE(
    "fix_edit makes one replacement for the findings of a box, and refuses a file that changed") {
  const std::string outline = levelOutline("fix.outline.json", true);
  const std::string source = Fixtures + "outline/level/main.prime";
  const std::string whole = fixesOnVm(outline, "", "main.prime", source);
  CHECK(whole.rfind("file main.prime\nok 1 count 3 skipped 0 range 5:12-11:25\n", 0) == 0);
  // The replacement text is the source between the first and the last finding with every finding applied.
  CHECK(whole.find(
            "1)\n  }\n\n  [i32 effects(none)]\n  second([i32] value) {\n    bumped{value + 2}\n"
            "    return(bumped + 0") != std::string::npos);
  // Only the findings inside the box.
  const std::string second = fixesOnVm(outline, "/app/second", "main.prime", source);
  CHECK(second.rfind("file main.prime\nok 1 count 2 skipped 0 range 10:", 0) == 0);
  // A box with no finding has no file and no edit.
  const std::string widen = fixesOnVm(outline, "/app/widen", "main.prime", source);
  CHECK(widen.rfind("ok 0 count 0", 0) == 0);
  // A file that is not what the lint read is refused as a whole.
  const std::string changed = scratch("changed_main.prime");
  std::string text = readFile(source);
  text.replace(text.find("1i32"), 4, "7i32");
  std::ofstream(changed, std::ios::binary) << text;
  CHECK(fixesOnVm(outline, "", "main.prime", changed).find("ok 0 count 0") != std::string::npos);
}

namespace {
// What `definition_at` answers for each of `lines` in `file` of the outline at `outlinePath`, one answer per line.
std::string definitionsAtOnVm(const std::string &outlinePath,
                              const std::string &file,
                              const std::vector<int> &lines) {
  const std::string resultPath = scratch("definition_at_result.txt");
  const std::string programPath = scratch("definition_at.prime");
  std::string calls;
  for (const int line : lines) {
    calls += "  appendView(report, definition_at(outline.view(), \"" + file + "\", " +
             std::to_string(line) + ").view())\n  report.append(\"|\")\n";
  }
  std::ofstream(programPath, std::ios::binary)
      << "import /std/outline/*\n"
         "import /std/collections/*\n"
         "import /std/text/*\n"
         "import /std/text/view/*\n"
         "\n"
         "[return<int> effects(file_read, file_write, heap_alloc)]\n"
         "main() {\n"
         "  [String mut] outline{String{}}\n"
         "  if(readTextInto(\"" +
             outlinePath +
             "\", outline) != 0i32) {\n"
             "    return(1i32)\n"
             "  }\n"
             "  [String mut] report{String{}}\n" +
             calls + "  return(writeText(\"" + resultPath +
             "\", report.view()))\n"
             "}\n";
  ScriptEngine engine;
  const auto script = engine.compileFile(programPath);
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  REQUIRE(result.exitCode == 0);
  return readFile(resultPath);
}
} // namespace

TEST_CASE(
    "definition_at names the innermost function that holds a line, and nothing for other lines") {
  const std::string out = scratch("cursor.outline.json");
  const std::string command = "cd '" + Fixtures + "outline/cursor' && '" +
                              std::string(PRIMESTRUCT_PRIMEC_PATH) +
                              "' --emit=outline main.prime > '" + out + "' 2> '" + out + ".err'";
  REQUIRE_MESSAGE(std::system(command.c_str()) == 0, readFile(out + ".err"));
  // Lines: the comment (1), the struct header (3), a method body (9), the next method (13), the free function (20), a
  // line after every definition (30), and line 0.
  CHECK(definitionsAtOnVm(out, "main.prime", {1, 3, 9, 13, 20, 30, 0}) ==
        "||/Counter/add|/Counter/current|/twice|||");
  // A file the outline does not know.
  CHECK(definitionsAtOnVm(out, "other.prime", {9}) == "|");
}

TEST_SUITE_END();
