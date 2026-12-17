#pragma once

#include <string>

namespace primec {
struct Options;

// The flags that change how the IR is lowered, each a switch with no value: `--ir-inline` (inline real calls into their
// callers) and `--c-layout-structs` (keep flat `layout(c)` struct locals in C layout, for `--emit=optcpp|optexe`).
// Sets the matching field of `out` and returns true when `arg` is one of them.
bool parseLoweringFlag(const std::string &arg, Options &out);

} // namespace primec
