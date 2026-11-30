#include "third_party/doctest.h"

#include "test_semantics_helpers.h"

#include "primec/semantics/SemanticsBenchmark.h"
#include "primec/testing/EffectInference.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

// Effect inference: the demands and call edges the validator records become one effect set per definition
// (analysis only, no diagnostic reads it). The graph cases use `inferEffects` alone; the program cases read
// `Program::inferredEffects` after validation.

TEST_SUITE_BEGIN("primestruct.semantics.effect_inference");

namespace {

using primec::semantics::EffectDemandGraph;
using Effects = std::set<std::string>;

Effects inferred(const EffectDemandGraph &graph, const std::string &path) {
  const auto all = primec::semantics::inferEffects(graph);
  const auto found = all.find(path);
  REQUIRE(found != all.end());
  return found->second;
}

primec::Program validated(const std::string &source) {
  std::string error;
  primec::Program program;
  REQUIRE(validateProgramCapturingProgram(source, "/main", error, program));
  CHECK(error.empty());
  return program;
}

Effects inferredIn(const primec::Program &program, const std::string &path) {
  const auto found = program.inferredEffects.find(path);
  REQUIRE(found != program.inferredEffects.end());
  return Effects(found->second.begin(), found->second.end());
}

// A program whose definitions call each other across what the workers split: `writer_N` prints, `maker_N` allocates,
// `middle_N` calls one of each family, `top_N` calls two middles, and `quiet_N` declares `effects(none)`. None of the
// others declares `[effects]`, so their inferred sets come from the demands the workers record, not from a declaration.
std::string buildCrossDefinitionChains(std::size_t count) {
  std::string source;
  for (std::size_t i = 0; i < count; ++i) {
    const std::string n = std::to_string(i);
    source += "[return<void>]\nwriter_" + n + "() {\n  print_line(\"w" + n + "\"utf8)\n}\n\n";
    source += "[return<i32>]\nmaker_" + n + "() {\n  [vector<i32>] values{vector<i32>(" + n +
              "i32)}\n  return(values.count())\n}\n\n";
    source += "[return<i32>]\nmiddle_" + n + "() {\n  writer_" + n + "()\n  return(maker_" +
              std::to_string((i + 1) % count) + "())\n}\n\n";
    source += "[return<i32>]\ntop_" + n + "() {\n  middle_" + n + "()\n  return(middle_" +
              std::to_string((i + 3) % count) + "())\n}\n\n";
    source += "[return<i32> effects(none)]\nquiet_" + n + "() {\n  return(plus(" + n +
              "i32, 1i32))\n}\n\n";
  }
  source += "[return<i32>]\nmain() {\n  [i32 mut] total{0i32}\n";
  for (std::size_t i = 0; i < count; ++i) {
    source += "  assign(total, plus(total, top_" + std::to_string(i) + "()))\n";
    source += "  assign(total, plus(total, quiet_" + std::to_string(i) + "()))\n";
  }
  source += "  return(total)\n}\n";
  return source;
}

std::map<std::string, Effects> inferredWithWorkers(const std::string &source,
                                                   uint32_t workerCount) {
  primec::Program program = parseProgram(source);
  std::string error;
  primec::SemanticValidationBenchmarkConfig benchmarkConfig;
  benchmarkConfig.definitionValidationWorkerCount = workerCount;
  const std::vector<std::string> defaults = {"io_out", "io_err", "heap_alloc"};
  const bool ok = primec::validateSemanticsForBenchmark(program,
                                                        "/main",
                                                        error,
                                                        defaults,
                                                        defaults,
                                                        {},
                                                        nullptr,
                                                        false,
                                                        nullptr,
                                                        nullptr,
                                                        benchmarkConfig);
  INFO(error);
  REQUIRE(ok);
  std::map<std::string, Effects> result;
  for (const auto &[path, effects] : program.inferredEffects) {
    result[path] = Effects(effects.begin(), effects.end());
  }
  return result;
}

} // namespace

TEST_CASE("a chain passes the demand of its end to every caller") {
  EffectDemandGraph graph;
  graph.addCall("/a", "/b");
  graph.addCall("/b", "/c");
  graph.addDemand("/c", "io_out");
  graph.addDemand("/b", "heap_alloc");
  CHECK(inferred(graph, "/c") == Effects{"io_out"});
  CHECK(inferred(graph, "/b") == Effects{"heap_alloc", "io_out"});
  CHECK(inferred(graph, "/a") == Effects{"heap_alloc", "io_out"});
}

TEST_CASE("a diamond joins the demands of both sides") {
  EffectDemandGraph graph;
  graph.addCall("/top", "/left");
  graph.addCall("/top", "/right");
  graph.addCall("/left", "/bottom");
  graph.addCall("/right", "/bottom");
  graph.addDemand("/left", "io_out");
  graph.addDemand("/right", "file_read");
  graph.addDemand("/bottom", "task");
  CHECK(inferred(graph, "/left") == Effects{"io_out", "task"});
  CHECK(inferred(graph, "/right") == Effects{"file_read", "task"});
  CHECK(inferred(graph, "/top") == Effects{"file_read", "io_out", "task"});
  CHECK(inferred(graph, "/bottom") == Effects{"task"});
}

TEST_CASE("direct recursion keeps its own demand and ends") {
  EffectDemandGraph graph;
  graph.addCall("/loop", "/loop");
  graph.addDemand("/loop", "io_out");
  graph.addCall("/entry", "/loop");
  CHECK(inferred(graph, "/loop") == Effects{"io_out"});
  CHECK(inferred(graph, "/entry") == Effects{"io_out"});
}

