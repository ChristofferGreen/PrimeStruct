// Unit and integration tests for multi-file and parallel `primec --test` execution.
#include "primec/pipeline/TestCommand.h"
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

TEST_SUITE_BEGIN("primestruct.backend.parallel_test_runner");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

void writeFile(const std::filesystem::path &path, const std::string &content) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream file(path, std::ios::binary);
  file << content;
}

bool contains(const std::string &text, const std::string &part) {
  return text.find(part) != std::string::npos;
}

int runPrimec(const std::string &args, const std::string &out) {
  const std::string command = "'" + Primec + "' " + args + " > '" + out + "' 2> '" + out + ".err'";
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
} // namespace

TEST_CASE("discoverTestFiles recursively finds, deduplicates, and sorts *_test.prime files") {
  const std::filesystem::path dir = primec::testing::testScratchDir("discover_test_files");
  std::filesystem::remove_all(dir);
  writeFile(dir / "b_test.prime", "");
  writeFile(dir / "sub" / "a_test.prime", "");
  writeFile(dir / "helper.prime", "");

  std::vector<std::string> files;
  std::string error;
  REQUIRE_MESSAGE(
      primec::discoverTestFiles({dir.string(), (dir / "b_test.prime").string()}, files, error),
      error);
  REQUIRE(files.size() == 2);
  CHECK(files[0] == std::filesystem::absolute(dir / "b_test.prime").lexically_normal().string());
  CHECK(files[1] ==
        std::filesystem::absolute(dir / "sub" / "a_test.prime").lexically_normal().string());

  const std::filesystem::path emptyDir = dir / "empty_dir";
  writeFile(emptyDir / "helper_module.prime", "");
  CHECK_FALSE(primec::discoverTestFiles({emptyDir.string()}, files, error));
  CHECK(contains(error, "no *_test.prime files found"));

  CHECK_FALSE(primec::discoverTestFiles({(dir / "does_not_exist").string()}, files, error));
  CHECK(contains(error, "does not exist"));
}

TEST_CASE("CLI parses -j/--jobs and allows multiple inputs only with --test") {
  auto parse = [](std::vector<std::string> args, primec::Options &out, std::string &err) {
    std::vector<char *> argv;
    for (std::string &arg : args) {
      argv.push_back(arg.data());
    }
    return primec::parseOptions(
        static_cast<int>(argv.size()), argv.data(), primec::OptionsParserMode::Primec, out, err);
  };

  primec::Options opts;
  std::string error;
  REQUIRE_MESSAGE(parse({"primec", "--test", "-j", "2", "a_test.prime", "b_test.prime"}, opts, error),
                  error);
  CHECK(opts.testJobs == 2);
  CHECK(opts.inputPath == "a_test.prime");
  CHECK(opts.extraInputPaths == std::vector<std::string>{"b_test.prime"});

  opts = {};
  REQUIRE_MESSAGE(parse({"primec", "--test", "--jobs=4", "tests/"}, opts, error), error);
  CHECK(opts.testJobs == 4);

  opts = {};
  REQUIRE_MESSAGE(parse({"primec", "--test", "-j3", "tests/"}, opts, error), error);
  CHECK(opts.testJobs == 3);

  opts = {};
  CHECK_FALSE(parse({"primec", "--test", "--jobs=0", "tests/"}, opts, error));

  opts = {};
  CHECK_FALSE(parse({"primec", "a.prime", "b.prime"}, opts, error));
  CHECK(contains(error, "multiple input files"));
}

TEST_CASE("primec --test runs multiple files and directories in parallel and reports failures") {
  const std::filesystem::path dir = primec::testing::testScratchDir("parallel_test_run");
  std::filesystem::remove_all(dir);
  const std::string passProgram = R"([test i32]
ok() {
  return(0)
}
)";
  const std::string failProgram = R"([test i32]
bad() {
  return(1)
}
)";
  writeFile(dir / "a_test.prime", passProgram);
  writeFile(dir / "b_test.prime", passProgram);
  writeFile(dir / "helper.prime", "helper() { return(0) }\n");

  // Single file preserves legacy format.
  const std::string singleOut = (dir / "single.out").string();
  CHECK_MESSAGE(runPrimec("--test -O0 '" + (dir / "a_test.prime").string() + "'", singleOut) == 0,
                readFile(singleOut + ".err"));
  CHECK(contains(readFile(singleOut), "pass /ok"));
  CHECK(contains(readFile(singleOut), "1 passed, 0 failed"));

  // Multi-file parallel run with -j 2.
  const std::string multiOut = (dir / "multi.out").string();
  CHECK_MESSAGE(runPrimec("--test -O0 -j 2 '" + (dir / "a_test.prime").string() + "' '" +
                              (dir / "b_test.prime").string() + "'",
                          multiOut) == 0,
                readFile(multiOut + ".err"));
  const std::string multiText = readFile(multiOut);
  CHECK(contains(multiText, "pass "));
  CHECK(contains(multiText, "2/2 test files passed"));

  // Directory discovery ignores helper.prime.
  const std::string dirOut = (dir / "dir.out").string();
  CHECK(runPrimec("--test -O0 '" + dir.string() + "'", dirOut) == 0);
  CHECK(contains(readFile(dirOut), "2/2 test files passed"));

  // Failure propagation: one failing file among two passing files.
  writeFile(dir / "c_test.prime", failProgram);
  const std::string failOut = (dir / "fail.out").string();
  CHECK(runPrimec("--test -O0 -j 2 '" + dir.string() + "'", failOut) == 1);
  const std::string failText = readFile(failOut);
  CHECK(contains(failText, "fail "));
  CHECK(contains(failText, "c_test.prime"));
  CHECK(contains(failText, "fail /bad"));
  CHECK(contains(failText, "2 passed, 1 failed (3 test files)"));
}

TEST_SUITE_END();
