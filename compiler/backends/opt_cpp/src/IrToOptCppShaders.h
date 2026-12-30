#pragma once

#include <cstddef>
#include <sstream>
#include <string>

#include "primec/ir/ssa/SsaModule.h"

namespace primec::optcpp {

// True when any function in `module` carries `[shader(vertex)]` or `[shader(fragment)]`.
bool moduleHasShaders(const SsaModule &module);

// Symbol name of the emitted `static const __ps_gfx_shader_desc` descriptor for function `index`.
std::string shaderDescriptorSymbol(size_t index);

// Emits the ABI-compatible `__ps_gfx_shader_desc` struct and `thread_local` active texture sampler
// state. No-op if the module has no shaders. When `externSampler` is true, declares the sampler
// `extern thread_local` so sharded units share a single definition emitted by
// `emitShaderSamplerDefinition`.
void emitShaderRuntimePreamble(std::ostringstream &source,
                               const SsaModule &module,
                               bool externSampler = false);

// Emits the single `thread_local PsGfxActiveSampler ps_gfx_active_sampler{};` definition for
// sharded builds. No-op if the module has no shaders.
void emitShaderSamplerDefinition(std::ostringstream &source, const SsaModule &module);

// Emits CPU vertex/fragment wrapper thunks and static shader descriptors (with embedded MSL source).
// Called after all `ps_fn_<i>` functions have been emitted.
bool emitShaderDescriptors(std::ostringstream &source, const SsaModule &module, std::string &error);

// Emits a specialized body for `/std/gfx/Texture/sample` when the module has shaders, dispatching
// to the `thread_local` active sampler hook if set, or returning white `(1,1,1,1)` otherwise.
// Returns true if this function index was handled.
bool tryEmitShaderTextureSampleOverride(std::ostringstream &source,
                                        const SsaModule &module,
                                        size_t index);

} // namespace primec::optcpp
