#include "test_compile_run_text_filters_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.text_filters");

TEST_CASE("primec collect-diagnostics emits stable multi-parse payload") {
  const std::string source = R"(
import bad
import /std/math
[return<int>]
main() {
  return(1i32)
}
)";
  const std::string srcPath = writeTemp("primec_collect_diagnostics_parse.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primec_collect_diagnostics_parse_err.json").string();

  const std::string cmd = "./primec " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1003\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"import path must be a slash path\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"import /std/math is not supported; use import /std/math/* or /std/math/<name>\"") !=
        std::string::npos);

  size_t parseCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1003\"", scan)) != std::string::npos) {
    ++parseCount;
    scan += 16;
  }
  CHECK(parseCount == 2);

  const size_t firstMessage = diagnostics.find("\"message\":\"import path must be a slash path\"");
  const size_t secondMessage = diagnostics.find(
      "\"message\":\"import /std/math is not supported; use import /std/math/* or /std/math/<name>\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
}

TEST_CASE("primevm collect-diagnostics emits stable multi-parse payload") {
  const std::string source = R"(
import bad
import /std/math
[return<int>]
main() {
  return(1i32)
}
)";
  const std::string srcPath = writeTemp("primevm_collect_diagnostics_parse.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primevm_collect_diagnostics_parse_err.json").string();

  const std::string cmd = "./primevm " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1003\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"import path must be a slash path\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"import /std/math is not supported; use import /std/math/* or /std/math/<name>\"") !=
        std::string::npos);

  size_t parseCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1003\"", scan)) != std::string::npos) {
    ++parseCount;
    scan += 16;
  }
  CHECK(parseCount == 2);

  const size_t firstMessage = diagnostics.find("\"message\":\"import path must be a slash path\"");
  const size_t secondMessage = diagnostics.find(
      "\"message\":\"import /std/math is not supported; use import /std/math/* or /std/math/<name>\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
}

TEST_CASE("primec reports import of the bare /std root with a position") {
  const std::string source = R"(import /std/*
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primec_import_std_root.prime", source);
  const std::string errPath = (testScratchPath("") / "primec_import_std_root_err.txt").string();
  for (const char *emit : {"vm", "native"}) {
    const std::string outPath = (testScratchPath("") / "primec_import_std_root_out").string();
    const std::string cmd = std::string("./primec --emit=") + emit + " " + quoteShellArg(srcPath) +
                            " --entry /main -o " + quoteShellArg(outPath) + " 2> " +
                            quoteShellArg(errPath);
    CHECK(runCommand(cmd) == 2);
    const std::string diagnostics = readFile(errPath);
    CHECK(diagnostics.find(
              "primec_import_std_root.prime:2:1: error: Parse error: import /std/* is not "
              "supported: /std is a namespace root, not a module") != std::string::npos);
    CHECK(diagnostics.find("terminating") == std::string::npos);
  }
}

TEST_CASE("primec ends odd import shapes with a diagnostic, not a crash") {
  const std::string errPath = (testScratchPath("") / "primec_odd_import_err.txt").string();
  for (const char *spelling : {"/*", "/std/", "//x", "/std", "/std/*", "/std//x"}) {
    const std::string source = std::string("import ") + spelling + R"(
[return<int>]
main() {
  return(0i32)
}
)";
    const std::string srcPath = writeTemp("primec_odd_import.prime", source);
    for (const char *flag : {"", " --library"}) {
      const std::string cmd = "./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main" +
                              flag + " 2> " + quoteShellArg(errPath);
      CHECK(runCommand(cmd) == 2);
      const std::string diagnostics = readFile(errPath);
      CHECK(diagnostics.find("terminating") == std::string::npos);
      CHECK(diagnostics.find("out_of_range") == std::string::npos);
      CHECK(diagnostics.find("error") != std::string::npos);
    }
  }
}

TEST_CASE("primec collect-diagnostics keeps first duplicate-definition payload") {
  const std::string source = R"(
[return<int>]
dup() {
  return(1i32)
}
[return<int>]
dup() {
  return(2i32)
}
[return<int>]
other() {
  return(3i32)
}
[return<int>]
other() {
  return(4i32)
}
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primec_collect_diagnostics_semantic_dupes.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primec_collect_diagnostics_semantic_dupes_err.json").string();

  const std::string cmd = "./primec " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  // Only the first duplicate-definition group in source order is reported
  // (TODO-5306).
  CHECK(diagnostics.find("\"message\":\"duplicate definition: /dup\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"duplicate definition: /other\"") == std::string::npos);

  size_t semanticCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1005\"", scan)) != std::string::npos) {
    ++semanticCount;
    scan += 16;
  }
  CHECK(semanticCount == 1);

  const size_t firstMessage = diagnostics.find("\"message\":\"duplicate definition: /dup\"");
  REQUIRE(firstMessage != std::string::npos);
}

TEST_CASE("primevm collect-diagnostics keeps first duplicate-definition payload") {
  const std::string source = R"(
[return<int>]
dup() {
  return(1i32)
}
[return<int>]
dup() {
  return(2i32)
}
[return<int>]
other() {
  return(3i32)
}
[return<int>]
other() {
  return(4i32)
}
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primevm_collect_diagnostics_semantic_dupes.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primevm_collect_diagnostics_semantic_dupes_err.json").string();

  const std::string cmd = "./primevm " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  // Only the first duplicate-definition group in source order is reported
  // (TODO-5306).
  CHECK(diagnostics.find("\"message\":\"duplicate definition: /dup\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"duplicate definition: /other\"") == std::string::npos);

  size_t semanticCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1005\"", scan)) != std::string::npos) {
    ++semanticCount;
    scan += 16;
  }
  CHECK(semanticCount == 1);

  const size_t firstMessage = diagnostics.find("\"message\":\"duplicate definition: /dup\"");
  REQUIRE(firstMessage != std::string::npos);
}

TEST_CASE("primec collect-diagnostics emits stable semantic import payload for unknown paths") {
  const std::string source = R"(
import /missing_alpha
import /missing_beta
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primec_collect_diagnostics_semantic_imports.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primec_collect_diagnostics_semantic_imports_err.json").string();

  const std::string cmd = "./primec " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  // One diagnostic per unresolved import, in source order. `import /foo` is
  // shorthand for `import /foo/*`, so the message uses the canonical
  // wildcard spelling (TODO-5305).
  size_t semanticCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1005\"", scan)) != std::string::npos) {
    ++semanticCount;
    scan += 16;
  }
  CHECK(semanticCount == 2);

  const size_t firstMessage = diagnostics.find("\"message\":\"unknown import path: /missing_alpha/*\"");
  const size_t secondMessage = diagnostics.find("\"message\":\"unknown import path: /missing_beta/*\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
}

TEST_CASE("primec collect-diagnostics maps parse spans through source units") {
  const auto baseDir = testScratchPath("sources/primec_collect_diagnostics_source_units");
  std::filesystem::remove_all(baseDir);
  std::filesystem::create_directories(baseDir);
  const auto importedPath = baseDir / "imported.prime";
  const auto srcPath = baseDir / "main.prime";
  {
    std::ofstream imported(importedPath);
    REQUIRE(imported.good());
    imported << "import bad_imported\n"
             << "[return<int>]\n"
             << "imported(){ return(1i32) }\n";
  }
  {
    std::ofstream source(srcPath);
    REQUIRE(source.good());
    source << "import<\"imported.prime\">\n"
           << "import bad_primary\n"
           << "[return<int>]\n"
           << "main(){ return(0i32) }\n";
  }
  const std::string errPath =
      (testScratchPath("") / "primec_collect_diagnostics_source_units_err.json").string();

  const std::string cmd = "./primec " + quoteShellArg(srcPath.string()) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  const std::string primaryFile =
      "\"file\":\"" + std::filesystem::absolute(srcPath).string() + "\"";
  const std::string importedFile =
      "\"file\":\"" + std::filesystem::absolute(importedPath).string() + "\"";
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1003\"") != std::string::npos);
  const size_t primarySpan = diagnostics.find(primaryFile);
  const size_t importedSpan = diagnostics.find(importedFile);
  REQUIRE(primarySpan != std::string::npos);
  REQUIRE(importedSpan != std::string::npos);
  CHECK(primarySpan < importedSpan);
  const size_t primaryLine = diagnostics.find("\"line\":3", primarySpan);
  const size_t importedLine = diagnostics.find("\"line\":2", importedSpan);
  REQUIRE(primaryLine != std::string::npos);
  REQUIRE(importedLine != std::string::npos);
  CHECK(primaryLine < importedSpan);
}

TEST_CASE("primevm collect-diagnostics emits stable semantic import payload for unknown paths") {
  const std::string source = R"(
import /missing_alpha
import /missing_beta
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primevm_collect_diagnostics_semantic_imports.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primevm_collect_diagnostics_semantic_imports_err.json").string();

  const std::string cmd = "./primevm " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  // One diagnostic per unresolved import, in source order. `import /foo` is
  // shorthand for `import /foo/*`, so the message uses the canonical
  // wildcard spelling (TODO-5305).
  size_t semanticCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1005\"", scan)) != std::string::npos) {
    ++semanticCount;
    scan += 16;
  }
  CHECK(semanticCount == 2);

  const size_t firstMessage = diagnostics.find("\"message\":\"unknown import path: /missing_alpha/*\"");
  const size_t secondMessage = diagnostics.find("\"message\":\"unknown import path: /missing_beta/*\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
}

TEST_CASE("primec collect-diagnostics emits stable multi-semantic payload for invalid transforms") {
  const std::string source = R"(
[static return<int>]
one() {
  return(1i32)
}
[effects(io_out) effects(io_out) return<int>]
two() {
  return(2i32)
}
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primec_collect_diagnostics_semantic_invalid_transforms.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primec_collect_diagnostics_semantic_invalid_transforms_err.json")
          .string();

  const std::string cmd = "./primec " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"binding visibility/static transforms are only valid on bindings: /one\"") !=
        std::string::npos);
  CHECK(diagnostics.find("\"message\":\"duplicate effects transform on /two\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /one\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /two\"") != std::string::npos);

  size_t semanticCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1005\"", scan)) != std::string::npos) {
    ++semanticCount;
    scan += 16;
  }
  CHECK(semanticCount == 2);

  const size_t firstMessage =
      diagnostics.find("\"message\":\"binding visibility/static transforms are only valid on bindings: /one\"");
  const size_t secondMessage = diagnostics.find("\"message\":\"duplicate effects transform on /two\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
}

TEST_CASE("primevm collect-diagnostics emits stable multi-semantic payload for invalid transforms") {
  const std::string source = R"(
[static return<int>]
one() {
  return(1i32)
}
[effects(io_out) effects(io_out) return<int>]
two() {
  return(2i32)
}
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primevm_collect_diagnostics_semantic_invalid_transforms.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primevm_collect_diagnostics_semantic_invalid_transforms_err.json")
          .string();

  const std::string cmd = "./primevm " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"binding visibility/static transforms are only valid on bindings: /one\"") !=
        std::string::npos);
  CHECK(diagnostics.find("\"message\":\"duplicate effects transform on /two\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /one\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /two\"") != std::string::npos);

  size_t semanticCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1005\"", scan)) != std::string::npos) {
    ++semanticCount;
    scan += 16;
  }
  CHECK(semanticCount == 2);

  const size_t firstMessage =
      diagnostics.find("\"message\":\"binding visibility/static transforms are only valid on bindings: /one\"");
  const size_t secondMessage = diagnostics.find("\"message\":\"duplicate effects transform on /two\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
}

TEST_CASE("primec collect-diagnostics emits stable multi-semantic payload for return-kind errors") {
  const std::string source = R"(
[return]
badNoType() {
  return(1i32)
}
[return<array>]
badArray() {
  return(array<i32>(1i32))
}
[return<MissingType>]
badUnknown() {
  return(3i32)
}
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primec_collect_diagnostics_semantic_return_kind.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primec_collect_diagnostics_semantic_return_kind_err.json").string();

  const std::string cmd = "./primec " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"return transform requires a type on /badNoType\"") !=
        std::string::npos);
  CHECK(diagnostics.find("\"message\":\"array return type requires exactly one template argument "
                         "on /badArray\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"unknown return type: MissingType on /badUnknown\"") !=
        std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /badNoType\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /badArray\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /badUnknown\"") != std::string::npos);
  // The unknown type is named and its primary span is the type inside `[return<MissingType>]` (line 10, column 9);
  // the definition that declares it (line 11, column 1) is the related span, and the other return-kind errors keep
  // the definition as their primary span (TODO-6131).
  CHECK(diagnostics.find(
            "\"line\":10,\"column\":9,\"end_line\":10,\"end_column\":9},\"related_spans\"") !=
        std::string::npos);
  CHECK(diagnostics.find("\"line\":11,\"column\":1") != std::string::npos);
  CHECK(diagnostics.find(
            "\"line\":3,\"column\":1,\"end_line\":3,\"end_column\":1},\"related_spans\"") !=
        std::string::npos);

  size_t semanticCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1005\"", scan)) != std::string::npos) {
    ++semanticCount;
    scan += 16;
  }
  CHECK(semanticCount == 3);

  const size_t firstMessage =
      diagnostics.find("\"message\":\"return transform requires a type on /badNoType\"");
  const size_t secondMessage = diagnostics.find(
      "\"message\":\"array return type requires exactly one template argument on /badArray\"");
  const size_t thirdMessage =
      diagnostics.find("\"message\":\"unknown return type: MissingType on /badUnknown\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  REQUIRE(thirdMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
  CHECK(secondMessage < thirdMessage);
}

TEST_CASE("primec points an unknown return type at the type, written either way") {
  const std::string source = R"(
[return<vector<MissingType>>]
listed() {
  return(3)
}
[MissingOther effects(none)]
plain() {
  return(3)
}
[int effects(none)]
main() {
  return(0)
}
)";
  const std::string srcPath = writeTemp("primec_unknown_return_type_span.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primec_unknown_return_type_span_err.json").string();
  const std::string cmd = "./primec " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);
  const std::string diagnostics = readFile(errPath);
  // `MissingType` inside `[return<vector<MissingType>>]` on line 2 starts at column 16.
  const size_t listed =
      diagnostics.find("\"message\":\"unknown return type: MissingType on /listed\"");
  REQUIRE(listed != std::string::npos);
  CHECK(diagnostics.find("\"line\":2,\"column\":16,\"end_line\":2,\"end_column\":16}", listed) !=
        std::string::npos);
  // The surface spelling `[MissingOther effects(none)]` on line 6 points at `MissingOther`, column 2.
  const size_t plain =
      diagnostics.find("\"message\":\"unknown return type: MissingOther on /plain\"");
  REQUIRE(plain != std::string::npos);
  CHECK(diagnostics.find("\"line\":6,\"column\":2,\"end_line\":6,\"end_column\":2}", plain) !=
        std::string::npos);
}

TEST_CASE("primec reports the first unknown return type at the type") {
  const std::string source = R"(
[return<MissingType>]
make() {
  return(3)
}
[int effects(none)]
main() {
  return(0)
}
)";
  const std::string srcPath = writeTemp("primec_unknown_return_type_first_span.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primec_unknown_return_type_first_span_err.txt").string();
  CHECK(runCommand("./primec " + quoteShellArg(srcPath) + " 2> " + quoteShellArg(errPath)) == 2);
  const std::string text = readFile(errPath);
  CHECK(text.find(":2:9: error: Semantic error: unknown return type: MissingType on /make") !=
        std::string::npos);
  CHECK(text.find(":3:1: note: definition: /make") != std::string::npos);
}

TEST_CASE("primevm collect-diagnostics emits stable multi-semantic payload for return-kind errors") {
  const std::string source = R"(
[return]
badNoType() {
  return(1i32)
}
[return<array>]
badArray() {
  return(array<i32>(1i32))
}
[return<MissingType>]
badUnknown() {
  return(3i32)
}
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primevm_collect_diagnostics_semantic_return_kind.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primevm_collect_diagnostics_semantic_return_kind_err.json").string();

  const std::string cmd = "./primevm " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"return transform requires a type on /badNoType\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"array return type requires exactly one template argument on /badArray\"") !=
        std::string::npos);
  CHECK(diagnostics.find("\"message\":\"unknown return type: MissingType on /badUnknown\"") !=
        std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /badNoType\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /badArray\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /badUnknown\"") != std::string::npos);

  size_t semanticCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1005\"", scan)) != std::string::npos) {
    ++semanticCount;
    scan += 16;
  }
  CHECK(semanticCount == 3);

  const size_t firstMessage = diagnostics.find("\"message\":\"return transform requires a type on /badNoType\"");
  const size_t secondMessage =
      diagnostics.find("\"message\":\"array return type requires exactly one template argument on /badArray\"");
  const size_t thirdMessage =
      diagnostics.find("\"message\":\"unknown return type: MissingType on /badUnknown\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  REQUIRE(thirdMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
  CHECK(secondMessage < thirdMessage);
}

TEST_CASE("primec collect-diagnostics emits stable multi-semantic payload for definition pass errors") {
  const std::string source = R"(
[return<int>]
first() {
  return(nope(1i32))
}
[return<int>]
second() {
  return(missing(2i32))
}
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primec_collect_diagnostics_semantic_definitions.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primec_collect_diagnostics_semantic_definitions_err.json").string();

  const std::string cmd = "./primec " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"unknown call target: nope\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"unknown call target: missing\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /first\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /second\"") != std::string::npos);

  const size_t firstMessage = diagnostics.find("\"message\":\"unknown call target: nope\"");
  const size_t secondMessage = diagnostics.find("\"message\":\"unknown call target: missing\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
}

TEST_CASE("primevm collect-diagnostics emits stable multi-semantic payload for definition pass errors") {
  const std::string source = R"(
[return<int>]
first() {
  return(nope(1i32))
}
[return<int>]
second() {
  return(missing(2i32))
}
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primevm_collect_diagnostics_semantic_definitions.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primevm_collect_diagnostics_semantic_definitions_err.json").string();

  const std::string cmd = "./primevm " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"version\":1") != std::string::npos);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"unknown call target: nope\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"unknown call target: missing\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /first\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /second\"") != std::string::npos);

  const size_t firstMessage = diagnostics.find("\"message\":\"unknown call target: nope\"");
  const size_t secondMessage = diagnostics.find("\"message\":\"unknown call target: missing\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
}

TEST_CASE("primec collect-diagnostics emits intra-definition multi-semantic payload") {
  const std::string source = R"(
[return<int>]
bad() {
  nope(1i32)
  missing(2i32)
  return(0i32)
}
[return<int>]
main() {
  return(0i32)
}
)";
  const std::string srcPath = writeTemp("primec_collect_diagnostics_semantic_intra_definition.prime", source);
  const std::string errPath =
      (testScratchPath("") / "primec_collect_diagnostics_semantic_intra_definition_err.json")
          .string();

  const std::string cmd = "./primec " + quoteShellArg(srcPath) +
                          " --emit-diagnostics --collect-diagnostics 2> " + quoteShellArg(errPath);
  CHECK(runCommand(cmd) == 2);

  const std::string diagnostics = readFile(errPath);
  CHECK(diagnostics.find("\"code\":\"PSC1005\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"unknown call target: nope\"") != std::string::npos);
  CHECK(diagnostics.find("\"message\":\"unknown call target: missing\"") != std::string::npos);
  CHECK(diagnostics.find("\"label\":\"definition: /bad\"") != std::string::npos);

  size_t semanticCount = 0;
  size_t scan = 0;
  while ((scan = diagnostics.find("\"code\":\"PSC1005\"", scan)) != std::string::npos) {
    ++semanticCount;
    scan += 16;
  }
  CHECK(semanticCount == 2);

  const size_t firstMessage = diagnostics.find("\"message\":\"unknown call target: nope\"");
  const size_t secondMessage = diagnostics.find("\"message\":\"unknown call target: missing\"");
  REQUIRE(firstMessage != std::string::npos);
  REQUIRE(secondMessage != std::string::npos);
  CHECK(firstMessage < secondMessage);
}


TEST_SUITE_END();
