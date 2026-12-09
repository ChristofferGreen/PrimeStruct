// /std/outline changes (docs/spec/stdlib-reference.md, docs/AiWorkflowPlan.md section 5.5): two outlines compared into
// one change class per definition. The real pair is the outline of tests/fixtures/outline/changes/base.prime and
// current.prime made by `primec --emit=outline`; the other pairs are small outlines written here. The comparison runs on
// the VM; nothing opens a window and no git is run.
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

TEST_SUITE_BEGIN("primestruct.backend.outline_changes");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;
const std::string Fixtures = std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/";

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::filesystem::path scratchDir() {
  const std::filesystem::path dir = primec::testing::testScratchDir("outline_changes");
  std::filesystem::create_directories(dir);
  return dir;
}

std::string writeScratch(const std::string &name, const std::string &text) {
  const std::string path = (scratchDir() / name).string();
  std::ofstream(path, std::ios::binary) << text;
  return path;
}

// The outline of a source file of the fixtures, from the compiler.
std::string outlineOf(const std::string &source, const std::string &name) {
  const std::string out = (scratchDir() / name).string();
  const std::string command =
      "cd '" + (std::filesystem::path(Fixtures) / "outline" / "changes").string() + "' && '" + Primec +
      "' --emit=outline " + source + " > '" + out + "' 2> '" + out + ".err'";
  REQUIRE_MESSAGE(std::system(command.c_str()) == 0, readFile(out + ".err"));
  return out;
}

struct Pair {
  std::string basePath;
  std::string currentPath;
};

// Compares each pair on the VM, in one small program that reads the outline files and writes the results to files, so a
// case compiles the standard library once. Every run must write the same bytes.
std::vector<std::string> changesOnVm(const std::vector<Pair> &pairs, int runs = 1) {
  std::string source = "import /std/outline/*\n"
                       "import /std/text/*\n"
                       "import /std/text/view/*\n"
                       "\n"
                       "[effects(file_read, file_write, heap_alloc)]\n"
                       "compare_to([StringView] basePath, [StringView] currentPath, [StringView] resultPath) {\n"
                       "  [String mut] base{String{}}\n"
                       "  [String mut] current{String{}}\n"
                       "  if(readTextInto(basePath, base) != 0 || readTextInto(currentPath, current) != 0) {\n"
                       "    return(1)\n"
                       "  }\n"
                       "  [String] text{changes(base.view(), current.view())}\n"
                       "  return(writeText(resultPath, text.view()))\n"
                       "}\n"
                       "\n"
                       "[int effects(file_read, file_write, heap_alloc)]\n"
                       "main() {\n"
                       "  [i32 mut] failed{0}\n";
  std::vector<std::string> resultPaths;
  for (size_t i = 0; i < pairs.size(); ++i) {
    resultPaths.push_back((scratchDir() / ("changes" + std::to_string(i) + ".json")).string());
    source += "  failed = failed + compare_to(\"" + pairs[i].basePath + "\", \"" + pairs[i].currentPath +
              "\", \"" + resultPaths[i] + "\")\n";
  }
  source += "  return(failed)\n}\n";
  const std::string programPath = writeScratch("changes.prime", source);
  ScriptEngine engine;
  const auto script = engine.compileFile(programPath);
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  std::vector<std::string> results;
  for (int run = 0; run < runs; ++run) {
    const auto result = script.run();
    REQUIRE_MESSAGE(result.ok, result.diagnostics);
    REQUIRE(result.exitCode == 0);
    std::vector<std::string> now;
    for (const std::string &path : resultPaths) {
      now.push_back(readFile(path));
    }
    if (run > 0) {
      CHECK_MESSAGE(now == results, "run " << run << " wrote other bytes than run " << run - 1);
    }
    results = now;
  }
  return results;
}

// Whether `result` lists `path` with `className` and `child` (the compact JSON of `changes`).
bool lists(const std::string &result, const std::string &path, const std::string &className,
           const std::string &child = "") {
  return result.find("{\"path\":\"" + path + "\",\"class\":\"" + className + "\",\"child\":\"" + child + "\"}") !=
         std::string::npos;
}

