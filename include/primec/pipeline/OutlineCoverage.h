#pragma once

// The coverage a program's outline can merge (`primec --emit=outline --coverage <file>`, docs/spec/integration-and-tooling.md,
// Program Outline): the document `primec --test --emit-coverage` writes, read back as the instructions reached per definition
// and the tests that reached them.

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace primec {

struct OutlineCoverageEntry {
  // How many instructions of the definition ran at least once, and how many it has (unknown when no module held one).
  uint64_t reached = 0;
  std::optional<uint64_t> total;
  // The paths of the tests that reached the definition, sorted.
  std::vector<std::string> tests;
};

struct OutlineCoverage {
  // By definition path.
  std::map<std::string, OutlineCoverageEntry> definitions;
};

// Reads the coverage document `json`. False with `error` set when it is not one (not JSON, another `coverageVersion`, a
// definition without a `path`).
bool readOutlineCoverage(const std::string &json, OutlineCoverage &out, std::string &error);

// Reads the file at `path` with `readOutlineCoverage`.
bool loadOutlineCoverage(const std::string &path, OutlineCoverage &out, std::string &error);

// Adds `more` to `into`: the instructions reached and the totals add up (the total is unknown only when both are), the
// tests are united.
void addOutlineCoverage(OutlineCoverageEntry &into, const OutlineCoverageEntry &more);

} // namespace primec
