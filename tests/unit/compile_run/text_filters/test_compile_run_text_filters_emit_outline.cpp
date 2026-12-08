// `primec --emit=outline` (docs/spec/integration-and-tooling.md, Program Outline): the JSON outline of a program.
// The goldens live in tests/fixtures/outline/; run the shard with PRIMESTRUCT_UPDATE_OUTLINE_GOLDENS=1 to rewrite them
// and read the diff.
#include "test_compile_run_text_filters_helpers.h"

#include <cstdlib>
#include <regex>

TEST_SUITE_BEGIN("primestruct.compile.run.text_filters");

namespace {

struct OutlineRun {
  int exitCode = 0;
  std::string out;
  std::string err;
};

std::filesystem::path repoRoot() {
  return std::filesystem::current_path().parent_path();
}

std::filesystem::path fixturePath(const std::string &name) {
  return repoRoot() / "tests" / "fixtures" / "outline" / name;
}

// Runs `primec --emit=outline <extra> <source>` from the directory of `source`, so file names in the output are
// relative to it.
OutlineRun
runOutline(const std::filesystem::path &source, const std::string &extra, const std::string &tag) {
  const std::string outPath = (testScratchPath("") / ("outline_" + tag + "_out.txt")).string();
  const std::string errPath = (testScratchPath("") / ("outline_" + tag + "_err.txt")).string();
  const std::string primec = (std::filesystem::current_path() / "primec").string();
  OutlineRun run;
  run.exitCode = runCommand("cd " + quoteShellArg(source.parent_path().string()) + " && " +
                            quoteShellArg(primec) + " --emit=outline " + extra + " " +
                            quoteShellArg(source.string()) + " > " + quoteShellArg(outPath) +
                            " 2> " + quoteShellArg(errPath));
  run.out = readFile(outPath);
  run.err = readFile(errPath);
  return run;
}

// Compares `actual` with the golden file; with PRIMESTRUCT_UPDATE_OUTLINE_GOLDENS set it writes the golden instead.
bool matchesGolden(const std::string &actual, const std::string &goldenName) {
  const std::filesystem::path golden = fixturePath(goldenName);
  if (std::getenv("PRIMESTRUCT_UPDATE_OUTLINE_GOLDENS") != nullptr) {
    std::ofstream file(golden, std::ios::binary);
    file << actual;
    return true;
  }
  const std::string expected = readFile(golden.string());
  if (expected == actual) {
    return true;
  }
  // The first line that differs, so a failure in the gate can be read without rerunning it.
  size_t line = 1;
  size_t at = 0;
  while (at < expected.size() && at < actual.size() && expected[at] == actual[at]) {
    if (expected[at] == '\n') {
      ++line;
    }
    ++at;
  }
  const auto lineAround = [at](const std::string &text) {
    const size_t start = text.rfind('\n', at == 0 ? 0 : at - 1);
    const size_t from = start == std::string::npos ? 0 : start + 1;
    const size_t end = text.find('\n', from);
    return text.substr(from, end == std::string::npos ? std::string::npos : end - from);
  };
  MESSAGE(goldenName << " differs at line " << line << " (" << expected.size()
                     << " bytes expected, " << actual.size() << " written)\nexpected: "
                     << lineAround(expected) << "\nwritten:  " << lineAround(actual));
  return false;
}

// The `source` objects of the entries of `outline` written for `file`: {line, column, endLine, endColumn}.
std::vector<std::vector<int>> sourceSpans(const std::string &outline, const std::string &file) {
  const std::regex span("\"file\": \"" + file +
                        "\", \"line\": ([0-9]+), \"column\": ([0-9]+), \"endLine\": ([0-9]+), "
                        "\"endColumn\": ([0-9]+)\\}");
  std::vector<std::vector<int>> spans;
  for (auto it = std::sregex_iterator(outline.begin(), outline.end(), span);
       it != std::sregex_iterator();
       ++it) {
    spans.push_back(
        {std::stoi((*it)[1]), std::stoi((*it)[2]), std::stoi((*it)[3]), std::stoi((*it)[4])});
  }
  return spans;
}

// The character at a 1-based line and column of `text`, or 0 when there is none.
char charAt(const std::string &text, int line, int column) {
  std::istringstream lines(text);
  std::string current;
  for (int at = 1; std::getline(lines, current); ++at) {
    if (at == line) {
      return column >= 1 && static_cast<size_t>(column) <= current.size() ? current[column - 1]
                                                                          : '\0';
    }
  }
  return '\0';
}

} // namespace

