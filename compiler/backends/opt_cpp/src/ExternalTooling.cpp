#include "primec/backend/ExternalTooling.h"

#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/backend/CppPrecompiledHeader.h"
#include "primec/support/TempPaths.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace primec {

bool commandSucceeds(const ProcessRunner &runner, const std::vector<std::string> &args) {
  return runner.run(args) == 0;
}

bool findSpirvCompiler(const ProcessRunner &runner, std::string &toolName) {
  if (commandSucceeds(runner, {"glslangValidator", "-v"})) {
    toolName = "glslangValidator";
    return true;
  }
  if (commandSucceeds(runner, {"glslc", "--version"})) {
    toolName = "glslc";
    return true;
  }
  return false;
}

bool compileSpirv(const ProcessRunner &runner,
                  const std::string &toolName,
                  const std::filesystem::path &inputPath,
                  const std::filesystem::path &outputPath) {
  std::vector<std::string> args;
  if (toolName == "glslangValidator") {
    args = {"glslangValidator", "-V", "-S", "comp", inputPath.string(), "-o", outputPath.string()};
  } else if (toolName == "glslc") {
    args = {"glslc", "-fshader-stage=compute", inputPath.string(), "-o", outputPath.string()};
  } else {
    return false;
  }
  return commandSucceeds(runner, args);
}

bool compileCppExecutableWithPrecompiledHeader(const ProcessRunner &runner,
                                               const std::filesystem::path &cppPath,
                                               const std::filesystem::path &outputPath,
                                               const std::filesystem::path &precompiledHeader,
                                               const std::vector<std::string> &linkArgs) {
  const auto compile = [&](bool usePrecompiledHeader) {
    std::vector<std::string> args = {"clang++", "-std=c++23", "-O0"};
    if (usePrecompiledHeader) {
      args.push_back("-include-pch");
      args.push_back(precompiledHeader.string());
    }
    args.push_back(cppPath.string());
    args.push_back("-o");
    args.push_back(outputPath.string());
    args.insert(args.end(), linkArgs.begin(), linkArgs.end());
    return commandSucceeds(runner, args);
  };
  if (precompiledHeader.empty()) {
    return compile(false);
  }
  // A header made by another compiler is refused ("built from a different branch"); the compile is repeated
  // without it, so a stale header costs time and never a failed build.
  return compile(true) || compile(false);
}

bool compileCppExecutable(const ProcessRunner &runner,
                          const std::filesystem::path &cppPath,
                          const std::filesystem::path &outputPath,
                          const std::vector<std::string> &linkArgs) {
  std::filesystem::path precompiledHeader;
#if defined(PRIMEC_GENERATED_CPP_PCH_PATH)
  // Precompiled header for the fixed stdlib #includes the generated code always starts with (see
  // compiler/backends/opt_cpp/src/GeneratedCppRuntimePreamble.h). Left out when it was not built or is missing on disk.
  if (std::filesystem::exists(PRIMEC_GENERATED_CPP_PCH_PATH)) {
    precompiledHeader = PRIMEC_GENERATED_CPP_PCH_PATH;
  }
#endif
  return compileCppExecutableWithPrecompiledHeader(
      runner, cppPath, outputPath, precompiledHeader, linkArgs);
}

