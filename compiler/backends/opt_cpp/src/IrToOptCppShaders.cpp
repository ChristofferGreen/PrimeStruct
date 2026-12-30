#include "IrToOptCppShaders.h"

#include "IrToOptCppNames.h"
#include "IrToOptCppShaderMsl.h"
#include "primec/support/CStringLiteral.h"

namespace primec::optcpp {

namespace {

constexpr const char *kTextureSamplePath = "/std/gfx/Texture/sample";

} // namespace

bool moduleHasShaders(const SsaModule &module) {
  for (const SsaFunction &fn : module.functions) {
    if (fn.shaderInfo.stage != IrShaderStage::None) {
      return true;
    }
  }
  return false;
}

std::string shaderDescriptorSymbol(size_t index) {
  return "ps_shader_desc_" + std::to_string(index);
}

void emitShaderRuntimePreamble(std::ostringstream &source,
                               const SsaModule &module,
                               bool externSampler) {
  if (!moduleHasShaders(module)) {
    return;
  }
  source << R"CPP(
using PsGfxSampleTextureFn = void (*)(const void *, int32_t, float, float, float[4]);
using PsGfxCpuVertexFn = void (*)(const void *, const void *, float *);
using PsGfxCpuFragmentFn = void (*)(const float *, const void *, int32_t, PsGfxSampleTextureFn, const void *, float[4]);

struct __ps_gfx_shader_desc {
  uint32_t stage;
  uint32_t vertexBytes;
  uint32_t uniformBytes;
  uint32_t varyingFloats;
  uint32_t hasTextureArg;
  PsGfxCpuVertexFn cpuVertex;
  PsGfxCpuFragmentFn cpuFragment;
  const char *mslSource;
  const char *entryName;
};

struct PsGfxActiveSampler {
  PsGfxSampleTextureFn fn = nullptr;
  const void *ctx = nullptr;
  int32_t boundTex0 = 0;
};

)CPP";
  if (externSampler) {
    source << "extern thread_local PsGfxActiveSampler ps_gfx_active_sampler;\n\n";
  } else {
    source << "thread_local PsGfxActiveSampler ps_gfx_active_sampler{};\n\n";
  }
  source << R"CPP(inline uint64_t ps_gfx_read_slot(const uint64_t *slots, uint64_t addr) {
  return slots[addr / PsSlotBytes];
}

inline void ps_gfx_write_slot(uint64_t *slots, uint64_t addr, uint64_t value) {
  slots[addr / PsSlotBytes] = value;
}

inline void ps_gfx_copy_words_to_slots(const void *src, uint32_t byteCount, uint64_t *dstSlots) {
  const uint32_t wordCount = byteCount / 4u;
  if (src == nullptr) {
    for (uint32_t i = 0; i < wordCount; ++i) {
      dstSlots[i] = 0;
    }
    return;
  }
  const auto *bytes = static_cast<const uint8_t *>(src);
  for (uint32_t i = 0; i < wordCount; ++i) {
    uint32_t word = 0;
    std::memcpy(&word, bytes + static_cast<size_t>(i) * 4u, 4u);
    dstSlots[i] = static_cast<uint64_t>(word);
  }
}

inline void ps_gfx_copy_floats_from_slots(const uint64_t *srcSlots, uint32_t count, float *dst) {
  for (uint32_t i = 0; i < count; ++i) {
    dst[i] = ps_f32(srcSlots[i]);
  }
}

)CPP";
  for (size_t i = 0; i < module.functions.size(); ++i) {
    if (module.functions[i].shaderInfo.stage != IrShaderStage::None) {
      source << "extern const __ps_gfx_shader_desc " << shaderDescriptorSymbol(i) << ";\n";
    }
  }
  source << "\n";
}

void emitShaderSamplerDefinition(std::ostringstream &source, const SsaModule &module) {
  if (!moduleHasShaders(module)) {
    return;
  }
  source << "thread_local PsGfxActiveSampler ps_gfx_active_sampler{};\n\n";
}

bool tryEmitShaderTextureSampleOverride(std::ostringstream &source,
                                        const SsaModule &module,
                                        size_t index) {
  if (!moduleHasShaders(module)) {
    return false;
  }
  const SsaFunction &fn = module.functions[index];
  if (fn.name != kTextureSamplePath || fn.parameterTypes.size() != 3) {
    return false;
  }
  // Real-call ABI: (this: Texture* slot addr, uv: Uv* C-layout bytes, out: FragmentColor* C-layout bytes)
  source
      << "uint64_t " << functionSymbol(index)
      << "(Rt &rt, uint64_t a0, uint64_t a1, uint64_t a2) {\n"
      << "  float rgba[4] = {1.0f, 1.0f, 1.0f, 1.0f};\n"
      << "  if (ps_gfx_active_sampler.fn != nullptr) {\n"
      << "    const int32_t texToken = static_cast<int32_t>(*ps_resolve(rt, nullptr, 0, 0, a0));\n"
      << "    const int32_t resolved = texToken > 0 ? texToken : ps_gfx_active_sampler.boundTex0;\n"
      << "    const auto *uvPtr = reinterpret_cast<const float *>(static_cast<uintptr_t>(a1));\n"
      << "    ps_gfx_active_sampler.fn(ps_gfx_active_sampler.ctx, resolved, uvPtr[0], uvPtr[1], "
         "rgba);\n"
      << "  }\n"
      << "  auto *outPtr = reinterpret_cast<float *>(static_cast<uintptr_t>(a2));\n"
      << "  outPtr[0] = rgba[0];\n"
      << "  outPtr[1] = rgba[1];\n"
      << "  outPtr[2] = rgba[2];\n"
      << "  outPtr[3] = rgba[3];\n"
      << "  return a2;\n"
      << "}\n\n";
  return true;
}