TEST_CASE("emit-outline of a program with namespaces, summaries and a struct matches the golden") {
  const OutlineRun run = runOutline(fixturePath("shapes.prime"), "", "shapes");
  CHECK(run.exitCode == 0);
  CHECK(run.err.empty());
  CHECK(run.out.find("\"outlineVersion\": 1") != std::string::npos);
  CHECK(matchesGolden(run.out, "shapes.outline.json"));
}

TEST_CASE(
    "emit-outline of a net_io call chain matches the golden and carries the effect up the chain") {
  const OutlineRun run = runOutline(fixturePath("chain.prime"), "", "chain");
  CHECK(run.exitCode == 0);
  CHECK(run.err.empty());
  CHECK(run.out.find("\"net_io\"") != std::string::npos);
  CHECK(matchesGolden(run.out, "chain.outline.json"));
}

TEST_CASE("emit-outline of examples/apps/todo_web matches the golden") {
  const OutlineRun run =
      runOutline(repoRoot() / "examples" / "apps" / "todo_web" / "main.prime", "", "todo_web");
  CHECK(run.exitCode == 0);
  CHECK(run.err.empty());
  CHECK(matchesGolden(run.out, "todo_web.outline.json"));
}

// A generic is listed as written: one that nothing instantiates (`/identity`, the struct `/Box` and its method) and one
// with two instances (`/larger`), which reports the count and not the types of its first instance.
TEST_CASE("emit-outline of generic definitions matches the golden") {
  const OutlineRun run = runOutline(fixturePath("generics.prime"), "", "generics");
  CHECK(run.exitCode == 0);
  CHECK(run.err.empty());
  CHECK(run.out.find("\"path\": \"/identity\"") != std::string::npos);
  CHECK(run.out.find("\"path\": \"/Box/get\"") != std::string::npos);
  CHECK(run.out.find("{\"parameters\": [\"[T] first\", \"[T] second\"], \"returns\": \"T\"}") !=
        std::string::npos);
  CHECK(run.out.find("\"instances\": 2,\n      \"templateParameters\": [\"T\"]") !=
        std::string::npos);
  CHECK(matchesGolden(run.out, "generics.outline.json"));
}

TEST_CASE(
    "emit-outline gives no instance types and no template parameters to what is not generic") {
  const OutlineRun run = runOutline(fixturePath("generics.prime"), "", "generics_plain");
  CHECK(run.exitCode == 0);
  CHECK(run.out.find("[f32] first") == std::string::npos);
  CHECK(run.out.find("[i32] first") == std::string::npos);
  const size_t mainEntry = run.out.find("\"path\": \"/main\"");
  REQUIRE(mainEntry != std::string::npos);
  CHECK(run.out.find("\"templateParameters\": []", mainEntry) != std::string::npos);
}

// Every definition written in shapes.prime, the namespaces included, ends at the `}` that closes it; a template
// instance ends where its template does.
TEST_CASE("emit-outline gives every definition the end of its body") {
  const std::string source = readFile(fixturePath("shapes.prime").string());
  const OutlineRun run = runOutline(fixturePath("shapes.prime"), "", "ends");
  CHECK(run.exitCode == 0);
  const std::vector<std::vector<int>> spans = sourceSpans(run.out, "shapes.prime");
  // The Equal and NotEqual helpers the compiler writes for the enum have no `}` of their own.
  CHECK(spans.size() == 11);
  size_t ended = 0;
  for (const std::vector<int> &span : spans) {
    if (span[2] == 0) {
      CHECK(span[3] == 0);
      continue;
    }
    ++ended;
    CHECK(span[2] > span[0]);
    CHECK(charAt(source, span[2], span[3]) == '}');
  }
  CHECK(ended == 9);
  CHECK(run.out.find("\"path\": \"/geometry\"") != std::string::npos);
  CHECK(run.out.find("\"line\": 3, \"column\": 1, \"endLine\": 38, \"endColumn\": 1}") !=
        std::string::npos);
  const OutlineRun generics = runOutline(fixturePath("generics.prime"), "", "ends_generics");
  CHECK(generics.out.find("\"line\": 9, \"column\": 1, \"endLine\": 14, \"endColumn\": 1}") !=
        std::string::npos);
}

