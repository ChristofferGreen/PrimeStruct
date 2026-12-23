#pragma once

#include <string>
#include <vector>

namespace primec_bindgen {

struct ProcessResult {
  int exitCode = -1;
  std::string output;
  std::string errorOutput;
};

// Executes args[0] directly (without invoking a shell) with stdin connected to the null device.
// When mergeStderr is true, stderr is merged into stdout and returned in result.output.
// Otherwise stdout and stderr are captured separately in result.output and result.errorOutput.
// Returns false if spawning the process fails (exitCode == -1, errorOutput holds the reason).
bool runProcess(const std::vector<std::string> &args, bool mergeStderr, ProcessResult &result);

} // namespace primec_bindgen