bool compileCppExecutableOptimizedWithHeaderCache(const ProcessRunner &runner,
                                                  const std::filesystem::path &cppPath,
                                                  const std::filesystem::path &outputPath,
                                                  int optimizationLevel,
                                                  const std::filesystem::path &headerCacheDir,
                                                  const std::vector<std::string> &linkArgs) {
  const int level = optimizationLevel < 0 ? 0 : (optimizationLevel > 3 ? 3 : optimizationLevel);
  const std::vector<std::string> flags = {
      "-std=c++23", "-O" + std::to_string(level), "-ffp-contract=off", "-pthread"};
  const auto compile = [&](const std::filesystem::path &precompiledHeader) {
    std::vector<std::string> args = {"clang++"};
    args.insert(args.end(), flags.begin(), flags.end());
    if (!precompiledHeader.empty()) {
      args.push_back("-include-pch");
      args.push_back(precompiledHeader.string());
    }
    args.push_back(cppPath.string());
    args.push_back("-o");
    args.push_back(outputPath.string());
    args.insert(args.end(), linkArgs.begin(), linkArgs.end());
    return commandSucceeds(runner, args);
  };
  // The runtime's standard headers are most of the compile of a small program (compiler/backends/opt_cpp/include/primec/backend/CppPrecompiledHeader.h).
  // The header is cached under a key of the compiler, the flags and the header text, so a stale one is never
  // used; a compile that fails with it is repeated without it, so it can only ever save time.
  const char *disabled = std::getenv("PRIMEC_OPTEXE_PCH");
  if (!headerCacheDir.empty() && (disabled == nullptr || std::string(disabled) != "0") &&
      linkArgsAllowPrecompiledHeader(linkArgs)) {
    const std::filesystem::path precompiledHeader =
        ensureCppPrecompiledHeader(runner, headerCacheDir, flags, optCppRuntimeHeaders());
    if (!precompiledHeader.empty()) {
      if (compile(precompiledHeader)) {
        return true;
      }
      if (compile({})) {
        // The program compiles, so the header was refused: it goes, and the next compile builds it again
        // instead of paying for a refused compile every time.
        std::error_code ec;
        std::filesystem::remove(precompiledHeader, ec);
        return true;
      }
      return false;
    }
  }
  return compile({});
}

bool compileCppExecutableOptimized(const ProcessRunner &runner,
                                   const std::filesystem::path &cppPath,
                                   const std::filesystem::path &outputPath,
                                   int optimizationLevel,
                                   const std::vector<std::string> &linkArgs) {
#if defined(PRIMEC_OPTEXE_PCH_DIR)
  // Inside the build directory, never outside the checkout.
  const std::filesystem::path headerCacheDir = PRIMEC_OPTEXE_PCH_DIR;
#else
  const std::filesystem::path headerCacheDir;
#endif
  return compileCppExecutableOptimizedWithHeaderCache(
      runner, cppPath, outputPath, optimizationLevel, headerCacheDir, linkArgs);
}

namespace {

bool writeShardFile(const std::filesystem::path &path, const std::string &contents) {
  std::ofstream out(path, std::ios::binary);
  if (!out.is_open()) {
    return false;
  }
  out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
  return static_cast<bool>(out);
}

std::vector<std::string> extractCompileFlags(const std::vector<std::string> &linkArgs) {
  std::vector<std::string> compileFlags;
  for (size_t i = 0; i < linkArgs.size(); ++i) {
    const std::string &arg = linkArgs[i];
    if (arg == "-I" || arg == "-isystem" || arg == "-D" || arg == "-F" || arg == "-iquote") {
      compileFlags.push_back(arg);
      if (i + 1 < linkArgs.size()) {
        compileFlags.push_back(linkArgs[++i]);
      }
      continue;
    }
    if (arg.starts_with("-I") || arg.starts_with("-isystem") || arg.starts_with("-D") ||
        arg.starts_with("-F") || arg.starts_with("-iquote")) {
      compileFlags.push_back(arg);
    }
  }
  return compileFlags;
}

struct TempDirGuard {
  std::filesystem::path path;
  ~TempDirGuard() {
    if (!path.empty()) {
      std::error_code ec;
      std::filesystem::remove_all(path, ec);
    }
  }
};

} // namespace

