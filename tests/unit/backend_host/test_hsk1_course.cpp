// The HSK 1 tutor's course data (examples/apps/hsk1_tutor/course/*.json loaded by course_load.prime, docs/Hsk1TutorPlan.md) on the VM: the validator
// accepts the shipped course (acyclic graph, existing prerequisites, items on existing skills and vocabulary, no scored
// item before its words are introduced, every skill with checks, remediation and withheld items), rejects broken data
// (tests/fixtures/hsk1/broken_course.prime), and the coverage audit reports what is taught, practised and still a gap.
// The engine (examples/apps/hsk1_tutor/engine_*.prime, TODO-6402) has its own checks in engine_check.prime.
#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

TEST_SUITE_BEGIN("primestruct.backend.hsk1_course");

namespace {
const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
// primevm is built next to primec.
const std::string Primevm =
    (std::filesystem::path(PRIMESTRUCT_PRIMEC_PATH).parent_path() / "primevm").string();

struct CourseRun {
  int exitCode = -1;
  std::string output;
};

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

// Runs the program at `relative` (a path from the repository root) on the VM, with the repository root as the working
// folder because the programs read the JSON course files from examples/apps/hsk1_tutor/course by relative path (the VM has
// no /std/os; /std/file opens a literal path). Collects what it writes to standard output (the programs write it through
// /dev/stdout, so it is read from a redirected file).
CourseRun runProgram(const std::string &relative, const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("hsk1_course");
  std::filesystem::create_directories(dir);
  const std::string out = (dir / (name + ".out")).string();
  const int status = std::system(
      ("cd '" + SourceDir + "' && '" + Primevm + "' '" + relative + "' > '" + out + "' 2>&1")
          .c_str());
  CourseRun run;
  run.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  run.output = readFile(out);
  return run;
}

bool hasLine(const std::string &output, const std::string &line) {
  return output.find("\n" + line + "\n") != std::string::npos || output.rfind(line + "\n", 0) == 0;
}
} // namespace

TEST_CASE("the HSK 1 course data validates") {
  const CourseRun run = runProgram("examples/apps/hsk1_tutor/course_check.prime", "check");
  CHECK_MESSAGE(run.exitCode == 0,
                "the validator found " << run.exitCode << " problems:\n"
                                       << run.output);
}

TEST_CASE("the HSK 1 course validator rejects broken data") {
  const CourseRun run = runProgram("tests/fixtures/hsk1/broken_course.prime", "broken");
  CHECK_MESSAGE(run.exitCode == 0,
                "broken case " << run.exitCode << " was accepted:\n"
                               << run.output);
}

TEST_CASE("the HSK 1 coverage audit counts taught and practised words and lists the gaps") {
  const CourseRun run = runProgram("examples/apps/hsk1_tutor/course_check.prime", "coverage");
  // The syllabus has 300 entries and the inventory lists all of them (compared with the official text, TODO-6407);
  // the words, points and characters no lesson or item reaches yet are gaps until TODO-6408 and TODO-6409.
  CHECK(run.output.find("vocabulary entries in the syllabus: 300\n") != std::string::npos);
  CHECK(run.output.find("vocabulary entries listed: 300\n") != std::string::npos);
  CHECK(run.output.find("vocabulary entries not listed yet: 0\n") != std::string::npos);
  CHECK(run.output.find("recognition characters: 246\n") != std::string::npos);
  CHECK(hasLine(run.output, "gap vocabulary-not-taught 爱"));
  CHECK(hasLine(run.output, "gap task T-work"));
  // The location branch is authored in full: its words are taught and practised.
  for (const char *word : {"在", "上", "下", "里", "哪儿", "有", "这", "那", "的"}) {
    CHECK_MESSAGE(!hasLine(run.output, std::string("gap vocabulary-not-taught ") + word), word);
    CHECK_MESSAGE(!hasLine(run.output, std::string("gap vocabulary-not-practised ") + word), word);
  }
  // A grammar point nothing practises yet is reported as a gap rather than hidden.
  CHECK(hasLine(run.output, "gap grammar G-ye-dou"));
}

TEST_CASE("the HSK 1 JSON course loads to the former data and a broken file names the file and the "
          "entry") {
  // load_check.prime prints one "FAIL <name>" line per failed check and exits with their number.
  const CourseRun run = runProgram("examples/apps/hsk1_tutor/load_check.prime", "load");
  CHECK_MESSAGE(run.exitCode == 0, "loader checks failed:\n" << run.output);
}

TEST_CASE("the HSK 1 tutor engine passes its rule, grading, tutor, state and chooser checks") {
  // engine_check.prime prints one "FAIL <name>" line per failed check and exits with their number.
  const CourseRun run = runProgram("examples/apps/hsk1_tutor/engine_check.prime", "engine");
  CHECK_MESSAGE(run.exitCode == 0, "engine checks failed:\n" << run.output);
}

TEST_CASE("the StepByStep pages show Today, the Skill Map, the text map, the state page and the "
          "stylesheet") {
  // web_check.prime builds each page from a course and a learner and prints one "FAIL <name>" line per failed check.
  const CourseRun run = runProgram("examples/apps/hsk1_tutor/web_check.prime", "web");
  CHECK_MESSAGE(run.exitCode == 0, "web checks failed:\n" << run.output);
}

TEST_CASE("the StepByStep Tutor and Find my level pages ask one question and withhold placement "
          "feedback") {
  // web_tutor_check.prime builds the question pages and runs a placement; it prints one "FAIL <name>" line per failure.
  const CourseRun run = runProgram("examples/apps/hsk1_tutor/web_tutor_check.prime", "tutor");
  CHECK_MESSAGE(run.exitCode == 0, "tutor checks failed:\n" << run.output);
}

TEST_CASE("the StepByStep final assessment is gated, withholds feedback, resumes without duplicate "
          "credit and scores a pass and a weak skill, and the coverage audit page searches") {
  // assessment_check.prime plays whole attempts and prints one "FAIL <name>" line per failed check.
  const CourseRun run = runProgram("examples/apps/hsk1_tutor/assessment_check.prime", "assessment");
  CHECK_MESSAGE(run.exitCode == 0, "assessment checks failed:\n" << run.output);
}

TEST_SUITE_END();