TEST_CASE("mutual recursion gives each member the demands of the cycle") {
  EffectDemandGraph graph;
  graph.addCall("/ping", "/pong");
  graph.addCall("/pong", "/ping");
  graph.addDemand("/ping", "io_out");
  graph.addDemand("/pong", "net_io");
  graph.addCall("/user", "/pong");
  CHECK(inferred(graph, "/ping") == Effects{"io_out", "net_io"});
  CHECK(inferred(graph, "/pong") == Effects{"io_out", "net_io"});
  CHECK(inferred(graph, "/user") == Effects{"io_out", "net_io"});
}

TEST_CASE("an explicit declaration answers its declared set and cuts the chain") {
  EffectDemandGraph graph;
  graph.addCall("/outer", "/declared");
  graph.addCall("/declared", "/inner");
  graph.addDemand("/inner", "io_out");
  graph.addDemand("/declared", "heap_alloc");
  graph.setDeclared("/declared", Effects{"heap_alloc"});
  CHECK(inferred(graph, "/inner") == Effects{"io_out"});
  CHECK(inferred(graph, "/declared") == Effects{"heap_alloc"});
  CHECK(inferred(graph, "/outer") == Effects{"heap_alloc"});

  EffectDemandGraph none;
  none.addCall("/outer", "/pure");
  none.addCall("/pure", "/inner");
  none.addDemand("/inner", "io_out");
  none.setDeclared("/pure", Effects{});
  CHECK(inferred(none, "/outer").empty());
}

TEST_CASE("a callee outside the graph demands nothing and merge joins graphs") {
  EffectDemandGraph left;
  left.addCall("/a", "/external");
  EffectDemandGraph right;
  right.addDemand("/a", "io_out");
  left.merge(right);
  CHECK(inferred(left, "/a") == Effects{"io_out"});
}

TEST_CASE("a print_line helper infers io_out through its callers") {
  const std::string source = "import /std/text/view/*\n"
                             "\n"
                             "[return<void>]\n"
                             "shout() {\n"
                             "  print_line(\"hi\")\n"
                             "}\n"
                             "\n"
                             "[return<void>]\n"
                             "twice() {\n"
                             "  shout()\n"
                             "  shout()\n"
                             "}\n"
                             "\n"
                             "[return<int>]\n"
                             "quiet() {\n"
                             "  return(1i32)\n"
                             "}\n"
                             "\n"
                             "[return<int>]\n"
                             "main() {\n"
                             "  twice()\n"
                             "  return(quiet())\n"
                             "}\n";
  const primec::Program program = validated(source);
  CHECK(inferredIn(program, "/shout") == Effects{"io_out"});
  CHECK(inferredIn(program, "/twice") == Effects{"io_out"});
  CHECK(inferredIn(program, "/main") == Effects{"io_out"});
  const auto quiet = program.inferredEffects.find("/quiet");
  CHECK((quiet == program.inferredEffects.end() || quiet->second.empty()));
}

TEST_CASE("a helper that calls net listen infers net_io") {
  const std::string source = "import /std/net/*\n"
                             "\n"
                             "[return<int> effects(net_io)]\n"
                             "open_server() {\n"
                             "  return(listen(0i32, 4i32))\n"
                             "}\n"
                             "\n"
                             "[return<int> effects(net_io)]\n"
                             "main() {\n"
                             "  return(open_server())\n"
                             "}\n";
  const primec::Program program = validated(source);
  CHECK(inferredIn(program, "/open_server") == Effects{"net_io"});
  CHECK(inferredIn(program, "/std/net/listen") == Effects{"net_io"});
}

TEST_CASE("stdlib definitions with effects(none) infer the empty set and alloc demands propagate") {
  const std::string source = "import /std/text/view/*\n"
                             "import /std/collections/*\n"
                             "\n"
                             "[return<int> effects(heap_alloc)]\n"
                             "main() {\n"
                             "  [Vector<i32>] values{vector<i32>(1i32)}\n"
                             "  [StringView] view{\"abc\"utf8}\n"
                             "  return(values.count() + view.count())\n"
                             "}\n";
  const primec::Program program = validated(source);
  auto byPrefix = [&](const std::string &prefix) {
    for (const auto &[path, effects] : program.inferredEffects) {
      if (path.rfind(prefix, 0) == 0) {
        return Effects(effects.begin(), effects.end());
      }
    }
    FAIL("no inferred definition starts with " << prefix);
    return Effects{};
  };
  CHECK(byPrefix("/std/text/view/StringView/count").empty());
  CHECK(byPrefix("/std/collections/vector/vectorCheckShape").empty());
  CHECK(byPrefix("/std/collections/vector/vectorAllocStorage") == Effects{"heap_alloc"});
  CHECK(byPrefix("/main") == Effects{"heap_alloc"});
}

TEST_CASE("inferred effects match the single-worker result with 2, 4 and 8 definition workers") {
  const std::string source = buildCrossDefinitionChains(24);
  const auto single = inferredWithWorkers(source, 1);
  // The chains are not empty: the single-worker run must see what the workers have to merge.
  REQUIRE(single.count("/top_5") == 1);
  CHECK(single.at("/writer_5") == Effects{"io_out"});
  CHECK(single.at("/maker_5") == Effects{"heap_alloc"});
  CHECK(single.at("/middle_5") == Effects{"heap_alloc", "io_out"});
  CHECK(single.at("/top_5") == Effects{"heap_alloc", "io_out"});
  CHECK(single.at("/main") == Effects{"heap_alloc", "io_out"});
  for (const uint32_t workers : {2u, 4u, 8u}) {
    CAPTURE(workers);
    const auto parallel = inferredWithWorkers(source, workers);
    CHECK(parallel == single);
  }
}

TEST_SUITE_END();
