// Unit tests for runtime-manifest.json parsing, expansion, deduplication, `--runtime=` CLI parsing,
// and `/std/build` ergonomics (`cc.runtime`, `cc.framework`, `cc.includeDir`, `cc.linkLib`,
// `b.error`, `b.optionChoice`, `b.isRelease()`).
#include "primec/pipeline/BuildCommand.h"
#include "primec/pipeline/BuildGraphJson.h"
#include "primec/pipeline/BuildRunner.h"
#include "primec/pipeline/RuntimeManifest.h"
#include "primec/support/Options.h"
#include "primec/support/OptionsParser.h"
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.backend.runtime_manifest");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

bool contains(const std::string &text, const std::string &part) {
  return text.find(part) != std::string::npos;
}

int runDry(const std::string &dir, const std::string &extraArgs, const std::string &out) {
  const std::string command = "'" + Primec + "' build '" + dir + "' --dry-run " + extraArgs +
                              " > '" + out + "' 2> '" + out + ".err'";
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

const char *SampleManifestJson = R"({
  "version": 1,
  "build_dir": "/fake/build",
  "runtimes": {
    "ui:appkit": {
      "include_dirs": ["/fake/ui/include"],
      "static_libs": ["/fake/build/libui_appkit.a", "/fake/build/libui_highlight.a"],
      "dylib": "/fake/build/libps_ui_appkit.dylib",
      "cmake_target": "primec_ui_appkit_lib primec_ui_highlight_lib",
      "frameworks": ["AppKit", "Foundation", "QuartzCore"],
      "link_libs": [],
      "requires": []
    },
    "gfx:metal": {
      "include_dirs": ["/fake/gfx/include"],
      "static_libs": ["/fake/build/libgfx_metal.a"],
      "cmake_target": "primec_gfx_metal_lib",
      "frameworks": ["Metal", "QuartzCore", "AppKit", "CoreGraphics", "Foundation"],
      "link_libs": ["z"],
      "requires": ["ui:appkit"]
    }
  }
})";
} // namespace

TEST_CASE("runtime manifest expands requires, preserves static link order, and deduplicates") {
  primec::RuntimeManifest manifest;
  std::string error;
  REQUIRE_MESSAGE(primec::parseRuntimeManifestJson(SampleManifestJson, manifest, error), error);
  CHECK(manifest.version == 1);
  CHECK(manifest.buildDir == "/fake/build");

  std::vector<std::string> args;
  REQUIRE_MESSAGE(
      primec::expandRuntimeLinkArgs(manifest, {"gfx:metal", "ui:appkit"}, false, args, error),
      error);

  const std::vector<std::string> expected = {
      "-I/fake/gfx/include",
      "-I/fake/ui/include",
      "/fake/build/libgfx_metal.a",
      "/fake/build/libui_appkit.a",
      "/fake/build/libui_highlight.a",
      "-lz",
      "-framework",
      "AppKit",
      "-framework",
      "Foundation",
      "-framework",
      "QuartzCore",
      "-framework",
      "Metal",
      "-framework",
      "CoreGraphics",
  };
  CHECK(args == expected);
}

TEST_CASE("runtime manifest reports unknown runtime and missing archive with cmake hint") {
  primec::RuntimeManifest manifest;
  std::string error;
  REQUIRE_MESSAGE(primec::parseRuntimeManifestJson(SampleManifestJson, manifest, error), error);

  std::vector<std::string> args;
  CHECK_FALSE(primec::expandRuntimeLinkArgs(manifest, {"nope:missing"}, false, args, error));
  CHECK(contains(error, "unknown runtime 'nope:missing'"));
  CHECK(contains(error, "gfx:metal"));
  CHECK(contains(error, "ui:appkit"));

  error.clear();
  CHECK_FALSE(primec::expandRuntimeLinkArgs(manifest, {"gfx:metal"}, true, args, error));
  CHECK(contains(error, "libgfx_metal.a"));
  CHECK(contains(error, "cmake --build /fake/build --target primec_gfx_metal_lib"));
}

TEST_CASE("appendDeduplicatedLinkArgs deduplicates frameworks and single flags") {
  std::vector<std::string> linkArgs = {"-I/a", "-framework", "AppKit", "foo.a"};
  const std::vector<std::string> extra = {
      "-I/a", "-I/b", "-framework", "AppKit", "-framework", "Metal", "foo.a", "bar.a"};
  primec::appendDeduplicatedLinkArgs(linkArgs, extra);
  const std::vector<std::string> expected = {
      "-I/a", "-framework", "AppKit", "foo.a", "-I/b", "-framework", "Metal", "bar.a"};
  CHECK(linkArgs == expected);
}

