#pragma once

// The instruction hit counts of a test run, per definition (docs/spec/integration-and-tooling.md, Tests). Each run adds
// the hits of one test's module. An instruction belongs to the definition whose source span holds the position the
// module's source map gives it, so code a definition had inlined into a test still counts for the definition. The
// document lists, for every definition asked for, how many of its instructions ran at least once, how many it has, how
// often they ran and which tests reached it. An instruction is known across modules by its source position and its
// place among the instructions of that position.

#include "primec/ir/Ir.h"
#include "primec/runtime/VmTestRunner.h"

#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace primec {

// Where a definition lies in its source file (the file as the IR's source map names it).
struct CoverageDefinition {
  std::string path;
  std::string file;
  int line = 0;
  int column = 0;
  int endLine = 0;
  int endColumn = 0;
};

class TestCoverage {
public:
  explicit TestCoverage(std::vector<CoverageDefinition> definitions);

  // Adds the hits of `run`, the run of `test` over `module`.
  void addRun(const std::string &test, const IrModule &module, const VmTestRunResult &run);

  // The paths of the definitions no run held an instruction of, so their size is not known yet.
  std::vector<std::string> unsizedPaths() const;

  // Adds the instructions of `module`, which no test ran, to the definitions that have none yet: they get a size and
  // no hits. A definition some run already counted keeps what the runs gave it.
  void addUnrunInstructions(const IrModule &module);

  // The JSON document: `coverageVersion`, the tests that ran and, for each definition (sorted by path), `reached`,
  // `total` (null when no test's module holds an instruction of it), `hits` and the `tests` that reached it.
  std::string toJson(const std::vector<std::string> &tests) const;

private:
  using InstructionKey = std::tuple<std::string, uint32_t, uint32_t, size_t>;
  struct DefinitionHits {
    std::map<InstructionKey, uint64_t> instructions;
    std::set<std::string> tests;
  };
  // Calls `visit(definitionIndex, key, instructionIndex, functionIndex)` for each instruction of `module` that lies in
  // a definition, in module order.
  template <typename Visit> void forEachInstruction(const IrModule &module, Visit visit);
  // The index of the innermost definition whose span holds the position, or -1.
  int definitionAt(const std::string &file, uint32_t line, uint32_t column) const;

  std::vector<CoverageDefinition> definitions_;
  std::vector<DefinitionHits> hits_;
};

} // namespace primec
