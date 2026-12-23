// `primec --emit=outline` (docs/spec/integration-and-tooling.md, Program Outline): the JSON outline of a program.
// The goldens live in tests/fixtures/outline/; run the shard with PRIMESTRUCT_UPDATE_OUTLINE_GOLDENS=1 to rewrite them
// and read the diff.
#include "test_compile_run_text_filters_helpers.h"

#include "tests/support/DumpNormalization.h"

#include <cstdlib>
#include <map>
#include <regex>
#include <utility>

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

// The size and modification time of every file an outline golden depends on: the stdlib, the program's folder and the
// goldens. The outline is the same for the same files (any allocator pressure, any run), but it embeds the line of
// every stdlib definition it reaches, so a checkout that changes under a running gate (a rebase, or a branch switched
// in the worktree to make a commit) changes it. A golden test takes this before and after its run and names that cause
// instead of reporting a different outline.
std::map<std::string, std::pair<uintmax_t, std::filesystem::file_time_type>>
outlineInputsState(const std::filesystem::path &programDir) {
  std::map<std::string, std::pair<uintmax_t, std::filesystem::file_time_type>> state;
  for (const std::filesystem::path &root :
       {repoRoot() / "stdlib", programDir, repoRoot() / "tests" / "fixtures" / "outline"}) {
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(root, ec), end; !ec && it != end;
         it.increment(ec)) {
      if (!it->is_regular_file(ec)) {
        continue;
      }
      state[it->path().string()] = {it->file_size(ec), it->last_write_time(ec)};
    }
  }
  return state;
}

// True when the inputs are as they were; otherwise reports the first file that changed.
bool outlineInputsUnchanged(
    const std::map<std::string, std::pair<uintmax_t, std::filesystem::file_time_type>> &before,
    const std::map<std::string, std::pair<uintmax_t, std::filesystem::file_time_type>> &after) {
  if (before == after) {
    return true;
  }
  auto changed = before.begin();
  auto now = after.begin();
  while (changed != before.end() && now != after.end() && *changed == *now) {
    ++changed;
    ++now;
  }
  const std::string file = changed != before.end() ? changed->first : now->first;
  MESSAGE("the checkout changed while the outline ran ("
          << file << "): the run is void, not a different outline");
  return false;
}

// Runs the outline of `source` and compares it with `goldenName`, checking that its inputs did not change meanwhile.
OutlineRun checkOutlineGolden(const std::filesystem::path &source,
                              const std::string &tag,
                              const std::string &goldenName) {
  const auto before = outlineInputsState(source.parent_path());
  const OutlineRun run = runOutline(source, "", tag);
  REQUIRE(outlineInputsUnchanged(before, outlineInputsState(source.parent_path())));
  CHECK(run.exitCode == 0);
  CHECK(run.err.empty());
  CHECK(matchesGolden(run.out, goldenName));
  return run;
}

// The `hash` key (`signature`, `body`, `whole` or `scheme`) of the entry of `path` in `outline`; empty when the entry
// has none.
std::string hashOf(const std::string &outline, const std::string &path, const std::string &key) {
  const size_t entry = outline.find("\"path\": \"" + path + "\"");
  if (entry == std::string::npos) {
    return {};
  }
  const size_t hash = outline.find("\"hash\": ", entry);
  const size_t end = outline.find("\n    }", entry);
  if (hash == std::string::npos || hash > end) {
    return {};
  }
  const size_t at = outline.find("\"" + key + "\": \"", hash);
  if (at == std::string::npos || at > end) {
    return {};
  }
  const size_t from = at + key.size() + 5;
  return outline.substr(from, outline.find('"', from) - from);
}

// The `purity` and `purityCause` values of the entry of `path` in `outline` as `level cause` (`level` alone when the
// cause is null); empty when there is no such entry.
std::string purityOf(const std::string &outline, const std::string &path) {
  const size_t entry = outline.find("\"path\": \"" + path + "\"");
  const size_t end = outline.find("\n    }", entry);
  const size_t at = outline.find("\"purity\": \"", entry);
  if (entry == std::string::npos || at == std::string::npos || at > end) {
    return {};
  }
  const size_t from = at + 11;
  std::string result = outline.substr(from, outline.find('"', from) - from);
  const size_t cause = outline.find("\"purityCause\": ", at);
  if (cause != std::string::npos && outline[cause + 15] == '"') {
    const size_t start = cause + 16;
    result += " " + outline.substr(start, outline.find('"', start) - start);
  }
  return result;
}

