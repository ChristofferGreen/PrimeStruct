// /std/json (docs/spec/stdlib-reference.md): the strict parser and its Document, with the writer, on the VM, optexe and
// the WASI profile of Wasm. Each fixture under tests/fixtures/json/ answers with the number of its first failed case
// (100 and 101 are a leaked String heap block or bytes), 0 when all passed. The Wasm cases compile every fixture and run
// it with wasmtime, or Node, when one is installed (the run is skipped with a message otherwise, as the other Wasm
// checks are).
#include "primec/embed/Script.h"
#include "primec/embed/ScriptEngine.h"
#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using primec::embed::ScriptEngine;

TEST_SUITE_BEGIN("primestruct.backend.json");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;
const std::string Fixtures = std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/json/";

std::string scratch(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("json");
  std::filesystem::create_directories(dir);
  return (dir / name).string();
}

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string shellQuote(const std::string &text) { return "'" + text + "'"; }

int run(const std::string &command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Runs the fixture `name`.prime on the VM; returns its exit code.
int runOnVm(const std::string &name) {
  ScriptEngine engine;
  const auto script = engine.compileFile(Fixtures + name + ".prime");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  return result.exitCode;
}

// Builds the fixture `name`.prime with --emit=optexe and runs it; returns its exit code.
int runThroughOptexe(const std::string &name) {
  const std::string exe = scratch(name);
  const std::string log = exe + ".log";
  const int status = run(shellQuote(Primec) + " --emit=optexe " + shellQuote(Fixtures + name + ".prime") + " -o " +
                         shellQuote(exe) + " > " + shellQuote(log) + " 2>&1");
  REQUIRE_MESSAGE(status == 0, readFile(log));
  return run(shellQuote(exe));
}

bool hasProgram(const std::string &name) { return run(name + " --version > /dev/null 2>&1") == 0; }

// Runs `main` of a WASI module in Node with stand-ins for the two WASI imports a pure-compute module has (these
// fixtures print nothing), and answers the number it returns.
const char *NodeRunner = R"(
const fs = require('fs');
const imports = { wasi_snapshot_preview1: { fd_write: () => 8, proc_exit: (code) => { throw new Error('proc_exit ' + code); } } };
WebAssembly.instantiate(fs.readFileSync(process.argv[2]), imports).then(({ instance }) => {
  process.stdout.write(String(instance.exports.main()) + '\n');
}).catch((e) => { process.stderr.write('ERROR: ' + e.message + '\n'); process.exitCode = 1; });
)";

// Compiles the fixture `name`.prime for the WASI profile of Wasm, and runs it with wasmtime, or else with Node, when
// either is installed: the number `main` returns, or -1 when neither is (the module was compiled only).
int runThroughWasmWasi(const std::string &name) {
  const std::string wasm = scratch(name + ".wasm");
  const std::string log = scratch(name + "_wasm.log");
  const int status = run(shellQuote(Primec) + " --emit=wasm --wasm-profile wasi " +
                         shellQuote(Fixtures + name + ".prime") + " -o " + shellQuote(wasm) + " --entry /main > " +
                         shellQuote(log) + " 2>&1");
  REQUIRE_MESSAGE(status == 0, readFile(log));
  REQUIRE(std::filesystem::exists(wasm));
  const std::string out = scratch(name + "_wasm.out");
  if (hasProgram("wasmtime")) {
    const int ran =
        run("wasmtime --invoke main " + shellQuote(wasm) + " > " + shellQuote(out) + " 2> " + shellQuote(log));
    REQUIRE_MESSAGE(ran == 0, readFile(log));
    return std::atoi(readFile(out).c_str());
  }
  if (hasProgram("node")) {
    const std::string script = scratch("run_wasm.cjs");
    std::ofstream(script) << NodeRunner;
    const int ran = run("node " + shellQuote(script) + " " + shellQuote(wasm) + " > " + shellQuote(out) + " 2> " +
                        shellQuote(log));
    REQUIRE_MESSAGE(ran == 0, readFile(log));
    return std::atoi(readFile(out).c_str());
  }
  MESSAGE("neither wasmtime nor node is installed: " << name << " was compiled for wasm-wasi but not run");
  return -1;
}
} // namespace

TEST_CASE("a parsed document answers every accessor on the VM") {
  const int failed = runOnVm("document");
  CHECK_MESSAGE(failed == 0, "document case " << failed << " failed (tests/fixtures/json/document.prime)");
}

TEST_CASE("valid documents parse and decode on the VM") {
  const int failed = runOnVm("valid");
  CHECK_MESSAGE(failed == 0, "valid case " << failed << " failed (tests/fixtures/json/valid.prime)");
}

TEST_CASE("invalid documents are rejected at the named byte on the VM") {
  const int failed = runOnVm("invalid");
  CHECK_MESSAGE(failed == 0, "invalid case " << failed << " failed (tests/fixtures/json/invalid.prime)");
}