// A one-definition outline: a function `path` with the given hashes and members.
struct Fn {
  std::string path = "/a";
  std::string kind = "function";
  std::string signature = "s1";
  std::string body = "b1";
  std::string declared = "[]";
  std::string inferred = "[]";
  std::string callees = "[]";
  std::string contracts = ""; // "" leaves the key out
  std::string scheme = "canonical-ast-1";
  std::string children = "[]";
  int instances = 0;
};

std::string outlineText(const std::vector<Fn> &defs) {
  std::string out = "{\"outlineVersion\": 1, \"entry\": \"/main\", \"definitions\": [\n";
  for (size_t i = 0; i < defs.size(); ++i) {
    const Fn &d = defs[i];
    const bool hashed = d.kind != "namespace";
    out += "{\"path\": \"" + d.path + "\", \"kind\": \"" + d.kind + "\", \"effects\": {\"declared\": " +
           d.declared + ", \"inferred\": " + d.inferred + "}, \"callees\": " + d.callees +
           ", \"children\": " + d.children + ", \"instances\": " + std::to_string(d.instances) +
           ", \"purity\": \"pure\", \"hash\": " +
           (hashed ? "{\"scheme\": \"" + d.scheme + "\", \"signature\": \"" + d.signature + "\", \"body\": \"" +
                         d.body + "\", \"whole\": \"w\"}"
                   : std::string("null")) +
           (d.contracts.empty() ? "" : ", \"contracts\": " + d.contracts) + "}";
    out += i + 1 < defs.size() ? ",\n" : "\n";
  }
  return out + "]}\n";
}
} // namespace

TEST_CASE("changes classifies the edits of a real program pair on the VM") {
  const std::string base = outlineOf("base.prime", "base.outline.json");
  const std::string current = outlineOf("current.prime", "current.outline.json");
  const std::string result = changesOnVm({{base, current}}, 2)[0];
  // A respelling (and a changed summary) is unchanged; an edited body, a flipped inferred type and an effect each give
  // their own class.
  CHECK(lists(result, "/shop/util/plus_one", "unchanged"));
  CHECK(lists(result, "/shop/untouched", "unchanged"));
  CHECK(lists(result, "/shop/util/double_it", "body_changed"));
  CHECK(lists(result, "/shop/ratio", "signature_changed"));
  CHECK(lists(result, "/shop/tick", "effects_changed"));
  // A caller that was not edited, whose callee now prints, is no louder than reinstantiated; so is a template with one
  // more instance.
  CHECK(lists(result, "/shop/run", "reinstantiated"));
  CHECK(lists(result, "/shop/larger", "reinstantiated"));
  CHECK(lists(result, "/main", "body_changed"));
  // Added and removed definitions are listed.
  CHECK(lists(result, "/shop/fresh", "added"));
  CHECK(lists(result, "/shop/dropped", "removed"));
  // No outline has contracts yet, so no class is contract_changed.
  CHECK(result.find("\"contract_changed\":0") != std::string::npos);
}

TEST_CASE("changes gives a namespace the loudest class of its children and names the child") {
  const std::string base = outlineOf("base.prime", "base_ns.outline.json");
  const std::string current = outlineOf("current.prime", "current_ns.outline.json");
  const std::string result = changesOnVm({{base, current}})[0];
  // util holds one edited body and one respelling: the edited one makes the class.
  CHECK(lists(result, "/shop/util", "body_changed", "/shop/util/double_it"));
  // shop holds a removed definition, the loudest class.
  CHECK(lists(result, "/shop", "removed", "/shop/dropped"));
  // Counts: one per class, removed definitions included.
  // (the namespace that lost a child counts as removed too).
  CHECK(result.find("\"removed\":2") != std::string::npos);
  CHECK(result.find("\"added\":1") != std::string::npos);
}

