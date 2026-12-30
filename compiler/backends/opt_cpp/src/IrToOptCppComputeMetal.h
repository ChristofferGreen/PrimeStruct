#pragma once

#include <cstddef>
#include <sstream>
#include <string>

#include "primec/ir/ssa/SsaModule.h"

namespace primec::optcpp {

// Returns true if `module` contains any compute kernels, dispatch wrappers, or GPU sync stubs.
bool moduleHasCompute(const SsaModule &module);

// Returns true if `module` contains any dispatch wrapper functions.
bool moduleHasComputeDispatches(const SsaModule &module);

// Emits top-of-file system headers required by the Metal compute runtime (must be outside namespaces).
void emitComputeMetalHeaders(std::ostringstream &source, const SsaModule &module);

// Emits declarations (for sharded `shared.hpp` or single-TU header).
void emitComputeMetalDeclarations(std::ostringstream &source, const SsaModule &module);

// Emits the pure C++23 Metal compute runtime implementation and per-kernel dispatch wrappers.
void emitComputeMetalRuntime(std::ostringstream &source, const SsaModule &module);

// Returns true if `module.functions[fnIndex]` is the `/__ps_gpu_sync` stub and emits its override.
bool tryEmitComputeSyncOverride(std::ostringstream &source,
                                const SsaModule &module,
                                size_t fnIndex);

// Returns the C++ preamble lines to inject at the top of a dispatch wrapper function
// so it attempts Metal execution first and syncs before falling back to the CPU loop.
std::string computeDispatchWrapperPrelude(const SsaModule &module, size_t fnIndex);

} // namespace primec::optcpp