// An outline of `body` as the program's `/f`, written as one file.
std::string
outlineOfFunction(const std::string &tag, const std::string &signature, const std::string &body) {
  const std::string source = writeTemp("outline_hash_" + tag + ".prime",
                                       signature + "\nf([i32] a, [i32] b) {\n" + body +
                                           "\n}\n\n[return<int>]\nmain() {\n  return(0)\n}\n");
  const OutlineRun run = runOutline(source, "", "hash_" + tag);
  CHECK(run.exitCode == 0);
  return run.out;
}

} // namespace

TEST_CASE("emit-outline of a program with namespaces, summaries and a struct matches the golden") {
  const OutlineRun run =
      checkOutlineGolden(fixturePath("shapes.prime"), "shapes", "shapes.outline.json");
  CHECK(run.out.find("\"outlineVersion\": 1") != std::string::npos);
}

// The structure lens finds a duplicate by equal hashes: two functions that differ only in their name have the same
// signature and body hashes.
TEST_CASE("emit-outline of the structure fixture matches the golden and hashes two copies alike") {
  const OutlineRun run =
      checkOutlineGolden(fixturePath("structure.prime"), "structure", "structure.outline.json");
  REQUIRE(hashOf(run.out, "/tools/copy_a", "body").size() == 16);
  CHECK(hashOf(run.out, "/tools/copy_a", "body") == hashOf(run.out, "/tools/copy_b", "body"));
  CHECK(hashOf(run.out, "/tools/copy_a", "signature") ==
        hashOf(run.out, "/tools/copy_b", "signature"));
  CHECK(hashOf(run.out, "/tools/copy_a", "body") != hashOf(run.out, "/tools/used", "body"));
}

TEST_CASE(
    "emit-outline of a net_io call chain matches the golden and carries the effect up the chain") {
  const OutlineRun run =
      checkOutlineGolden(fixturePath("chain.prime"), "chain", "chain.outline.json");
  CHECK(run.out.find("\"net_io\"") != std::string::npos);
}

// One definition of each purity level and chains that inherit the worst level of what they call, with the callee that
// is responsible. A pure chain stays pure and has no cause.
TEST_CASE("emit-outline gives each definition its purity level and the definition responsible") {
  const OutlineRun run =
      checkOutlineGolden(fixturePath("purity.prime"), "purity", "purity.outline.json");
  CHECK(purityOf(run.out, "/double_it") == "pure");
  CHECK(purityOf(run.out, "/chain_pure") == "pure");
  CHECK(purityOf(run.out, "/count_items") == "allocates /count_items");
  CHECK(purityOf(run.out, "/chain_alloc") == "allocates /count_items");
  CHECK(purityOf(run.out, "/add_one") == "mutates_arguments /add_one");
  CHECK(purityOf(run.out, "/report") == "touches_world /report");
  CHECK(purityOf(run.out, "/chain_world") == "touches_world /report");
  CHECK(purityOf(run.out, "/main") == "touches_world /report");
}

// The negative side: a namespace that holds only pure definitions is pure, and a write to a local is not a write
// through a parameter.
TEST_CASE("emit-outline reports a namespace of pure definitions and a local write as pure") {
  const std::string source = writeTemp(
      "outline_purity_pure.prime",
      "namespace math {\n  [i32 effects(none)]\n  twice([i32] value) {\n    return(value * 2)\n  "
      "}\n\n"
      "  [i32 effects(none)]\n  counted([i32] value) {\n    [i32 mut] total{0}\n    total = total "
      "+ value\n"
      "    return(total)\n  }\n}\n\n[int effects(none)]\nmain() {\n  return(/math/twice(1))\n}\n");
  const OutlineRun run = runOutline(source, "", "purity_pure");
  CHECK(run.exitCode == 0);
  CHECK(purityOf(run.out, "/math") == "pure");
  CHECK(purityOf(run.out, "/math/counted") == "pure");
  CHECK(purityOf(run.out, "/main") == "pure");
}

