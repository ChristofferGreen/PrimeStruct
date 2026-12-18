#pragma once

// The inputs of a foreign library step beyond what the compiler reads (docs/architecture/FfiPlan.md, section 4.2): the
// header the library is declared by and every file it includes, found by the host C++ compiler's preprocessor. The
// runner records them next to the step's `.deps`, so editing a watched header runs the step again and an unrelated
// edit does not.

#include "primec/pipeline/BuildGraphJson.h"

#include <string>
#include <vector>

namespace primec {

// Splits the output of `clang++ -MM` (`name.o: header.h \` continued lines, a space in a path escaped with a backslash)
// into the dependency paths, leaving out the target.
std::vector<std::string> parseMakeDependencies(const std::string &text);

// The absolute paths of `step.foreignHeader` and the files it includes, looked up from `projectDir`. When the
// preprocessor cannot run or fails, only the header itself (when it exists). Empty for a step without a header.
// The preprocessor writes its list to `scratchFile`, which is removed afterwards.
std::vector<std::string> foreignHeaderDependencies(const BuildStep &step,
                                                   const std::string &projectDir,
                                                   const std::string &scratchFile);

} // namespace primec
