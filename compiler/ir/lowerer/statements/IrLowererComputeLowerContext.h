#pragma once

#include "core/IrLowererHirDefinitionView.h"
#include "primec/ir/Ir.h"
#include "primec/support/GpuMathOps.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace primec::ir_lowerer {

constexpr uint64_t GpuSyncCallTag = 4ull;
constexpr uint64_t GpuAtomicAddF32CallTag = 5ull;
constexpr uint64_t GpuAtomicAddI32CallTag = 6ull;
constexpr uint64_t GpuDispatchCallTag = 7ull;
constexpr uint64_t GpuHasRaytracingCallTag = 8ull;
constexpr uint64_t GpuAccelIntersectTrianglesCallTag = 9ull;
constexpr uint64_t GpuInitZeroBufferCallTag = 10ull;
constexpr uint64_t GpuInvalidateBufferCallTag = 11ull;
constexpr uint64_t GpuMathCallTag = 12ull;

constexpr uint64_t taggedGpuCallImm(uint64_t tag, uint64_t index = 0) {
  return (tag << 32) | (index & 0xFFFFFFFFull);
}

struct RegisteredComputeKernel {
  uint32_t id = 0;
  std::string kernelPath;
  HirDefinitionPtr def = nullptr;
  uint32_t workgroupX = 1;
  uint32_t workgroupY = 1;
  uint32_t workgroupZ = 1;
  std::vector<IrComputeParamInfo> params;
  std::string kernelFunctionName;
  std::string dispatchFunctionName;
};

struct ComputeLowerContext {
  bool insideComputeKernel = false;
  bool insideDispatchWrapper = false;
  bool usedGpuSync = false;
  bool usedAtomicAddF32 = false;
  bool usedAtomicAddI32 = false;
  bool usedHasRaytracing = false;
  bool usedAccelIntersectTriangles = false;
  bool usedInitZeroBuffer = false;
  bool usedInvalidateBuffer = false;
  uint32_t usedGpuMathMask = 0u;
  void markGpuMathUsed(GpuMathOp op) {
    usedGpuMathMask |= (1u << static_cast<uint32_t>(op));
  }
  std::vector<RegisteredComputeKernel> kernels;
  std::unordered_map<std::string, uint32_t> kernelIdByPath;

  uint32_t registerKernel(const std::string &kernelPath,
                          const HirDefinitionPtr &def,
                          uint32_t workgroupX,
                          uint32_t workgroupY,
                          uint32_t workgroupZ,
                          std::vector<IrComputeParamInfo> params) {
    auto it = kernelIdByPath.find(kernelPath);
    if (it != kernelIdByPath.end()) {
      return it->second;
    }
    const uint32_t id = static_cast<uint32_t>(kernels.size());
    RegisteredComputeKernel entry;
    entry.id = id;
    entry.kernelPath = kernelPath;
    entry.def = def;
    entry.workgroupX = workgroupX == 0 ? 1u : workgroupX;
    entry.workgroupY = workgroupY == 0 ? 1u : workgroupY;
    entry.workgroupZ = workgroupZ == 0 ? 1u : workgroupZ;
    entry.params = std::move(params);
    entry.kernelFunctionName = "/__ps_compute_kernel_" + std::to_string(id);
    entry.dispatchFunctionName = "/__ps_gpu_dispatch_" + std::to_string(id);
    kernels.push_back(std::move(entry));
    kernelIdByPath.emplace(kernelPath, id);
    return id;
  }

  static ComputeLowerContext *&active() {
    static thread_local ComputeLowerContext *ptr = nullptr;
    return ptr;
  }
};

struct ScopedComputeLowerContext {
  ComputeLowerContext *previous = nullptr;
  explicit ScopedComputeLowerContext(ComputeLowerContext *ctx)
      : previous(ComputeLowerContext::active()) {
    ComputeLowerContext::active() = ctx;
  }
  ~ScopedComputeLowerContext() {
    ComputeLowerContext::active() = previous;
  }
};

struct ScopedInsideComputeKernel {
  bool previous = false;
  bool active = false;
  explicit ScopedInsideComputeKernel(bool value) {
    if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
      previous = ctx->insideComputeKernel;
      ctx->insideComputeKernel = value;
      active = true;
    }
  }
  ~ScopedInsideComputeKernel() {
    if (active) {
      if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
        ctx->insideComputeKernel = previous;
      }
    }
  }
};

struct ScopedInsideDispatchWrapper {
  bool previous = false;
  bool active = false;
  explicit ScopedInsideDispatchWrapper(bool value) {
    if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
      previous = ctx->insideDispatchWrapper;
      ctx->insideDispatchWrapper = value;
      active = true;
    }
  }
  ~ScopedInsideDispatchWrapper() {
    if (active) {
      if (ComputeLowerContext *ctx = ComputeLowerContext::active()) {
        ctx->insideDispatchWrapper = previous;
      }
    }
  }
};

} // namespace primec::ir_lowerer
