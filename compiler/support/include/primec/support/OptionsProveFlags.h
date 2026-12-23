#pragma once

#include <string>

namespace primec {
struct Options;

enum class ProveFlagResult {
  NotProveFlag, // `arg` is not a prove value flag; the caller goes on with its other flags
  Consumed,     // the flag (and its value, advancing `index`) was read into `out`
  Error,        // the flag is malformed; `error` says why
};

// The prove value flags of primec: `--prove-rlimit`, `--prove-solver`, and `--prove-jobs`.
// `arg` is argv[index]; a flag with a separate value reads argv[index + 1] and advances `index` past it.
ProveFlagResult parseProveFlag(
    const std::string &arg, int argc, char **argv, int &index, Options &out, std::string &error);

} // namespace primec