TEST_CASE("CLI parses repeatable and comma-separated --runtime flags") {
  std::vector<std::string> argvStorage = {
      "primec", "input.prime", "--runtime=ui:appkit,gfx:metal", "--runtime", "ui:headless"};
  std::vector<char *> argv;
  for (std::string &arg : argvStorage) {
    argv.push_back(arg.data());
  }
  primec::Options options;
  std::string error;
  REQUIRE_MESSAGE(
      primec::parseOptions(static_cast<int>(argv.size()), argv.data(), primec::OptionsParserMode::Primec, options, error),
      error);
  CHECK(options.runtimes == std::vector<std::string>{"ui:appkit", "gfx:metal", "ui:headless"});

  std::vector<std::string> badStorage = {"primec", "input.prime", "--runtime="};
  std::vector<char *> badArgv = {badStorage[0].data(), badStorage[1].data(), badStorage[2].data()};
  primec::Options badOptions;
  CHECK_FALSE(primec::parseOptions(3, badArgv.data(), primec::OptionsParserMode::Primec, badOptions, error));
}

TEST_CASE("build graph runner forwards --runtime and /std/build ergonomics serialize cleanly") {
  primec::BuildStep step;
  step.id = "exe:app";
  step.kind = "executable";
  step.name = "app";
  step.source = "main.prime";
  step.output = "app";
  step.emitKind = "optexe";
  step.runtimes = {"ui:appkit", "gfx:metal"};
  primec::BuildRunSettings settings;
  settings.primecPath = Primec;
  settings.outDir = "out";
  const std::vector<std::string> cmd = primec::buildStepArguments(step, settings);
  CHECK(std::find(cmd.begin(), cmd.end(), "--runtime=ui:appkit") != cmd.end());
  CHECK(std::find(cmd.begin(), cmd.end(), "--runtime=gfx:metal") != cmd.end());

  const std::filesystem::path dir = primec::testing::testScratchDir("std_build_ergonomics");
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  {
    std::ofstream script(dir / "make.prime");
    script << R"(import /std/build/*
import /std/collections/vector/*
import /std/text/*
[Graph effects(heap_alloc)]
build([Build mut] b) {
  [vector<String> mut] modes{vector<String>{}}
  modes.push(stringFrom("fast"))
  modes.push(stringFrom("safe"))
  [String] mode{b.optionChoice("mode", modes, "safe", "Build mode")}
  [Compiler mut] cc{b.compiler()}
  cc.emit("optexe")
  cc.optimize(if(b.isRelease(), then() { 2 }, else() { 0 }))
  cc.runtime("ui:headless")
  cc.includeDir("inc")
  cc.linkLib("z")
  cc.framework("Foundation")
  if(mode.equalsText("fast")) {
    b.error("fast mode disabled")
  }
  b.executable("demo", cc, "main.prime")
  return(b.graph())
}
)";
  }

  const std::string debugOut = (dir / "debug.json").string();
  REQUIRE_MESSAGE(runDry(dir.string(), "", debugOut) == 0, readFile(debugOut + ".err"));
  const std::string debugJson = readFile(debugOut);
  CHECK(contains(debugJson, "\"optimize\":0"));
  CHECK(contains(debugJson, "\"runtimes\":[\"ui:headless\"]"));
  CHECK(contains(debugJson, "\"link_args\":[\"-Iinc\",\"-lz\",\"-framework\",\"Foundation\"]"));
  CHECK(contains(debugJson, "\"problems\":[]"));

  const std::string relOut = (dir / "release.json").string();
  REQUIRE_MESSAGE(runDry(dir.string(), "--release", relOut) == 0, readFile(relOut + ".err"));
  CHECK(contains(readFile(relOut), "\"optimize\":2"));

  const std::string badChoiceOut = (dir / "bad_choice.json").string();
  REQUIRE_MESSAGE(runDry(dir.string(), "--option mode=turbo", badChoiceOut) == 0,
                  readFile(badChoiceOut + ".err"));
  CHECK(contains(readFile(badChoiceOut), "option mode must be one of [fast, safe], got \\\"turbo\\\""));

  const std::string errOut = (dir / "err.json").string();
  REQUIRE_MESSAGE(runDry(dir.string(), "--option mode=fast", errOut) == 0,
                  readFile(errOut + ".err"));
  CHECK(contains(readFile(errOut), "fast mode disabled"));
}

TEST_SUITE_END();