TEST_CASE("changes finds nothing in an outline compared with itself") {
  const std::string todoWeb = Fixtures + "outline/todo_web.outline.json";
  const std::string chain = Fixtures + "outline/chain.outline.json";
  const auto results = changesOnVm({{todoWeb, todoWeb}, {chain, chain}});
  for (const std::string &result : results) {
    CHECK(result.find("\"class\":\"unchanged\"") != std::string::npos);
    for (const char *loud : {"body_changed", "signature_changed", "effects_changed", "contract_changed"}) {
      CHECK(result.find(std::string("\"class\":\"") + loud + "\"") == std::string::npos);
    }
    CHECK(result.find("\"class\":\"added\"") == std::string::npos);
    CHECK(result.find("\"class\":\"removed\"") == std::string::npos);
    CHECK(result.find("\"class\":\"reinstantiated\"") == std::string::npos);
  }
}

TEST_CASE("changes gives each class from the member that differs") {
  const std::string base = writeScratch("base.json", outlineText({Fn{}}));
  const std::string signature = writeScratch("signature.json", outlineText({Fn{.signature = "s2"}}));
  const std::string body = writeScratch("body.json", outlineText({Fn{.body = "b2"}}));
  // An inferred effect that moved with an unchanged text: only reinstantiated.
  const std::string inferredOnly = writeScratch("inferred_only.json", outlineText({Fn{.inferred = "[\"io_out\"]"}}));
  // A declared effect that moved (the default set is not an empty list).
  const std::string declared = writeScratch("declared.json", outlineText({Fn{.declared = "null"}}));
  // An inferred effect that moved with an edited body.
  const std::string inferredEdited =
      writeScratch("inferred_edited.json", outlineText({Fn{.body = "b2", .inferred = "[\"io_out\"]"}}));
  const std::string instances = writeScratch("instances.json", outlineText({Fn{.instances = 1}}));
  const auto r = changesOnVm({{base, base},
                              {base, signature},
                              {base, body},
                              {base, inferredOnly},
                              {base, declared},
                              {base, inferredEdited},
                              {base, instances}});
  CHECK(lists(r[0], "/a", "unchanged"));
  CHECK(lists(r[1], "/a", "signature_changed"));
  CHECK(lists(r[2], "/a", "body_changed"));
  CHECK(lists(r[3], "/a", "reinstantiated"));
  CHECK(lists(r[4], "/a", "effects_changed"));
  CHECK(lists(r[5], "/a", "effects_changed"));
  CHECK(lists(r[6], "/a", "reinstantiated"));
}

TEST_CASE("changes gives contract_changed only when an outline carries contracts") {
  const std::string none = writeScratch("contracts_none.json", outlineText({Fn{}}));
  const std::string empty = writeScratch("contracts_empty.json", outlineText({Fn{.contracts = "[]"}}));
  const std::string require = writeScratch(
      "contracts_require.json", outlineText({Fn{.contracts = "[{\"kind\": \"require\", \"text\": \"x > 0\"}]"}}));
  const std::string ensure = writeScratch(
      "contracts_ensure.json", outlineText({Fn{.contracts = "[{\"kind\": \"ensure\", \"text\": \"x > 0\"}]"}}));
  const auto r = changesOnVm({{none, empty}, {none, require}, {require, ensure}, {require, require}});
  CHECK(lists(r[0], "/a", "unchanged"));
  CHECK(lists(r[1], "/a", "contract_changed"));
  CHECK(lists(r[2], "/a", "contract_changed"));
  CHECK(lists(r[3], "/a", "unchanged"));
}

TEST_CASE("changes refuses outlines it cannot compare") {
  const std::string good = writeScratch("good.json", outlineText({Fn{}}));
  const std::string other = writeScratch("other_scheme.json", outlineText({Fn{.scheme = "canonical-ast-2"}}));
  const std::string broken = writeScratch("broken.json", "{\"outlineVersion\": 1, ");
  const auto r = changesOnVm({{good, other}, {broken, good}, {good, broken}});
  CHECK(r[0].find("\"problem\":\"the outlines use different hash schemes\"") != std::string::npos);
  CHECK(r[0].find("definitions") == std::string::npos);
  CHECK(r[1].find("\"problem\":\"the base is not an outline of version 1\"") != std::string::npos);
  CHECK(r[2].find("\"problem\":\"the current outline is not an outline of version 1\"") != std::string::npos);
}

TEST_SUITE_END();