// `[pure]` is published as `"pure": true`, and the definition has the same IR as the plain one: the transform is
// checked and then has no effect on lowering.
TEST_CASE("emit-outline publishes [pure] and the transform lowers to the same IR as the plain "
          "definition") {
  const std::string body =
      "{\n  return(value * 2)\n}\n\n[int]\nmain() {\n  return(double_it(2))\n}\n";
  const std::string plain =
      writeTemp("outline_pure_plain.prime", "[i32 effects(none)]\ndouble_it([i32] value) " + body);
  const std::string pure =
      writeTemp("outline_pure_marked.prime", "[pure i32]\ndouble_it([i32] value) " + body);
  const OutlineRun plainRun = runOutline(plain, "", "pure_plain");
  const OutlineRun pureRun = runOutline(pure, "", "pure_marked");
  REQUIRE(plainRun.exitCode == 0);
  REQUIRE(pureRun.exitCode == 0);
  const size_t plainEntry = plainRun.out.find("\"path\": \"/double_it\"");
  const size_t pureEntry = pureRun.out.find("\"path\": \"/double_it\"");
  REQUIRE(plainEntry != std::string::npos);
  REQUIRE(pureEntry != std::string::npos);
  CHECK(plainRun.out.find("\"pure\": false", plainEntry) <
        plainRun.out.find("\"path\"", plainEntry + 1));
  CHECK(pureRun.out.find("\"pure\": true", pureEntry) != std::string::npos);
  const std::string irPlain = (testScratchPath("") / "pure_ir_plain.txt").string();
  const std::string irPure = (testScratchPath("") / "pure_ir_marked.txt").string();
  const std::string primec = (std::filesystem::current_path() / "primec").string();
  CHECK(runCommand(quoteShellArg(primec) + " " + quoteShellArg(plain) + " --dump-stage ir > " +
                   quoteShellArg(irPlain)) == 0);
  CHECK(runCommand(quoteShellArg(primec) + " " + quoteShellArg(pure) + " --dump-stage ir > " +
                   quoteShellArg(irPure)) == 0);
  CHECK(primec::testing::stripDumpTimings(readFile(irPlain)) ==
        primec::testing::stripDumpTimings(readFile(irPure)));
  CHECK_FALSE(readFile(irPlain).empty());
}

TEST_CASE("emit-outline of apps/todo_web matches the golden") {
  checkOutlineGolden(
      repoRoot() / "apps" / "todo_web" / "main.prime", "todo_web", "todo_web.outline.json");
}

TEST_CASE("a file of an outline's program folder that changes during the run is reported") {
  const std::filesystem::path dir =
      std::filesystem::path(
          writeTemp("outline_inputs/main.prime", "[int]\nmain() {\n  return(0)\n}\n"))
          .parent_path();
  const auto before = outlineInputsState(dir);
  CHECK(outlineInputsUnchanged(before, outlineInputsState(dir)));
  writeTemp("outline_inputs/main.prime", "[int]\nmain() {\n  return(1)\n}\n\n");
  CHECK_FALSE(outlineInputsUnchanged(before, outlineInputsState(dir)));
}