bool emitShaderDescriptors(std::ostringstream &source,
                           const SsaModule &module,
                           std::string &error) {
  if (!moduleHasShaders(module)) {
    return true;
  }
  for (size_t i = 0; i < module.functions.size(); ++i) {
    const SsaFunction &fn = module.functions[i];
    if (fn.shaderInfo.stage == IrShaderStage::None) {
      continue;
    }
    std::string msl;
    if (!emitShaderMslSource(module, i, msl, error)) {
      return false;
    }
    const IrShaderInfo &info = fn.shaderInfo;
    if (info.stage == IrShaderStage::Vertex) {
      const uint32_t safeUniformBytes = info.uniformBytes > 0 ? info.uniformBytes : 4u;
      source << "void ps_shader_cpu_vert_" << i
             << "(const void *vertexIn, const void *uniformsIn, float *clipAndVaryingsOut) {\n"
             << "  thread_local VmHeapArenas *s_arenas = new VmHeapArenas();\n"
             << "  uint8_t zeroUniforms[" << safeUniformBytes << "] = {};\n"
             << "  const void *uPtr = uniformsIn != nullptr ? uniformsIn : zeroUniforms;\n"
             << "  Rt rt{0, nullptr, 0, s_arenas->main().core, s_arenas->main().text, *s_arenas};\n"
             << "  (void)" << functionSymbol(i) << "(rt,\n"
             << "      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(vertexIn)),\n"
             << "      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(uPtr)),\n"
             << "      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(clipAndVaryingsOut)));\n"
             << "}\n\n";
      source << "const __ps_gfx_shader_desc " << shaderDescriptorSymbol(i) << " = {\n"
             << "  1u, " << info.vertexBytes << "u, " << info.uniformBytes << "u, "
             << info.varyingFloats << "u, 0u,\n"
             << "  &ps_shader_cpu_vert_" << i << ", nullptr,\n"
             << "  " << cStringLiteral(msl) << ",\n"
             << "  \"ps_vertex_main\"\n"
             << "};\n\n";
    } else {
      const uint32_t safeUniformBytes = info.uniformBytes > 0 ? info.uniformBytes : 4u;
      source
          << "void ps_shader_cpu_frag_" << i
          << "(const float *clipAndVaryingsIn, const void *uniformsIn, int32_t boundTex0Token, "
          << "PsGfxSampleTextureFn sampleFn, const void *sampleCtx, float rgbaOut[4]) {\n"
          << "  thread_local VmHeapArenas *s_arenas = new VmHeapArenas();\n"
          << "  uint8_t zeroUniforms[" << safeUniformBytes << "] = {};\n"
          << "  const void *uPtr = uniformsIn != nullptr ? uniformsIn : zeroUniforms;\n"
          << "  uint64_t texSlots[3] = "
             "{static_cast<uint64_t>(static_cast<uint32_t>(boundTex0Token)), 0, 0};\n"
          << "  const PsGfxActiveSampler prevSampler = ps_gfx_active_sampler;\n"
          << "  ps_gfx_active_sampler = PsGfxActiveSampler{sampleFn, sampleCtx, boundTex0Token};\n"
          << "  Rt rt{0, nullptr, 0, s_arenas->main().core, s_arenas->main().text, *s_arenas};\n"
          << "  rt.localsTop = 3u;\n"
          << "  rt.frameCount = 1u;\n"
          << "  rt.frames[0] = PsFrameRef{0u, 3u, texSlots};\n"
          << "  (void)" << functionSymbol(i) << "(rt,\n"
          << "      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(clipAndVaryingsIn)),\n"
          << "      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(uPtr)),\n";
      if (info.hasTextureArg) {
        source << "      PsSlotBytes,\n";
      }
      source << "      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(rgbaOut)));\n"
             << "  ps_gfx_active_sampler = prevSampler;\n"
             << "}\n\n";
      source << "const __ps_gfx_shader_desc " << shaderDescriptorSymbol(i) << " = {\n"
             << "  2u, 0u, " << info.uniformBytes << "u, " << info.varyingFloats << "u, "
             << (info.hasTextureArg ? "1u" : "0u") << ",\n"
             << "  nullptr, &ps_shader_cpu_frag_" << i << ",\n"
             << "  " << cStringLiteral(msl) << ",\n"
             << "  \"ps_fragment_main\"\n"
             << "};\n\n";
    }
  }
  return true;
}

} // namespace primec::optcpp
