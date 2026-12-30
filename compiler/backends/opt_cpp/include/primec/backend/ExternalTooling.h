#pragma once

#include "primec/backend/IrToOptCppShards.h"
#include "primec/support/ProcessRunner.h"

#include <filesystem>
#include <string>
#include <vector>

namespace primec {

bool commandSucceeds(const ProcessRunner &runner, const std::vector<std::string> &args);

bool findSpirvCompiler(const ProcessRunner &runner, std::string &toolName);

bool compileSpirv(const ProcessRunner &runner,
                  const std::string &toolName,
                  const std::filesystem::path &inputPath,
                  const std::filesystem::path &outputPath);

// `linkArgs` (--link-arg) go after the generated source and the output option: host libraries,
// library search paths, or further sources that define the program's `[host]` functions.
bool compileCppExecutable(const ProcessRunner &runner,
                          const std::filesystem::path &cppPath,
                          const std::filesystem::path &outputPath,
                          const std::vector<std::string> &linkArgs = {});

// The -O0 compile with `precompiledHeader` (empty: none). When the compile with the header fails, it is
// repeated without it, so a header built by another compiler cannot fail a build.
bool compileCppExecutableWithPrecompiledHeader(const ProcessRunner &runner,
                                               const std::filesystem::path &cppPath,
                                               const std::filesystem::path &outputPath,
                                               const std::filesystem::path &precompiledHeader,
                                               const std::vector<std::string> &linkArgs = {});

// Compiles generated C++ at host optimization level `optimizationLevel` (0..3)
// with floating-point contraction disabled, so results match the VM's separate
// IEEE operations. Used for the optexe emit kind, whose output is meant to be
// fast; compileCppExecutable keeps -O0 for the stack-machine emitter.
bool compileCppExecutableOptimized(const ProcessRunner &runner,
                                   const std::filesystem::path &cppPath,
                                   const std::filesystem::path &outputPath,
                                   int optimizationLevel,
                                   const std::vector<std::string> &linkArgs = {});

// The same compile with the precompiled header of the runtime headers kept in `headerCacheDir`
// (primec/backend/CppPrecompiledHeader.h); an empty directory compiles without one. A header the compiler
// refuses is removed, so it is built again by the next compile.
bool compileCppExecutableOptimizedWithHeaderCache(const ProcessRunner &runner,
                                                  const std::filesystem::path &cppPath,
                                                  const std::filesystem::path &outputPath,
                                                  int optimizationLevel,
                                                  const std::filesystem::path &headerCacheDir,
                                                  const std::vector<std::string> &linkArgs = {});

// Writes `sharded` units to a temporary directory, compiles `runtime.cpp` and each
// `shard_<i>.cpp` in parallel (`-c -o`), and links all object files into `outputPath`.
// Compile-only flags (`-I`, `-isystem`, `-D`, `-F`, `-iquote`) are extracted from `linkArgs`
// for the `-c` steps; all `linkArgs` are passed to the final link step.
bool compileCppShardedExecutableOptimized(const ProcessRunner &runner,
                                          const OptCppShardedModule &sharded,
                                          const std::filesystem::path &outputPath,
                                          int optimizationLevel,
                                          const std::vector<std::string> &linkArgs,
                                          std::string &error);

} // namespace primec