// A generic is listed as written: one that nothing instantiates (`/identity`, the struct `/Box` and its method) and one
// with two instances (`/larger`), which reports the count and not the types of its first instance.
TEST_CASE("emit-outline of generic definitions matches the golden") {
  const OutlineRun run =
      checkOutlineGolden(fixturePath("generics.prime"), "generics", "generics.outline.json");
  CHECK(run.out.find("\"path\": \"/identity\"") != std::string::npos);
  CHECK(run.out.find("\"path\": \"/Box/get\"") != std::string::npos);
  CHECK(run.out.find("{\"parameters\": [\"[T] first\", \"[T] second\"], \"returns\": \"T\"}") !=
        std::string::npos);
  CHECK(run.out.find("\"instances\": 2,\n      \"templateParameters\": [\"T\"]") !=
        std::string::npos);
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

// The hash is a function of the canonical text: a respelling keeps it, a real change moves the part it changes.
TEST_CASE("emit-outline hashes agree for a respelling and differ for a change") {
  const std::string plain =
      outlineOfFunction("plain", "[return<i32> effects(none)]", "  return(a + b + 0)");
  const std::string respelled = outlineOfFunction(
      "respelled", "[return<i32> effects(none)]", "  return(plus(plus(a, b), 0i32))");
  REQUIRE(hashOf(plain, "/f", "whole").size() == 16);
  CHECK(hashOf(plain, "/f", "scheme") == "canonical-ast-1");
  CHECK(hashOf(respelled, "/f", "whole") == hashOf(plain, "/f", "whole"));
  CHECK(hashOf(respelled, "/f", "body") == hashOf(plain, "/f", "body"));
  CHECK(hashOf(respelled, "/f", "signature") == hashOf(plain, "/f", "signature"));

  // A different body moves the body hash only.
  const std::string otherBody =
      outlineOfFunction("body", "[return<i32> effects(none)]", "  return(a + b + 1)");
  CHECK(hashOf(otherBody, "/f", "body") != hashOf(plain, "/f", "body"));
  CHECK(hashOf(otherBody, "/f", "whole") != hashOf(plain, "/f", "whole"));
  CHECK(hashOf(otherBody, "/f", "signature") == hashOf(plain, "/f", "signature"));

  // A different effect set moves the signature hash only.
  const std::string otherEffects =
      outlineOfFunction("effects", "[return<i32> effects(io_out)]", "  return(a + b + 0)");
  CHECK(hashOf(otherEffects, "/f", "signature") != hashOf(plain, "/f", "signature"));
  CHECK(hashOf(otherEffects, "/f", "body") == hashOf(plain, "/f", "body"));
  CHECK(hashOf(otherEffects, "/f", "whole") != hashOf(plain, "/f", "whole"));

  // A summary documents the definition and does not change it.
  const std::string summarized = outlineOfFunction(
      "summary", "[return<i32> effects(none) summary(\"Adds.\")]", "  return(a + b + 0)");
  CHECK(hashOf(summarized, "/f", "whole") == hashOf(plain, "/f", "whole"));

  // A method call and the free call it resolves to are one canonical text.
  const std::string structSource =
      "[struct]\nS() {\n  [public i32] v{1}\n  [public return<i32> effects(none)]\n  get() {\n    "
      "return(this.v)\n  }\n}\n\n"
      "[return<int> effects(none)]\nmain() {\n  [S] x{S{[v] 4}}\n  return(";
  const auto outlineOfMain = [&](const std::string &tag, const std::string &call) {
    const OutlineRun run =
        runOutline(writeTemp("outline_hash_" + tag + ".prime", structSource + call + ")\n}\n"),
                   "",
                   "hash_" + tag);
    CHECK(run.exitCode == 0);
    return run.out;
  };
  const std::string asMethod = outlineOfMain("method", "x.get() + 0i32");
  const std::string asFree = outlineOfMain("free", "plus(/S/get(x), 0)");
  REQUIRE(hashOf(asMethod, "/main", "whole").size() == 16);
  CHECK(hashOf(asFree, "/main", "whole") == hashOf(asMethod, "/main", "whole"));
  CHECK(hashOf(outlineOfMain("method_other", "x.get() + 1"), "/main", "body") !=
        hashOf(asMethod, "/main", "body"));
}

// `require` and `ensure` predicates are listed as `contracts`, and they are part of the signature hash: a changed or
// added contract moves it and leaves the body hash alone.
TEST_CASE("emit-outline lists contracts and a contract change moves the signature hash") {
  const OutlineRun run =
      checkOutlineGolden(fixturePath("contracts.prime"), "contracts", "contracts.outline.json");
  CHECK(run.out.find(
            "\"contracts\": [{\"kind\": \"require\", \"text\": \"greater_than(n, 0i32)\"}, "
            "{\"kind\": \"ensure\", \"text\": \"greater_equal(result, 0i32)\"}, "
            "{\"kind\": \"ensure\", \"text\": \"less_equal(result, n)\"}]") != std::string::npos);
  CHECK(run.out.find("\"contracts\": []") != std::string::npos);

  const std::string none =
      outlineOfFunction("contract_none", "[return<i32> effects(none)]", "  return(a + b)");
  const std::string ensured = outlineOfFunction(
      "contract_ensure", "[return<i32> ensure(result > 0) effects(none)]", "  return(a + b)");
  const std::string changed = outlineOfFunction(
      "contract_changed", "[return<i32> ensure(result > 1) effects(none)]", "  return(a + b)");
  CHECK(hashOf(ensured, "/f", "signature") != hashOf(none, "/f", "signature"));
  CHECK(hashOf(changed, "/f", "signature") != hashOf(ensured, "/f", "signature"));
  CHECK(hashOf(changed, "/f", "body") == hashOf(none, "/f", "body"));
  CHECK(none.find("\"contracts\": []") != std::string::npos);
  CHECK(ensured.find(
            "\"contracts\": [{\"kind\": \"ensure\", \"text\": \"greater_than(result, 0i32)\"}]") !=
        std::string::npos);
}

// A return type the source leaves out is part of the signature, so a body that infers another type changes it.
TEST_CASE("emit-outline hashes follow an inferred return type, templates and namespaces") {
  const std::string inferredInt =
      outlineOfFunction("infer_int", "[effects(none)]", "  return(a + b)");
  const std::string inferredLong =
      outlineOfFunction("infer_long", "[effects(none)]", "  return(plus(a, b) + 1i64)");
  REQUIRE(hashOf(inferredInt, "/f", "signature").size() == 16);
  CHECK(hashOf(inferredLong, "/f", "signature") != hashOf(inferredInt, "/f", "signature"));

  // Every instance of a template reports the hashes of the template, and a namespace has none.
  const OutlineRun generics = runOutline(fixturePath("generics.prime"), "", "hash_generics");
  CHECK(generics.exitCode == 0);
  CHECK(hashOf(generics.out, "/larger", "whole").size() == 16);
  CHECK(hashOf(generics.out, "/identity", "whole").size() == 16);
  const OutlineRun shapes = runOutline(fixturePath("shapes.prime"), "", "hash_shapes");
  CHECK(shapes.out.find("\"path\": \"/geometry\"") != std::string::npos);
  CHECK(hashOf(shapes.out, "/geometry", "whole").empty());
  CHECK(hashOf(shapes.out, "/geometry/double_it", "whole").size() == 16);
  CHECK(hashOf(shapes.out, "/geometry/Point", "whole").size() == 16);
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

namespace {
std::string fieldOf(const std::string &outline, const std::string &path, const std::string &key) {
  const size_t entry = outline.find("\"path\": \"" + path + "\"");
  if (entry == std::string::npos) {
    return {};
  }
  const size_t end = outline.find("\n    }", entry);
  const size_t at = outline.find("\"" + key + "\": ", entry);
  if (at == std::string::npos || at > end) {
    return {};
  }
  const size_t from = at + key.size() + 4;
  if (outline[from] == '"') {
    return outline.substr(from + 1, outline.find('"', from + 1) - (from + 1));
  }
  const size_t stop = outline.find_first_of(",\n", from);
  return outline.substr(from, stop - from);
}
} // namespace

TEST_CASE("emit-outline publishes proof_status, vacuity_status and transitive trust_debt") {
  const std::string source = writeTemp(
      "outline_proof_debt.prime",
      "namespace verified {\n"
      "  [pure i32 prove require(x >= 0) ensure(result >= 0)]\n"
      "  clean_leaf([i32] x) {\n"
      "    return(x)\n"
      "  }\n"
      "  [pure i32 prove require(x >= 0) ensure(result >= 0)]\n"
      "  clean_caller([i32] x) {\n"
      "    return(clean_leaf(x))\n"
      "  }\n"
      "}\n"
      "namespace debt {\n"
      "  [pure i32]\n"
      "  unproved_leaf([i32] x) {\n"
      "    return(x)\n"
      "  }\n"
      "  [pure i32 prove require(x >= 0) ensure(result >= 0)]\n"
      "  assumed_leaf([i32] x) {\n"
      "    assume(\"trusted\", x >= 0)\n"
      "    return(x)\n"
      "  }\n"
      "  [pure i32 prove(bounded(8)) require(x >= 0) ensure(result >= 0)]\n"
      "  bounded_leaf([i32] x) {\n"
      "    return(x)\n"
      "  }\n"
      "  [pure i32 prove require(x >= 0) ensure(result >= 0)]\n"
      "  calls_unproved([i32] x) {\n"
      "    return(unproved_leaf(x))\n"
      "  }\n"
      "  [pure i32 prove require(x >= 0) ensure(result >= 0)]\n"
      "  calls_assumed([i32] x) {\n"
      "    return(assumed_leaf(x))\n"
      "  }\n"
      "  [pure i32 prove require(x >= 0) ensure(result >= 0)]\n"
      "  calls_bounded([i32] x) {\n"
      "    return(bounded_leaf(x))\n"
      "  }\n"
      "  [pure i32 prove]\n"
      "  cycle_a([i32] x) {\n"
      "    if(x <= 0) {\n"
      "      return(0)\n"
      "    }\n"
      "    return(cycle_b(x - 1))\n"
      "  }\n"
      "  [pure i32 prove]\n"
      "  cycle_b([i32] x) {\n"
      "    return(cycle_a(x - 1))\n"
      "  }\n"
      "}\n"
      "[test void effects(none)]\n"
      "prop_check([i32] x) {\n"
      "  assert(x == x)\n"
      "}\n"
      "[return<int>]\n"
      "main() {\n"
      "  return(/verified/clean_caller(1) + /debt/calls_unproved(1) + /debt/calls_assumed(1) + "
      "/debt/calls_bounded(1) + /debt/cycle_a(1))\n"
      "}\n");
  const OutlineRun run = runOutline(source, "", "proof_debt");
  REQUIRE(run.exitCode == 0);
  // Fully proved namespace: all children proved with 0 trust debt.
  CHECK(fieldOf(run.out, "/verified/clean_leaf", "proof_status") == "proved");
  CHECK(fieldOf(run.out, "/verified/clean_leaf", "vacuity_status") == "checked");
  CHECK(fieldOf(run.out, "/verified/clean_leaf", "trust_debt") == "0");
  CHECK(fieldOf(run.out, "/verified/clean_caller", "proof_status") == "proved");
  CHECK(fieldOf(run.out, "/verified/clean_caller", "trust_debt") == "0");
  CHECK(fieldOf(run.out, "/verified", "proof_status") == "proved");
  CHECK(fieldOf(run.out, "/verified", "vacuity_status") == "checked");
  CHECK(fieldOf(run.out, "/verified", "trust_debt") == "0");
  // Trust debt propagation from assume, bounded, and unproved callees.
  CHECK(fieldOf(run.out, "/debt/unproved_leaf", "proof_status") == "none");
  CHECK(fieldOf(run.out, "/debt/unproved_leaf", "trust_debt") == "0");
  CHECK(fieldOf(run.out, "/debt/assumed_leaf", "proof_status") == "proved");
  CHECK(fieldOf(run.out, "/debt/assumed_leaf", "trust_debt") == "1");
  CHECK(fieldOf(run.out, "/debt/bounded_leaf", "proof_status") == "bounded(8)");
  CHECK(fieldOf(run.out, "/debt/bounded_leaf", "trust_debt") == "1");
  CHECK(fieldOf(run.out, "/debt/calls_unproved", "proof_status") == "proved");
  CHECK(fieldOf(run.out, "/debt/calls_unproved", "trust_debt") == "1");
  CHECK(fieldOf(run.out, "/debt/calls_assumed", "proof_status") == "proved");
  CHECK(fieldOf(run.out, "/debt/calls_assumed", "trust_debt") == "1");
  CHECK(fieldOf(run.out, "/debt/calls_bounded", "proof_status") == "proved");
  CHECK(fieldOf(run.out, "/debt/calls_bounded", "trust_debt") == "1");
  // Cycle between proved functions terminates with 0 trust debt.
  CHECK(fieldOf(run.out, "/debt/cycle_a", "proof_status") == "proved");
  CHECK(fieldOf(run.out, "/debt/cycle_a", "trust_debt") == "0");
  CHECK(fieldOf(run.out, "/debt/cycle_b", "proof_status") == "proved");
  CHECK(fieldOf(run.out, "/debt/cycle_b", "trust_debt") == "0");
  // Namespace aggregates worst proof_status and sums trust_debt.
  CHECK(fieldOf(run.out, "/debt", "proof_status") == "none");
  CHECK(fieldOf(run.out, "/debt", "vacuity_status") == "checked");
  CHECK(fieldOf(run.out, "/debt", "trust_debt") == "5");
  // Parameterized [test] reports property_tested.
  CHECK(fieldOf(run.out, "/prop_check", "proof_status") == "property_tested");
}

TEST_SUITE_END();