// A `}` inside a string or a nested block is not the end of the definition.
TEST_CASE("emit-outline does not end a definition at a brace inside it") {
  const std::string source =
      writeTemp("outline_braces.prime",
                "[public effects(io_out)]\nshow([i32] count) {\n"
                "  print_line(\"}\")\n  if(count > 0) {\n    print_line(\"{\")\n  }\n}\n");
  const OutlineRun run = runOutline(source, "", "braces");
  CHECK(run.exitCode == 0);
  CHECK(run.out.find("\"line\": 2, \"column\": 1, \"endLine\": 7, \"endColumn\": 1}") !=
        std::string::npos);
  CHECK(run.out.find("\"endLine\": 3,") == std::string::npos);
  CHECK(run.out.find("\"endLine\": 6,") == std::string::npos);
}

TEST_CASE("emit-outline printed twice is byte-identical") {
  const OutlineRun first = runOutline(fixturePath("shapes.prime"), "", "twice_a");
  const OutlineRun second = runOutline(fixturePath("shapes.prime"), "", "twice_b");
  CHECK(first.exitCode == 0);
  CHECK(first.out.size() > 100);
  CHECK(first.out == second.out);
}

TEST_CASE("emit-outline is identical for 1, 2, 4 and 8 definition workers") {
  const OutlineRun reference = runOutline(fixturePath("chain.prime"), "", "workers_ref");
  CHECK(reference.exitCode == 0);
  for (const char *workers : {"1", "2", "4", "8"}) {
    const OutlineRun run =
        runOutline(fixturePath("chain.prime"),
                   std::string("--benchmark-semantic-definition-validation-workers ") + workers,
                   std::string("workers_") + workers);
    CHECK(run.exitCode == 0);
    CHECK(run.out == reference.out);
  }
}

TEST_CASE("emit-outline leaves the stdlib out unless it is reached or asked for") {
  const OutlineRun reached = runOutline(fixturePath("chain.prime"), "", "stdlib_reached");
  const OutlineRun all = runOutline(fixturePath("chain.prime"), "--outline-stdlib", "stdlib_all");
  CHECK(reached.exitCode == 0);
  CHECK(all.exitCode == 0);
  CHECK(all.out.size() >= reached.out.size());
  CHECK(reached.out.find("\"unit\": \"primary\"") != std::string::npos);
}

TEST_CASE("emit-outline of a module without an entry point leaves the entry stub out") {
  const std::string source =
      writeTemp("outline_module.prime",
                "[public return<i32> summary(\"Adds one.\")]\nadd_one([i32] a) {\n"
                "  return(a + 1i32)\n}\n");
  const OutlineRun run = runOutline(source, "", "module");
  CHECK(run.exitCode == 0);
  CHECK(run.out.find("\"path\": \"/add_one\"") != std::string::npos);
  CHECK(run.out.find("\"summary\": \"Adds one.\"") != std::string::npos);
  CHECK(run.out.find("\"path\": \"/main\"") == std::string::npos);
}

TEST_CASE("emit-outline of a program that does not validate prints a diagnostic and no outline") {
  const std::string source = writeTemp(
      "outline_invalid.prime", "[return<int>]\nmain() {\n  return(missing_function())\n}\n");
  const OutlineRun run = runOutline(source, "", "invalid");
  CHECK(run.exitCode == 2);
  CHECK(run.out.empty());
  CHECK(run.err.find("missing_function") != std::string::npos);
}

TEST_SUITE_END();
