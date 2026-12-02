// /std/outline (docs/spec/stdlib-reference.md, docs/AiWorkflowPlan.md section 4.2): the display description of an
// outline, as deterministic JSON. The outlines are the goldens of `primec --emit=outline` in tests/fixtures/outline/;
// the descriptions are tests/fixtures/display/*.display.json. Run with PRIMESTRUCT_UPDATE_DISPLAY_GOLDENS set to
// rewrite them and read the diff. No window is opened: a description is text.
#include "primec/embed/Script.h"
#include "primec/embed/ScriptEngine.h"
#include "primec/testing/TestScratch.h"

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
};

// Describes each job on the VM, in one small program that reads the outline files and writes the descriptions to files,
// so a case compiles the standard library once. `runs` runs the compiled program that many times; the result is the
// descriptions of the last run, and every run must write the same bytes.
std::vector<std::string> describeOnVm(const std::vector<Job> &jobs, int runs = 1) {
  std::string source = "import /std/outline/*\n"
                       "import /std/text/*\n"
                       "import /std/text/view/*\n"
                       "\n"
                       "[return<int> effects(file_read, file_write, heap_alloc)]\n"
                       "describe_to([StringView] outlinePath, [StringView] entered, [StringView] resultPath) {\n"
                       "  [String mut] outline{String{}}\n"
                       "  if(readTextInto(outlinePath, outline) != 0i32) {\n"
                       "    return(1i32)\n"
                       "  }\n"
                       "  [String] text{describe(outline.view(), entered, 960i32)}\n"
                       "  return(writeText(resultPath, text.view()))\n"
                       "}\n"
                       "\n"
                       "[return<int> effects(file_read, file_write, heap_alloc)]\n"
                       "main() {\n"
                       "  [i32 mut] failed{0i32}\n";
  std::vector<std::string> resultPaths;
  for (size_t i = 0; i < jobs.size(); ++i) {
    resultPaths.push_back(scratch("description" + std::to_string(i) + ".json"));
    source += "  failed = failed + describe_to(\"" + jobs[i].outlinePath + "\", \"" + jobs[i].entered + "\", \"" +
              resultPaths[i] + "\")\n";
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
      CHECK_MESSAGE(now == descriptions, "run " << run << " wrote other bytes than run " << run - 1);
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
  CHECK_MESSAGE(actual == readFile(golden), goldenName << " differs from the description printed by /std/outline");
}
} // namespace

TEST_CASE("the description of the shapes outline matches the golden on the VM") {
  checkGolden(describeOnVm({{Fixtures + "outline/shapes.outline.json", ""}})[0], "shapes.display.json");
}

TEST_CASE("the description of the chain outline matches the golden on the VM") {
  checkGolden(describeOnVm({{Fixtures + "outline/chain.outline.json", ""}})[0], "chain.display.json");
}

TEST_CASE("an entered namespace has a report with effects, callers and callees") {
  checkGolden(describeOnVm({{Fixtures + "outline/chain.outline.json", "/app"}})[0], "chain_app.display.json");
}

TEST_CASE("an entered leaf has a report with its signature and no boxes below") {
  checkGolden(describeOnVm({{Fixtures + "outline/shapes.outline.json", "/geometry/double_it"}})[0],
              "shapes_double_it.display.json");
}

TEST_CASE("a description is identical across runs") {
  const auto descriptions = describeOnVm({{Fixtures + "outline/chain.outline.json", "/app"},
                                          {Fixtures + "outline/shapes.outline.json", ""}},
                                         3);
  CHECK(!descriptions[0].empty());
  CHECK(descriptions[0] != descriptions[1]);
}

TEST_CASE("text that is not an outline, and a path with no definition, give one error text") {
  const std::string notJson = scratch("not_an_outline.json");
  std::ofstream(notJson, std::ios::binary) << "{\"outlineVersion\": ";
  const auto descriptions =
      describeOnVm({{notJson, ""}, {Fixtures + "outline/shapes.outline.json", "/nowhere"}});
  CHECK(descriptions[0].find("\"color\":\"error\"") != std::string::npos);
  CHECK(descriptions[0].find("unexpected end of input") != std::string::npos);
  CHECK(descriptions[1].find("\"color\":\"error\"") != std::string::npos);
  CHECK(descriptions[1].find("no definition at the entered path") != std::string::npos);
}

TEST_SUITE_END();
