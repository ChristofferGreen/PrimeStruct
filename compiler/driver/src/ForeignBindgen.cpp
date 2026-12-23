#include "primec/pipeline/ForeignBindgen.h"

#include <cstdio>
#include <filesystem>
#include <system_error>

#if !defined(_WIN32) && !defined(PRIMESTRUCT_NO_PROCESS)
#include <unistd.h>
#endif

namespace primec {

std::string bindgenExecutablePath(const std::string &primecPath) {
  return (std::filesystem::path(primecPath).parent_path() / "primec-bindgen").string();
}

int runBindCommand(const std::string &primecPath, const std::vector<std::string> &arguments) {
  const std::string tool = bindgenExecutablePath(primecPath);
  std::error_code ec;
  if (!std::filesystem::exists(tool, ec)) {
    std::fprintf(
        stderr,
        "primec bind: primec-bindgen was not built (CMake found no libclang); expected it at %s\n",
        tool.c_str());
    return 1;
  }
#if !defined(_WIN32) && !defined(PRIMESTRUCT_NO_PROCESS)
  std::vector<char *> argv;
  argv.push_back(const_cast<char *>(tool.c_str()));
  for (const std::string &argument : arguments) {
    argv.push_back(const_cast<char *>(argument.c_str()));
  }
  argv.push_back(nullptr);
  ::execv(tool.c_str(), argv.data());
  std::fprintf(stderr, "primec bind: cannot start %s\n", tool.c_str());
  return 1;
#else
  std::fprintf(stderr, "primec bind: not supported on this platform\n");
  return 1;
#endif
}

std::vector<std::string> bindgenStepArguments(const BuildStep &step,
                                              const BuildRunSettings &settings,
                                              const std::string &outputPath) {
  std::vector<std::string> arguments;
  arguments.push_back(bindgenExecutablePath(settings.primecPath));
  arguments.push_back(step.foreignHeader);
  arguments.push_back("-o");
  arguments.push_back(outputPath);
  arguments.push_back("--namespace");
  arguments.push_back(step.name);
  if (!step.foreignLinkLibs.empty()) {
    arguments.push_back("--lib");
    arguments.push_back(step.foreignLinkLibs.front());
  }
  if (!step.foreignPrefix.empty()) {
    arguments.push_back("--prefix-strip");
    arguments.push_back(step.foreignPrefix);
  }
  for (const std::string &handle : step.foreignHandles) {
    arguments.push_back("--handle");
    arguments.push_back(handle);
  }
  for (const std::string &name : step.foreignPure) {
    arguments.push_back("--pure");
    arguments.push_back(name);
  }
  for (const std::string &name : step.foreignOnly) {
    arguments.push_back("--only");
    arguments.push_back(name);
  }
  for (const std::string &name : step.foreignInstantiations) {
    arguments.push_back("--instantiate");
    arguments.push_back(name);
  }
  for (const std::string &entry : step.foreignEffects) {
    if (entry.find(':') != std::string::npos) {
      arguments.push_back("--effects");
      arguments.push_back(entry);
    }
  }
  if (step.foreignInferEffects || step.foreignVerifyEffects) {
    for (const std::string &source : step.foreignSources) {
      arguments.push_back("--source");
      arguments.push_back(source);
    }
  }
  if (step.foreignInferEffects) {
    arguments.push_back("--infer-effects");
  }
  if (step.foreignVerifyEffects) {
    arguments.push_back("--verify-effects");
  }
  if (step.foreignCpp) {
    arguments.push_back("--c++");
  }
  if (!step.foreignStd.empty()) {
    arguments.push_back("--std");
    arguments.push_back(step.foreignStd);
  }
  for (const std::string &dir : step.foreignIncludeDirs) {
    arguments.push_back("-I" + dir);
  }
  const std::string headerDir = std::filesystem::path(step.foreignHeader).parent_path().string();
  if (!headerDir.empty()) {
    arguments.push_back("-I" + headerDir);
    arguments.push_back("--include");
    arguments.push_back(std::filesystem::path(step.foreignHeader).filename().string());
  }
  return arguments;
}

bool generateForeignBindings(const BuildStep &step,
                             const BuildRunSettings &settings,
                             std::string &outputPath,
                             std::string &diagnostics) {
  std::error_code ec;
  const std::filesystem::path outDir =
      std::filesystem::path(settings.outDir).is_absolute()
          ? std::filesystem::path(settings.outDir)
          : std::filesystem::path(settings.projectDir) / settings.outDir;
  std::filesystem::create_directories(outDir, ec);
  outputPath = (outDir / (step.name + ".bindings.prime")).string();
  const std::vector<std::string> arguments = bindgenStepArguments(step, settings, outputPath);
  if (!std::filesystem::exists(arguments.front(), ec)) {
    diagnostics = "primec-bindgen was not built (CMake found no libclang), so the header " +
                  step.foreignHeader + " of " + step.id +
                  " cannot be read; write the bindings and pass bindings(path)\n";
    return false;
  }
  std::string out;
  std::string err;
  const int status = runProgramCaptured(arguments, settings.projectDir, out, err);
  if (status != 0) {
    diagnostics = err + out + "primec-bindgen failed for " + step.id + "\n";
    return false;
  }
  return true;
}

} // namespace primec
