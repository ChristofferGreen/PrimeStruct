#pragma once

// `primec bind` and the header-driven foreign library step (docs/architecture/FfiPlan.md, sections 5 and 6): the
// compiler never links libclang. The optional `primec-bindgen` executable, built next to `primec` when CMake finds
// libclang, reads the C header and prints the `[extern]` declarations; this unit only starts it.

#include "primec/pipeline/BuildGraphJson.h"
#include "primec/pipeline/BuildRunner.h"

#include <string>
#include <vector>

namespace primec {

// The `primec-bindgen` next to the compiler at `primecPath`.
std::string bindgenExecutablePath(const std::string &primecPath);

// `primec bind <args>`: replaces the process with `primec-bindgen <args>`. Returns an exit status only when the tool
// cannot be started (it was not built because libclang was not found).
int runBindCommand(const std::string &primecPath, const std::vector<std::string> &arguments);

// The command line of `primec-bindgen` for a foreign library step that has a header and no bindings file, writing
// `outputPath`. The policies of the step (`prefixStrip`, `handle`, `pure`, `only`, `effects`) become flags.
std::vector<std::string> bindgenStepArguments(const BuildStep &step,
                                              const BuildRunSettings &settings,
                                              const std::string &outputPath);

// Generates the bindings of `step` into `outDir/<name>.bindings.prime` and returns that path in `outputPath`.
bool generateForeignBindings(const BuildStep &step,
                             const BuildRunSettings &settings,
                             std::string &outputPath,
                             std::string &diagnostics);

} // namespace primec