bool compileCppShardedExecutableOptimized(const ProcessRunner &runner,
                                          const OptCppShardedModule &sharded,
                                          const std::filesystem::path &outputPath,
                                          int optimizationLevel,
                                          const std::vector<std::string> &linkArgs,
                                          std::string &error) {
  error.clear();
  const std::filesystem::path tempDir = primecUniqueTempFile("optexe_shards", "");
  std::error_code ec;
  if (!std::filesystem::create_directories(tempDir, ec) && ec) {
    error = "Failed to create shard temporary directory: " + tempDir.string();
    return false;
  }
  TempDirGuard guard{tempDir};

  if (!writeShardFile(tempDir / "shared.hpp", sharded.sharedHeader)) {
    error = "Failed to write shard header: " + (tempDir / "shared.hpp").string();
    return false;
  }

  struct CompileUnit {
    std::string label;
    std::filesystem::path cppPath;
    std::filesystem::path objPath;
  };
  std::vector<CompileUnit> units;
  units.reserve(1 + sharded.funcUnits.size());
  {
    const std::filesystem::path runtimeCpp = tempDir / "runtime.cpp";
    const std::filesystem::path runtimeObj = tempDir / "runtime.o";
    if (!writeShardFile(runtimeCpp, sharded.runtimeUnit)) {
      error = "Failed to write shard runtime unit: " + runtimeCpp.string();
      return false;
    }
    units.push_back({"runtime.cpp", runtimeCpp, runtimeObj});
  }
  for (size_t i = 0; i < sharded.funcUnits.size(); ++i) {
    const std::string name = "shard_" + std::to_string(i);
    const std::filesystem::path shardCpp = tempDir / (name + ".cpp");
    const std::filesystem::path shardObj = tempDir / (name + ".o");
    if (!writeShardFile(shardCpp, sharded.funcUnits[i])) {
      error = "Failed to write shard unit: " + shardCpp.string();
      return false;
    }
    units.push_back({name + ".cpp", shardCpp, shardObj});
  }

  const int level = optimizationLevel < 0 ? 0 : (optimizationLevel > 3 ? 3 : optimizationLevel);
  const std::vector<std::string> baseFlags = {
      "-std=c++23", "-O" + std::to_string(level), "-ffp-contract=off", "-pthread"};
  const std::vector<std::string> extraCompileFlags = extractCompileFlags(linkArgs);

  const unsigned hw = std::thread::hardware_concurrency();
  const size_t maxWorkers = std::max<size_t>(1u, hw == 0 ? 4u : static_cast<size_t>(hw));
  const size_t workerCount = std::min(units.size(), maxWorkers);

  std::atomic<size_t> nextIndex{0};
  std::atomic<bool> failed{false};
  std::mutex errorMutex;
  std::string firstError;

  std::vector<std::thread> workers;
  workers.reserve(workerCount);
  for (size_t w = 0; w < workerCount; ++w) {
    workers.emplace_back([&]() {
      for (;;) {
        if (failed.load(std::memory_order_relaxed)) {
          return;
        }
        const size_t idx = nextIndex.fetch_add(1, std::memory_order_relaxed);
        if (idx >= units.size()) {
          return;
        }
        const CompileUnit &unit = units[idx];
        std::vector<std::string> args = {"clang++"};
        args.insert(args.end(), baseFlags.begin(), baseFlags.end());
        args.push_back("-I" + tempDir.string());
        args.insert(args.end(), extraCompileFlags.begin(), extraCompileFlags.end());
        args.push_back("-c");
        args.push_back(unit.cppPath.string());
        args.push_back("-o");
        args.push_back(unit.objPath.string());
        if (!commandSucceeds(runner, args)) {
          failed.store(true, std::memory_order_relaxed);
          std::lock_guard<std::mutex> lock(errorMutex);
          if (firstError.empty()) {
            firstError = "Failed to compile shard " + unit.label;
          }
          return;
        }
      }
    });
  }
  for (std::thread &worker : workers) {
    worker.join();
  }
  if (failed.load()) {
    error = firstError.empty() ? "Failed to compile output executable shards" : firstError;
    return false;
  }

  std::vector<std::string> linkCmd = {"clang++"};
  linkCmd.insert(linkCmd.end(), baseFlags.begin(), baseFlags.end());
  for (const CompileUnit &unit : units) {
    linkCmd.push_back(unit.objPath.string());
  }
  linkCmd.push_back("-o");
  linkCmd.push_back(outputPath.string());
  linkCmd.insert(linkCmd.end(), linkArgs.begin(), linkArgs.end());
  if (!commandSucceeds(runner, linkCmd)) {
    error = "Failed to link output executable";
    return false;
  }
  return true;
}

} // namespace primec
