#pragma once

// The proof cache of `primec --prove`: the answers a solver gave to a script, kept in `<project>/.ps/proof-cache/` under
// the hash of the canonical script, the solver version and the step budget. A script is built from the function's own
// body and the contracts (never the bodies) of what it calls, so editing a helper's body leaves its callers' scripts, and
// so their cache entries, unchanged.

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace primec::prove {

// The script without its comment lines and trailing blanks. Names in a script are numbered in order of creation, so the
// canonical text is a function of what the script asks, not of where its function is written or how it is described.
std::string canonicalScript(const std::string &script);

// 64 hex digits: SHA-256 over the canonical script, the solver version and the budget.
std::string proofCacheKey(const std::string &script, const std::string &solverVersion, uint64_t rlimit);

class ProofCache {
public:
  explicit ProofCache(std::filesystem::path directory) : directory_(std::move(directory)) {}
  // The cached answers of `key`; false when there is no entry, or it is damaged, or does not hold `expected` answers.
  bool lookup(const std::string &key, size_t expected, std::vector<std::string> &answers) const;
  // Writes the entry to a temporary file and renames it into place, so a reader sees all of it or none. A failure to
  // write is ignored: the cache is an optimization.
  void store(const std::string &key, const std::vector<std::string> &answers) const;

private:
  std::filesystem::path directory_;
};

} // namespace primec::prove
