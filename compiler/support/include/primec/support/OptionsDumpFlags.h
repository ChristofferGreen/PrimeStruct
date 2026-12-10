#pragma once

#include <string>

namespace primec {
struct Options;

// The value of `--dump-instance`: a decimal number from 0 that fits an int. False for anything else.
bool parseDumpInstance(const std::string &text, int &out);

// What can only be checked once every flag is read (docs/spec/integration-and-tooling.md, Dump one definition):
// `--dump-instance` needs `--dump-definition`, the path starts with `/`, and the flags filter the `ast-semantic` and
// `ir-lowered` dumps only.
bool validateDumpDefinitionFlags(const Options &out, std::string &error);

} // namespace primec
