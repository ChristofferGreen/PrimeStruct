#pragma once

#include <string>

namespace primec {
struct Options;

// Reads the value of `--test-seed` (any unsigned number), `--test-trials` (1 to 1000000) or `--prove-rlimit` (a positive
// number) into `out`; `--prove-solver` takes any text. False with `error`
// set for a value that is not a number or is out of range.
bool parseTestCountFlag(const std::string &flag, const char *text, Options &out, std::string &error);

} // namespace primec
