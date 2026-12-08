// embed("path") (docs/spec/literals-and-composite-construction.md): a text file next to the source becomes a `string`
// constant on the VM and through optexe, and a missing file, a file over the size limit or a path that is not a string
// literal is a compile error.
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

TEST_SUITE_BEGIN("primestruct.backend.embed_file");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;

// A stylesheet with quotes, a backslash, a tab, CRLF and LF line ends and a two-byte UTF-8 character.
const std::string StyleCss =
    "body {\r\n  font: \"Noto Sans\";\n\tcontent: \"\\2014 caf\xC3\xA9\";\n}\n";

std::filesystem::path fixtureDir(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("embed_file") / name;
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir / "assets");
  return dir;
}

void writeFile(const std::filesystem::path &path, const std::string &content) {
  std::ofstream(path, std::ios::binary) << content;
}

std::string readFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string shellQuote(const std::string &text) {
  return "'" + text + "'";
}

int run(const std::string &command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

const std::string EmbedProgram = "main() {\n"
                                 "  [string] css{embed(\"assets/style.css\")}\n"
                                 "  print_line(css)\n"
                                 "  return(0)\n"
                                 "}\n";

// Writes the program and its stylesheet under `name` and returns the path of the program.
std::filesystem::path makeEmbedFixture(const std::string &name, const std::string &source) {
  const std::filesystem::path dir = fixtureDir(name);
  writeFile(dir / "assets" / "style.css", StyleCss);
  writeFile(dir / "main.prime", source);
  return dir / "main.prime";
}

std::string compileDiagnostics(const std::filesystem::path &file) {
  ScriptEngine engine;
  const auto script = engine.compileSource(file.string(), readFile(file));
  REQUIRE_FALSE(script.valid());
  return script.diagnostics();
}
} // namespace

TEST_CASE("embed puts the bytes of a file next to the source in a string constant on the VM") {
  const std::filesystem::path file = makeEmbedFixture("vm", EmbedProgram);
  ScriptEngine engine;
  const auto script = engine.compileSource(file.string(), readFile(file));
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  std::string out;
  primec::embed::RunOptions options;
  options.output = [&out](int fd, std::string_view chunk) {
    if (fd == 1) {
      out += chunk;
    }
  };
  const auto result = script.run({}, options);
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 0);
  CHECK(out == StyleCss + "\n");
}

TEST_CASE("embed puts the bytes of a file next to the source in a string constant through optexe") {
  const std::filesystem::path file = makeEmbedFixture("optexe", EmbedProgram);
  const std::filesystem::path exe = file.parent_path() / "main_optexe";
  const std::filesystem::path deps = file.parent_path() / "main.deps";
  const std::filesystem::path log = file.parent_path() / "build.log";
  const int status = run(shellQuote(Primec) + " --emit=optexe " + shellQuote(file.string()) +
                         " -o " + shellQuote(exe.string()) + " --emit-deps " +
                         shellQuote(deps.string()) + " > " + shellQuote(log.string()) + " 2>&1");
  REQUIRE_MESSAGE(status == 0, readFile(log));
  const std::filesystem::path out = file.parent_path() / "main.out";
  CHECK(run(shellQuote(exe.string()) + " > " + shellQuote(out.string())) == 0);
  CHECK(readFile(out) == StyleCss + "\n");
  // The stylesheet is a dependency of the build, so a change to it rebuilds the program.
  const std::string css =
      std::filesystem::absolute(file.parent_path() / "assets" / "style.css").lexically_normal();
  CHECK(readFile(deps).find(css + "\n") != std::string::npos);
}

TEST_CASE("embed shows as a string literal in the ast dump") {
  const std::filesystem::path dir = fixtureDir("dump");
  writeFile(dir / "greeting.txt", "hi \"you\"\n");
  writeFile(dir / "main.prime",
            "main() {\n"
            "  [string] greeting{embed(\"greeting.txt\")}\n"
            "  print_line(greeting)\n"
            "  return(0)\n"
            "}\n");
  const std::filesystem::path out = dir / "ast.txt";
  REQUIRE(run(shellQuote(Primec) + " --dump-stage ast " +
              shellQuote((dir / "main.prime").string()) + " > " + shellQuote(out.string()) +
              " 2>&1") == 0);
  const std::string dump = readFile(out);
  CHECK_MESSAGE(dump.find("greeting{\"hi \\\"you\\\"\\n\"utf8}") != std::string::npos, dump);
  CHECK(dump.find("embed") == std::string::npos);
}

TEST_CASE("embed of a missing file is a compile error naming the path") {
  const std::filesystem::path dir = fixtureDir("missing");
  writeFile(dir / "main.prime",
            "main() {\n  [string] css{embed(\"assets/gone.css\")}\n  return(0)\n}\n");
  const std::string diagnostics = compileDiagnostics(dir / "main.prime");
  const std::string missing =
      std::filesystem::absolute(dir / "assets" / "gone.css").lexically_normal();
  CHECK_MESSAGE(diagnostics.find("embed cannot read file: " + missing) != std::string::npos,
                diagnostics);
}

TEST_CASE("embed of a file over the size limit is a compile error") {
  const std::filesystem::path dir = fixtureDir("too_large");
  writeFile(dir / "assets" / "large.txt", std::string((1u << 20) + 1, 'x'));
  writeFile(dir / "main.prime",
            "main() {\n  [string] text{embed(\"assets/large.txt\")}\n  return(0)\n}\n");
  const std::string diagnostics = compileDiagnostics(dir / "main.prime");
  CHECK_MESSAGE(diagnostics.find("embed file is 1048577 bytes, over the limit of 1048576") !=
                    std::string::npos,
                diagnostics);
}

TEST_CASE("embed of a path that is not a string literal is a compile error") {
  const std::filesystem::path dir = fixtureDir("not_literal");
  writeFile(
      dir / "main.prime",
      "main() {\n  [string] name{\"style.css\"}\n  [string] css{embed(name)}\n  return(0)\n}\n");
  const std::string diagnostics = compileDiagnostics(dir / "main.prime");
  CHECK_MESSAGE(diagnostics.find("embed takes one string literal path") != std::string::npos,
                diagnostics);
}

TEST_CASE("a program's own embed keeps its calls") {
  const std::filesystem::path dir = fixtureDir("user_embed");
  writeFile(dir / "main.prime",
            "[int]\n"
            "embed([int] value) {\n"
            "  return(value + 1)\n"
            "}\n"
            "main() {\n"
            "  return(embed(6))\n"
            "}\n");
  ScriptEngine engine;
  const auto script =
      engine.compileSource((dir / "main.prime").string(), readFile(dir / "main.prime"));
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  const auto result = script.run({}, {});
  REQUIRE_MESSAGE(result.ok, result.diagnostics);
  CHECK(result.exitCode == 7);
}

TEST_SUITE_END();
