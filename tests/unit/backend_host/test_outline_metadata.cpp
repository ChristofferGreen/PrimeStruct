// /std/outline_metadata (docs/spec/stdlib-reference.md, docs/architecture/AiWorkflowPlan.md section 4.3): `.ps/metadata.json` read and
// written as sorted JSON. One small program runs on `primevm` against a scratch project folder, a scenario per case
// (chosen by PS_META_SCENARIO), and the cases check what it prints and the bytes it leaves in the folder.
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.backend.outline_metadata");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;

std::string primevm() {
  return (std::filesystem::path(Primec).parent_path() / "primevm").string();
}

std::string readFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

void writeFile(const std::filesystem::path &path, const std::string &text) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

std::string shellQuote(const std::string &text) {
  return "'" + text + "'";
}

// A fresh project folder for a case.
std::filesystem::path project(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("outline_metadata") / name;
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  return dir;
}

std::string metadataText(const std::filesystem::path &folder) {
  return readFile(folder / ".ps" / "metadata.json");
}

// The scenarios. Each prints one line per observation (print_line writes a bool as 1 or 0).
const std::string Program = R"(import /std/outline_metadata/*
import /std/text/*
import /std/text/view/*

[effects(io_out, file_read, file_write, heap_alloc)]
main() {
  [String] folder{envOr(stringFrom("PS_META_DIR"), stringFrom(""))}
  [String] scenario{envOr(stringFrom("PS_META_SCENARIO"), stringFrom(""))}
  [Metadata mut] metadata{load_metadata(folder.view())}
  if(scenario.equalsText("round_trip")) {
    print_line(metadata.marks.count())
    print_line(metadata.problem.empty())
    metadata.markReviewed("/b/two", "hash-two", "scheme-1", "2026-12-09")
    metadata.markReviewed("/a/one", "hash-one", "scheme-1", "2026-12-08")
    print_line(metadata.stampSummary("/a/one", "Adds \"two\" numbers.", "hash-one"))
    print_line(save_metadata(folder.view(), metadata))
    [Metadata mut] again{load_metadata(folder.view())}
    print_line(again.marks.count())
    print_line(again.isReviewed("/a/one", "hash-one"))
    print_line(save_metadata(folder.view(), again))
  }
  if(scenario.equalsText("states")) {
    print_line(metadata.reviewState("/a/one", "hash-one", "scheme-1").equalsText("reviewed"))
    print_line(metadata.reviewState("/a/one", "hash-other", "scheme-1").equalsText("changed"))
    print_line(metadata.reviewState("/a/one", "hash-one", "scheme-2").equalsText("scheme changed"))
    print_line(metadata.reviewState("/a/none", "hash-one", "scheme-1").equalsText("unreviewed"))
    print_line(metadata.isReviewed("/a/one", "hash-one"))
    print_line(metadata.isReviewed("/a/one", "hash-other"))
    print_line(metadata.isReviewed("/a/none", "hash-one"))
    print_line(metadata.stampSummary("/a/one", "Adds numbers.", "hash-now"))
    print_line(metadata.summaryStamp("/a/one").equalsText("hash-one"))
    print_line(metadata.stampSummary("/a/one", "Adds the numbers.", "hash-now"))
    print_line(metadata.summaryStamp("/a/one").equalsText("hash-now"))
  }
  if(scenario.equalsText("unreadable")) {
    print_line(metadata.problem.empty())
    print_line(metadata.problem.count() > 0)
    metadata.markReviewed("/a/one", "hash-one", "scheme-1", "2026-12-09")
    print_line(save_metadata(folder.view(), metadata))
  }
  if(scenario.equalsText("edit_first")) {
    metadata.markReviewed("/a/one", "edited", "scheme-1", "2026-12-09")
    print_line(save_metadata(folder.view(), metadata))
  }
  if(scenario.equalsText("edit_second")) {
    metadata.markReviewed("/b/two", "edited", "scheme-1", "2026-12-09")
    print_line(save_metadata(folder.view(), metadata))
  }
  return(0)
}
)";

struct Run {
  int status;
  std::vector<std::string> lines;
  std::string error;
};

Run runScenario(const std::filesystem::path &folder, const std::string &scenario) {
  const std::filesystem::path program = folder.parent_path() / "metadata_program.prime";
  writeFile(program, Program);
  const std::filesystem::path out =
      folder.parent_path() / (folder.filename().string() + "_out.txt");
  const std::filesystem::path err =
      folder.parent_path() / (folder.filename().string() + "_err.txt");
  const std::string command = "env PS_META_DIR=" + shellQuote(folder.string()) +
                              " PS_META_SCENARIO=" + scenario + " " + shellQuote(primevm()) + " " +
                              shellQuote(program.string()) + " > " + shellQuote(out.string()) +
                              " 2> " + shellQuote(err.string());
  const int raw = std::system(command.c_str());
  Run result{WIFEXITED(raw) ? WEXITSTATUS(raw) : -1, {}, readFile(err)};
  std::istringstream stream(readFile(out));
  for (std::string line; std::getline(stream, line);) {
    result.lines.push_back(line);
  }
  return result;
}

const std::string Sorted =
    "{\n"
    "\"definitions\": {\n"
    "\"/a/one\": {\"reviewed\": {\"date\": \"2026-12-08\", \"hash\": \"hash-one\", "
    "\"scheme\": \"scheme-1\"}, \"summary\": {\"hash\": \"hash-one\", \"text\": "
    "\"Adds \\\"two\\\" numbers.\"}},\n"
    "\"/b/two\": {\"reviewed\": {\"date\": \"2026-12-09\", \"hash\": \"hash-two\", "
    "\"scheme\": \"scheme-1\"}}\n"
    "},\n"
    "\"formatVersion\": 1\n"
    "}\n";

std::vector<std::string> linesOf(const std::string &text) {
  std::vector<std::string> lines;
  std::istringstream stream(text);
  for (std::string line; std::getline(stream, line);) {
    lines.push_back(line);
  }
  return lines;
}
} // namespace

TEST_CASE(
    "a missing metadata file is empty and a saved one has sorted keys, a definition per line") {
  const std::filesystem::path folder = project("round_trip");
  const Run run = runScenario(folder, "round_trip");
  CHECK_MESSAGE(run.status == 0, run.error);
  // No file: empty and usable; the summary stamp is new; save 0; the reload has both; reviewed; the second save is 0.
  CHECK(run.lines == std::vector<std::string>{"0", "1", "1", "0", "2", "1", "0"});
  // /b/two was marked first and is written after /a/one: the order is the path order, not the order of the calls.
  CHECK(metadataText(folder) == Sorted);
}

TEST_CASE("saving metadata that the file already holds leaves the file alone") {
  const std::filesystem::path folder = project("unchanged");
  writeFile(folder / ".ps" / "metadata.json", Sorted);
  const auto before = std::filesystem::last_write_time(folder / ".ps" / "metadata.json");
  const Run run = runScenario(folder, "round_trip");
  CHECK_MESSAGE(run.status == 0, run.error);
  CHECK(metadataText(folder) == Sorted);
  CHECK(std::filesystem::last_write_time(folder / ".ps" / "metadata.json") == before);
}

TEST_CASE(
    "a respelled definition stays reviewed, an edited one does not, another scheme is reported") {
  const std::filesystem::path folder = project("states");
  writeFile(folder / ".ps" / "metadata.json", Sorted);
  const Run run = runScenario(folder, "states");
  CHECK_MESSAGE(run.status == 0, run.error);
  // reviewed, changed, scheme changed, unreviewed; isReviewed true, false, false; a new summary text takes the stamp
  // (true) and the stamp is then hash-now, not hash-one (false); another new text takes it again (true, true).
  CHECK(run.lines ==
        std::vector<std::string>{"1", "1", "1", "1", "1", "0", "0", "1", "0", "1", "1"});
}

TEST_CASE("a metadata file of another formatVersion is a named error and is never overwritten") {
  const std::filesystem::path folder = project("version");
  const std::string future = "{\n\"definitions\": {\n},\n\"formatVersion\": 2\n}\n";
  writeFile(folder / ".ps" / "metadata.json", future);
  const Run run = runScenario(folder, "unreadable");
  CHECK_MESSAGE(run.status == 0, run.error);
  // Not usable (problem set), the save writes nothing and says -1.
  CHECK(run.lines == std::vector<std::string>{"0", "1", "-1"});
  CHECK(metadataText(folder) == future);
}

TEST_CASE("a metadata file that is not JSON is a named error and is never overwritten") {
  const std::filesystem::path folder = project("damaged");
  const std::string damaged = "{\"definitions\": {<<<<<<< ours\n";
  writeFile(folder / ".ps" / "metadata.json", damaged);
  const Run run = runScenario(folder, "unreadable");
  CHECK_MESSAGE(run.status == 0, run.error);
  CHECK(run.lines == std::vector<std::string>{"0", "1", "-1"});
  CHECK(metadataText(folder) == damaged);
}

TEST_CASE("edits to different definitions change different lines, so a text merge keeps both") {
  const std::filesystem::path first = project("merge_first");
  const std::filesystem::path second = project("merge_second");
  writeFile(first / ".ps" / "metadata.json", Sorted);
  writeFile(second / ".ps" / "metadata.json", Sorted);
  CHECK(runScenario(first, "edit_first").status == 0);
  CHECK(runScenario(second, "edit_second").status == 0);
  const std::vector<std::string> base = linesOf(Sorted);
  const std::vector<std::string> a = linesOf(metadataText(first));
  const std::vector<std::string> b = linesOf(metadataText(second));
  REQUIRE(a.size() == base.size());
  REQUIRE(b.size() == base.size());
  std::vector<size_t> changedByA;
  std::vector<size_t> changedByB;
  for (size_t i = 0; i < base.size(); ++i) {
    if (a[i] != base[i]) {
      changedByA.push_back(i);
    }
    if (b[i] != base[i]) {
      changedByB.push_back(i);
    }
  }
  // One line each, and not the same line: a line-based merge of the two has no conflict.
  REQUIRE(changedByA.size() == 1);
  REQUIRE(changedByB.size() == 1);
  CHECK(changedByA[0] != changedByB[0]);
}

TEST_SUITE_END();