TEST_CASE("the parser reads what the writer wrote and writes it back on the VM") {
  const int failed = runOnVm("round_trip");
  CHECK_MESSAGE(failed == 0, "round_trip case " << failed << " failed (tests/fixtures/json/round_trip.prime)");
}

TEST_CASE("the depth limit refuses deep documents on the VM") {
  const int failed = runOnVm("depth");
  CHECK_MESSAGE(failed == 0, "depth case " << failed << " failed (tests/fixtures/json/depth.prime)");
}

TEST_CASE("a parsed document answers every accessor through optexe") {
  const int failed = runThroughOptexe("document");
  CHECK_MESSAGE(failed == 0, "document case " << failed << " failed (tests/fixtures/json/document.prime)");
}

TEST_CASE("valid documents parse and decode through optexe") {
  const int failed = runThroughOptexe("valid");
  CHECK_MESSAGE(failed == 0, "valid case " << failed << " failed (tests/fixtures/json/valid.prime)");
}

TEST_CASE("invalid documents are rejected at the named byte through optexe") {
  const int failed = runThroughOptexe("invalid");
  CHECK_MESSAGE(failed == 0, "invalid case " << failed << " failed (tests/fixtures/json/invalid.prime)");
}

TEST_CASE("the parser reads what the writer wrote and writes it back through optexe") {
  const int failed = runThroughOptexe("round_trip");
  CHECK_MESSAGE(failed == 0, "round_trip case " << failed << " failed (tests/fixtures/json/round_trip.prime)");
}

TEST_CASE("the depth limit refuses deep documents through optexe") {
  const int failed = runThroughOptexe("depth");
  CHECK_MESSAGE(failed == 0, "depth case " << failed << " failed (tests/fixtures/json/depth.prime)");
}

TEST_CASE("a parsed document answers every accessor through wasm wasi") {
  const int failed = runThroughWasmWasi("document");
  CHECK_MESSAGE(failed <= 0, "document case " << failed << " failed (tests/fixtures/json/document.prime)");
}

TEST_CASE("valid documents parse and decode through wasm wasi") {
  const int failed = runThroughWasmWasi("valid");
  CHECK_MESSAGE(failed <= 0, "valid case " << failed << " failed (tests/fixtures/json/valid.prime)");
}

TEST_CASE("invalid documents are rejected at the named byte through wasm wasi") {
  const int failed = runThroughWasmWasi("invalid");
  CHECK_MESSAGE(failed <= 0, "invalid case " << failed << " failed (tests/fixtures/json/invalid.prime)");
}

TEST_CASE("the parser reads what the writer wrote and writes it back through wasm wasi") {
  const int failed = runThroughWasmWasi("round_trip");
  CHECK_MESSAGE(failed <= 0, "round_trip case " << failed << " failed (tests/fixtures/json/round_trip.prime)");
}

TEST_CASE("the depth limit refuses deep documents through wasm wasi") {
  const int failed = runThroughWasmWasi("depth");
  CHECK_MESSAGE(failed <= 0, "depth case " << failed << " failed (tests/fixtures/json/depth.prime)");
}

// `/std/html` and `/std/json` both define a struct `Writer`: a program that imports both and writes `Writer` gets a
// diagnostic naming the two paths instead of one of them, and the full path compiles.
TEST_CASE("a Writer imported from both /std/html and /std/json needs its full path") {
  const std::string imports = "import /std/html/*\nimport /std/json/*\n";
  ScriptEngine engine;
  const auto bare =
      engine.compileSource("/writer_clash.prime",
                           imports + "[int effects(heap_alloc)]\nmain() {\n  [Writer mut] "
                                     "page{Writer{}}\n  page.beginElement(\"p\")\n"
                                     "  return(0)\n}\n");
  REQUIRE_FALSE(bare.valid());
  CHECK(bare.diagnostics().find(
            "import creates name conflict: Writer is exported by /std/html/Writer and "
            "/std/json/Writer") != std::string::npos);
  const auto full = engine.compileSource(
      "/writer_full_path.prime",
      imports +
          "[int effects(heap_alloc)]\nmain() {\n  [/std/html/Writer mut] page{/std/html/Writer{}}\n"
          "  page.beginElement(\"p\")\n  [/std/json/Writer mut] doc{/std/json/Writer{}}\n"
          "  doc.beginObject()\n  doc.endObject()\n  return(0)\n}\n");
  REQUIRE_MESSAGE(full.valid(), full.diagnostics());
  const auto result = full.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 0);
}

// A stdlib file means the `Writer` it imports itself: /std/web writes the html `Writer` and /std/acme/client the json
// one, bare, and a program that loads both modules compiles.
TEST_CASE("stdlib modules that import different Writers load together") {
  ScriptEngine engine;
  const auto script = engine.compileSource("/web_and_acme.prime",
                                           "import /std/web/*\nimport /std/acme/manager/*\n[int "
                                           "effects(heap_alloc)]\nmain() {\n  return(0)\n}\n");
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  const auto result = script.run();
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 0);
}

TEST_SUITE_END();
