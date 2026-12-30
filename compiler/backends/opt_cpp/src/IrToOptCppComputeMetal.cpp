#include "IrToOptCppComputeMetal.h"

#include "IrToOptCppComputeMsl.h"
#include "IrToOptCppNames.h"
#include "primec/support/CStringLiteral.h"

#include <cstdint>
#include <string>
#include <vector>

namespace primec::optcpp {
namespace {

constexpr const char *kGpuSyncFnName = "/__ps_gpu_sync";
constexpr const char *kGpuHasRaytracingFnName = "/__ps_gpu_has_raytracing";
constexpr const char *kGpuInitZeroBufferFnName = "/__ps_gpu_init_zero_buffer";
constexpr const char *kGpuInvalidateBufferFnName = "/__ps_gpu_invalidate_buffer";

int findKernelIndexByName(const SsaModule &module, const std::string &name) {
  for (size_t i = 0; i < module.functions.size(); ++i) {
    if (module.functions[i].name == name && module.functions[i].computeInfo.isCompute) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

std::string kernelDispatchFnSymbol(size_t kernelIndex) {
  return "ps_gpu_dispatch_kernel_" + std::to_string(kernelIndex);
}

std::string mslParamStructType(size_t kernelIndex) {
  return "PsComputeParams_" + std::to_string(kernelIndex);
}

std::string cppTypeForComputeIrType(IrValueType type) {
  switch (type) {
  case IrValueType::F32:
    return "float";
  case IrValueType::Bool:
    return "int32_t";
  default:
    return "int32_t";
  }
}

uint32_t elemKindCode(IrValueType type) {
  switch (type) {
  case IrValueType::F32:
    return 1u;
  case IrValueType::Bool:
    return 2u;
  default:
    return 0u;
  }
}

} // namespace

bool moduleHasCompute(const SsaModule &module) {
  for (const SsaFunction &fn : module.functions) {
    if (fn.computeInfo.isCompute || fn.computeDispatchInfo.isDispatchWrapper ||
        fn.name == kGpuSyncFnName || fn.name == kGpuHasRaytracingFnName ||
        fn.name == kGpuInitZeroBufferFnName || fn.name == kGpuInvalidateBufferFnName) {
      return true;
    }
  }
  return false;
}

bool moduleHasComputeDispatches(const SsaModule &module) {
  for (const SsaFunction &fn : module.functions) {
    if (fn.computeDispatchInfo.isDispatchWrapper) {
      return true;
    }
  }
  return false;
}

void emitComputeMetalHeaders(std::ostringstream &source, const SsaModule &module) {
  if (!moduleHasCompute(module)) {
    return;
  }
  source << "#if defined(__APPLE__)\n"
         << "#include <cstdio>\n"
         << "#include <cstdlib>\n"
         << "#include <cstring>\n"
         << "#include <objc/message.h>\n"
         << "#include <objc/objc.h>\n"
         << "#include <objc/runtime.h>\n"
         << "#include <unordered_map>\n"
         << "extern \"C\" id MTLCreateSystemDefaultDevice(void);\n"
         << "#endif\n\n";
}

void emitComputeMetalDeclarations(std::ostringstream &source, const SsaModule &module) {
  if (!moduleHasCompute(module)) {
    return;
  }
  source << "void ps_gpu_sync(Rt &rt);\n"
         << "void ps_gpu_sync_buffer(Rt &rt, uint64_t bufAddr);\n"
         << "void ps_gpu_init_zero_buffer(Rt &rt, uint64_t bufAddr);\n"
         << "void ps_gpu_invalidate_buffer(Rt &rt, uint64_t bufAddr);\n"
         << "void ps_gpu_invalidate_all_buffers(Rt &rt);\n"
         << "bool ps_gpu_has_raytracing();\n";
  for (size_t i = 0; i < module.functions.size(); ++i) {
    if (!module.functions[i].computeInfo.isCompute) {
      continue;
    }
    const uint32_t paramCount =
        static_cast<uint32_t>(module.functions[i].computeInfo.params.size());
    source << "bool " << kernelDispatchFnSymbol(i)
           << "(Rt &rt, uint64_t gx, uint64_t gy, uint64_t gz";
    for (uint32_t p = 0; p < paramCount; ++p) {
      source << ", uint64_t p" << p;
    }
    source << ");\n";
  }
  source << "\n";
}

void emitComputeMetalRuntime(std::ostringstream &source, const SsaModule &module) {
  if (!moduleHasCompute(module)) {
    return;
  }
  source << R"CPP(
#if defined(__APPLE__)
extern "C" void *objc_autoreleasePoolPush(void);
extern "C" void objc_autoreleasePoolPop(void *);

struct PsMtlSize {
  unsigned long width;
  unsigned long height;
  unsigned long depth;
};

struct PsMtlAccelSizes {
  unsigned long accelerationStructureSize;
  unsigned long buildScratchBufferSize;
  unsigned long refitScratchBufferSize;
};

struct PsGpuCachedBuffer {
  id mtlBuffer = nullptr;
  id accelStruct = nullptr;
  uint64_t byteLen = 0;
  uint32_t accelTriCount = 0;
  bool accelNeedsRebuild = true;
  uint32_t count = 0;
  uint32_t elemKind = 0; // 0 = i32, 1 = f32, 2 = bool
  bool syncedToGpu = false;
  bool dirtyOnGpu = false;
};

struct PsGpuMetalState {
  bool initialized = false;
  bool available = false;
  bool supportsRaytracing = false;
  bool hwRtEnabled = true;
  bool statsEnabled = false;
  bool statsRegistered = false;
  uint64_t metalDispatches = 0;
  uint64_t cpuFallbacks = 0;
  uint64_t hwRtDispatches = 0;
  uint64_t totalAllocatedBytes = 0;
  id device = nullptr;
  id commandQueue = nullptr;
  id activeCmdBuf = nullptr;
  id lastCommittedCmdBuf = nullptr;
  uint32_t pendingEncoders = 0;
  std::unordered_map<uint64_t, id> pipelines;
  std::unordered_map<uint64_t, PsGpuCachedBuffer> buffers;

  static void printStatsAtExit();
  void ensureInit();
  bool hasRaytracing() const { return available && supportsRaytracing && hwRtEnabled; }
  id getOrCompilePipeline(uint64_t kernelId, const char *mslSource);
  void releaseBufferEntry(PsGpuCachedBuffer &entry);
  void maybeEvictCleanBuffers();
  id acquireBuffer(Rt &rt, uint64_t bufAddr, uint32_t elemKind, uint32_t &countOut);
  id acquireTriangleAccelStruct(Rt &rt, uint64_t bufAddr, id mtlBuf, uint32_t floatCount);
  id ensureCommandBuffer();
  void stepCommandBufferChunk();
  void waitGpuIdle();
  void flushAll(Rt &rt);
  void flushSingleBuffer(Rt &rt, uint64_t targetBufAddr);
};

inline PsGpuMetalState &ps_gpu_state() {
  static PsGpuMetalState state;
  return state;
}

inline void PsGpuMetalState::printStatsAtExit() {
  const PsGpuMetalState &s = ps_gpu_state();
  if (s.statsEnabled) {
    std::fprintf(
        stderr,
        "[primestruct-gpu] metal_dispatches=%llu cpu_fallbacks=%llu hw_rt_dispatches=%llu\n",
        static_cast<unsigned long long>(s.metalDispatches),
        static_cast<unsigned long long>(s.cpuFallbacks),
        static_cast<unsigned long long>(s.hwRtDispatches));
    std::fflush(stderr);
  }
}

inline void PsGpuMetalState::ensureInit() {
  if (initialized) {
    return;
  }
  initialized = true;
  const char *statsEnv = std::getenv("PRIMESTRUCT_GPU_STATS");
  if (statsEnv != nullptr && std::string(statsEnv) == "1") {
    statsEnabled = true;
    if (!statsRegistered) {
      statsRegistered = true;
      std::atexit(&PsGpuMetalState::printStatsAtExit);
    }
  }
  const char *hwrtEnv = std::getenv("PRIMESTRUCT_GPU_HWRT");
  hwRtEnabled = !(hwrtEnv != nullptr && std::string(hwrtEnv) == "0");
  const char *gpuEnv = std::getenv("PRIMESTRUCT_GPU");
  if (gpuEnv != nullptr && std::string(gpuEnv) == "cpu") {
    available = false;
    return;
  }
  device = MTLCreateSystemDefaultDevice();
  if (device == nullptr) {
    available = false;
    return;
  }
  commandQueue = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(
      device, sel_registerName("newCommandQueue"));
  available = (commandQueue != nullptr);
  if (available) {
    supportsRaytracing = reinterpret_cast<bool (*)(id, SEL)>(objc_msgSend)(
        device, sel_registerName("supportsRaytracing"));
  }
}

inline id PsGpuMetalState::getOrCompilePipeline(uint64_t kernelId, const char *mslSource) {
  auto it = pipelines.find(kernelId);
  if (it != pipelines.end()) {
    return it->second;
  }
  Class nsStringClass = objc_getClass("NSString");
  id nsSource = reinterpret_cast<id (*)(Class, SEL, const char *)>(objc_msgSend)(
      nsStringClass, sel_registerName("stringWithUTF8String:"), mslSource);
  Class optsClass = objc_getClass("MTLCompileOptions");
  id options = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(
      reinterpret_cast<id (*)(Class, SEL)>(objc_msgSend)(optsClass, sel_registerName("alloc")),
      sel_registerName("init"));
  // Metal 3.0 (3 << 16) enables native atomic_float on Apple Silicon M3+.
  reinterpret_cast<void (*)(id, SEL, unsigned long)>(objc_msgSend)(
      options, sel_registerName("setLanguageVersion:"), (3ul << 16));
  id error = nullptr;
  id library = reinterpret_cast<id (*)(id, SEL, id, id, id *)>(objc_msgSend)(
      device, sel_registerName("newLibraryWithSource:options:error:"), nsSource, options, &error);
  if (library == nullptr) {
    if (error != nullptr) {
      const char *dbg = std::getenv("PRIMESTRUCT_GPU_DEBUG");
      if (dbg != nullptr && dbg[0] == '1') {
        id desc = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(
            error, sel_registerName("localizedDescription"));
        const char *msg = desc != nullptr
                              ? reinterpret_cast<const char *(*)(id, SEL)>(objc_msgSend)(
                                    desc, sel_registerName("UTF8String"))
                              : "unknown";
        std::fprintf(stderr, "[primestruct-gpu] MSL compile failed: %s\n", msg);
      }
    }
    pipelines.emplace(kernelId, nullptr);
    return nullptr;
  }
  id nsEntry = reinterpret_cast<id (*)(Class, SEL, const char *)>(objc_msgSend)(
      nsStringClass, sel_registerName("stringWithUTF8String:"), "ps_compute_main");
  id fn = reinterpret_cast<id (*)(id, SEL, id)>(objc_msgSend)(
      library, sel_registerName("newFunctionWithName:"), nsEntry);
  if (fn == nullptr) {
    pipelines.emplace(kernelId, nullptr);
    return nullptr;
  }
  id psoError = nullptr;
  id pipeline = reinterpret_cast<id (*)(id, SEL, id, id *)>(objc_msgSend)(
      device, sel_registerName("newComputePipelineStateWithFunction:error:"), fn, &psoError);
  pipelines.emplace(kernelId, pipeline);
  return pipeline;
}

inline void PsGpuMetalState::releaseBufferEntry(PsGpuCachedBuffer &entry) {
  if (entry.accelStruct != nullptr) {
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(
        entry.accelStruct, sel_registerName("release"));
    entry.accelStruct = nullptr;
  }
  if (entry.mtlBuffer != nullptr) {
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(
        entry.mtlBuffer, sel_registerName("release"));
    entry.mtlBuffer = nullptr;
  }
  if (totalAllocatedBytes >= entry.byteLen) {
    totalAllocatedBytes -= entry.byteLen;
  } else {
    totalAllocatedBytes = 0;
  }
  entry.byteLen = 0;
}

inline void PsGpuMetalState::maybeEvictCleanBuffers() {
  constexpr uint64_t kMaxCachedBytes = 1024ull * 1024ull * 1024ull;
  if (totalAllocatedBytes <= kMaxCachedBytes) {
    return;
  }
  if (activeCmdBuf != nullptr || lastCommittedCmdBuf != nullptr) {
    return;
  }
  for (auto it = buffers.begin(); it != buffers.end();) {
    if (!it->second.dirtyOnGpu) {
      releaseBufferEntry(it->second);
      it = buffers.erase(it);
    } else {
      ++it;
    }
  }
}

inline id PsGpuMetalState::acquireBuffer(Rt &rt,
                                         uint64_t bufAddr,
                                         uint32_t elemKind,
                                         uint32_t &countOut) {
  const uint64_t countSlot = *ps_resolve(rt, nullptr, 0, 0, bufAddr);
  const int32_t countSigned = static_cast<int32_t>(static_cast<uint32_t>(countSlot));
  const uint32_t count = countSigned > 0 ? static_cast<uint32_t>(countSigned) : 0u;
  countOut = count;
  const unsigned long byteLen = static_cast<unsigned long>(count > 0 ? count : 1u) * 4ul;

  auto it = buffers.find(bufAddr);
  if (it == buffers.end() || it->second.count != count) {
    if (it != buffers.end()) {
      releaseBufferEntry(it->second);
      buffers.erase(it);
    }
    // MTLResourceStorageModeShared = 0ul
    id mtlBuf = reinterpret_cast<id (*)(id, SEL, unsigned long, unsigned long)>(objc_msgSend)(
        device, sel_registerName("newBufferWithLength:options:"), byteLen, 0ul);
    if (mtlBuf == nullptr) {
      return nullptr;
    }
    PsGpuCachedBuffer entry;
    entry.mtlBuffer = mtlBuf;
    entry.byteLen = byteLen;
    entry.count = count;
    entry.elemKind = elemKind;
    entry.syncedToGpu = false;
    entry.dirtyOnGpu = false;
    entry.accelNeedsRebuild = true;
    totalAllocatedBytes += byteLen;
    it = buffers.insert_or_assign(bufAddr, entry).first;
  }
  if (!it->second.syncedToGpu) {
    void *contents = reinterpret_cast<void *(*)(id, SEL)>(objc_msgSend)(
        it->second.mtlBuffer, sel_registerName("contents"));
    auto *dst = static_cast<uint32_t *>(contents);
    for (uint32_t i = 0; i < count; ++i) {
      const uint64_t slotVal =
          *ps_resolve(rt, nullptr, 0, 0, bufAddr + static_cast<uint64_t>(1u + i) * PsSlotBytes);
      dst[i] = static_cast<uint32_t>(slotVal);
    }
    it->second.syncedToGpu = true;
    it->second.accelNeedsRebuild = true;
  }
  it->second.elemKind = elemKind;
  return it->second.mtlBuffer;
}

inline id PsGpuMetalState::acquireTriangleAccelStruct(Rt &,
                                                      uint64_t bufAddr,
                                                      id mtlBuf,
                                                      uint32_t floatCount) {
  auto it = buffers.find(bufAddr);
  if (it == buffers.end() || mtlBuf == nullptr) {
    return nullptr;
  }
  const uint32_t triCount = floatCount / 9u;
  if (it->second.accelStruct != nullptr && it->second.accelTriCount == triCount &&
      !it->second.accelNeedsRebuild) {
    return it->second.accelStruct;
  }
  void *pool = objc_autoreleasePoolPush();
  id vbuf = mtlBuf;
  id tempBuf = nullptr;
  uint32_t effTriCount = triCount;
  if (effTriCount == 0u) {
    effTriCount = 1u;
    tempBuf = reinterpret_cast<id (*)(id, SEL, unsigned long, unsigned long)>(objc_msgSend)(
        device, sel_registerName("newBufferWithLength:options:"), 36ul, 0ul);
    if (tempBuf == nullptr) {
      objc_autoreleasePoolPop(pool);
      return nullptr;
    }
    void *ptr = reinterpret_cast<void *(*)(id, SEL)>(objc_msgSend)(
        tempBuf, sel_registerName("contents"));
    auto *fp = static_cast<float *>(ptr);
    for (int k = 0; k < 9; ++k) {
      fp[k] = 0.0f;
    }
    vbuf = tempBuf;
  }
  Class triDescCls = objc_getClass("MTLAccelerationStructureTriangleGeometryDescriptor");
  id geomDesc = reinterpret_cast<id (*)(Class, SEL)>(objc_msgSend)(
      triDescCls, sel_registerName("descriptor"));
  reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend)(
      geomDesc, sel_registerName("setVertexBuffer:"), vbuf);
  reinterpret_cast<void (*)(id, SEL, unsigned long)>(objc_msgSend)(
      geomDesc, sel_registerName("setVertexBufferOffset:"), 0ul);
  reinterpret_cast<void (*)(id, SEL, unsigned long)>(objc_msgSend)(
      geomDesc, sel_registerName("setVertexStride:"), 12ul);
  reinterpret_cast<void (*)(id, SEL, unsigned long)>(objc_msgSend)(
      geomDesc, sel_registerName("setTriangleCount:"), static_cast<unsigned long>(effTriCount));
  reinterpret_cast<void (*)(id, SEL, bool)>(objc_msgSend)(
      geomDesc, sel_registerName("setOpaque:"), true);

  Class primDescCls = objc_getClass("MTLPrimitiveAccelerationStructureDescriptor");
  id primDesc = reinterpret_cast<id (*)(Class, SEL)>(objc_msgSend)(
      primDescCls, sel_registerName("descriptor"));
  Class nsArrayCls = objc_getClass("NSArray");
  id arr = reinterpret_cast<id (*)(Class, SEL, id)>(objc_msgSend)(
      nsArrayCls, sel_registerName("arrayWithObject:"), geomDesc);
  reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend)(
      primDesc, sel_registerName("setGeometryDescriptors:"), arr);

  const PsMtlAccelSizes sizes =
      reinterpret_cast<PsMtlAccelSizes (*)(id, SEL, id)>(objc_msgSend)(
          device, sel_registerName("accelerationStructureSizesWithDescriptor:"), primDesc);
  const unsigned long scratchLen =
      sizes.buildScratchBufferSize > 16ul ? sizes.buildScratchBufferSize : 16ul;
  id accel = reinterpret_cast<id (*)(id, SEL, unsigned long)>(objc_msgSend)(
      device, sel_registerName("newAccelerationStructureWithSize:"), sizes.accelerationStructureSize);
  // MTLResourceStorageModePrivate = 2ul << 4 = 32ul
  id scratch = reinterpret_cast<id (*)(id, SEL, unsigned long, unsigned long)>(objc_msgSend)(
      device, sel_registerName("newBufferWithLength:options:"), scratchLen, 32ul);
  if (accel == nullptr || scratch == nullptr) {
    if (accel != nullptr) {
      reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(accel, sel_registerName("release"));
    }
    if (scratch != nullptr) {
      reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(scratch, sel_registerName("release"));
    }
    if (tempBuf != nullptr) {
      reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(tempBuf, sel_registerName("release"));
    }
    objc_autoreleasePoolPop(pool);
    return nullptr;
  }
  id cmdBuf = ensureCommandBuffer();
  id accelEnc = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(
      cmdBuf, sel_registerName("accelerationStructureCommandEncoder"));
  reinterpret_cast<void (*)(id, SEL, id, id, id, unsigned long)>(objc_msgSend)(
      accelEnc,
      sel_registerName("buildAccelerationStructure:descriptor:scratchBuffer:scratchBufferOffset:"),
      accel,
      primDesc,
      scratch,
      0ul);
  reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(accelEnc, sel_registerName("endEncoding"));
  reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(scratch, sel_registerName("release"));
  if (tempBuf != nullptr) {
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(tempBuf, sel_registerName("release"));
  }
  stepCommandBufferChunk();
  objc_autoreleasePoolPop(pool);

  if (it->second.accelStruct != nullptr) {
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(
        it->second.accelStruct, sel_registerName("release"));
  }
  it->second.accelStruct = accel;
  it->second.accelTriCount = triCount;
  it->second.accelNeedsRebuild = false;
  return accel;
}

inline id PsGpuMetalState::ensureCommandBuffer() {
  if (activeCmdBuf == nullptr) {
    id cb = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(
        commandQueue, sel_registerName("commandBuffer"));
    if (cb != nullptr) {
      reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(cb, sel_registerName("retain"));
    }
    activeCmdBuf = cb;
    pendingEncoders = 0;
  }
  return activeCmdBuf;
}

inline void PsGpuMetalState::stepCommandBufferChunk() {
  if (activeCmdBuf != nullptr && ++pendingEncoders >= 128u) {
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(activeCmdBuf, sel_registerName("commit"));
    if (lastCommittedCmdBuf != nullptr) {
      reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(
          lastCommittedCmdBuf, sel_registerName("release"));
    }
    lastCommittedCmdBuf = activeCmdBuf;
    activeCmdBuf = nullptr;
    pendingEncoders = 0;
  }
}

inline void PsGpuMetalState::waitGpuIdle() {
  if (activeCmdBuf != nullptr) {
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(activeCmdBuf, sel_registerName("commit"));
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(
        activeCmdBuf, sel_registerName("waitUntilCompleted"));
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(activeCmdBuf, sel_registerName("release"));
    activeCmdBuf = nullptr;
    pendingEncoders = 0;
    if (lastCommittedCmdBuf != nullptr) {
      reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(
          lastCommittedCmdBuf, sel_registerName("release"));
      lastCommittedCmdBuf = nullptr;
    }
  } else if (lastCommittedCmdBuf != nullptr) {
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(
        lastCommittedCmdBuf, sel_registerName("waitUntilCompleted"));
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(
        lastCommittedCmdBuf, sel_registerName("release"));
    lastCommittedCmdBuf = nullptr;
  }
}

inline void PsGpuMetalState::flushSingleBuffer(Rt &rt, uint64_t targetBufAddr) {
  waitGpuIdle();
  auto it = buffers.find(targetBufAddr);
  if (it == buffers.end() || !it->second.dirtyOnGpu) {
    return;
  }
  PsGpuCachedBuffer &entry = it->second;
  void *contents = reinterpret_cast<void *(*)(id, SEL)>(objc_msgSend)(
      entry.mtlBuffer, sel_registerName("contents"));
  const auto *src = static_cast<const uint32_t *>(contents);
  for (uint32_t i = 0; i < entry.count; ++i) {
    uint64_t *slot =
        ps_resolve(rt, nullptr, 0, 0, targetBufAddr + static_cast<uint64_t>(1u + i) * PsSlotBytes);
    if (entry.elemKind == 0u) {
      *slot = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(src[i])));
    } else {
      *slot = static_cast<uint64_t>(src[i]);
    }
  }
  entry.dirtyOnGpu = false;
  entry.syncedToGpu = true;
}

inline void PsGpuMetalState::flushAll(Rt &rt) {
  waitGpuIdle();
  for (auto &[bufAddr, entry] : buffers) {
    if (!entry.dirtyOnGpu) {
      continue;
    }
    void *contents = reinterpret_cast<void *(*)(id, SEL)>(objc_msgSend)(
        entry.mtlBuffer, sel_registerName("contents"));
    const auto *src = static_cast<const uint32_t *>(contents);
    for (uint32_t i = 0; i < entry.count; ++i) {
      uint64_t *slot =
          ps_resolve(rt, nullptr, 0, 0, bufAddr + static_cast<uint64_t>(1u + i) * PsSlotBytes);
      if (entry.elemKind == 0u) {
        *slot = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(src[i])));
      } else {
        *slot = static_cast<uint64_t>(src[i]);
      }
    }
    entry.dirtyOnGpu = false;
    entry.syncedToGpu = true;
  }
}

void ps_gpu_sync(Rt &rt) {
  PsGpuMetalState &s = ps_gpu_state();
  if (s.activeCmdBuf != nullptr || s.lastCommittedCmdBuf != nullptr || !s.buffers.empty()) {
    s.flushAll(rt);
  }
}

void ps_gpu_sync_buffer(Rt &rt, uint64_t targetBufAddr) {
  PsGpuMetalState &s = ps_gpu_state();
  if (s.activeCmdBuf != nullptr || s.lastCommittedCmdBuf != nullptr || !s.buffers.empty()) {
    s.flushSingleBuffer(rt, targetBufAddr);
  }
}

void ps_gpu_init_zero_buffer(Rt &rt, uint64_t bufAddr) {
  PsGpuMetalState &s = ps_gpu_state();
  s.ensureInit();
  if (!s.available) {
    return;
  }
  const uint64_t countSlot = *ps_resolve(rt, nullptr, 0, 0, bufAddr);
  const int32_t countSigned = static_cast<int32_t>(static_cast<uint32_t>(countSlot));
  const uint32_t count = countSigned > 0 ? static_cast<uint32_t>(countSigned) : 0u;
  const unsigned long byteLen = static_cast<unsigned long>(count > 0 ? count : 1u) * 4ul;

  auto it = s.buffers.find(bufAddr);
  if (it != s.buffers.end() && it->second.count == count) {
    s.waitGpuIdle();
    void *contents = reinterpret_cast<void *(*)(id, SEL)>(objc_msgSend)(
        it->second.mtlBuffer, sel_registerName("contents"));
    std::memset(contents, 0, byteLen);
    it->second.syncedToGpu = true;
    it->second.dirtyOnGpu = true;
    it->second.accelNeedsRebuild = true;
    return;
  }
  if (it != s.buffers.end()) {
    s.releaseBufferEntry(it->second);
    s.buffers.erase(it);
  }
  s.maybeEvictCleanBuffers();
  // MTLResourceStorageModeShared = 0ul (OS-zeroed on allocation)
  id mtlBuf = reinterpret_cast<id (*)(id, SEL, unsigned long, unsigned long)>(objc_msgSend)(
      s.device, sel_registerName("newBufferWithLength:options:"), byteLen, 0ul);
  if (mtlBuf == nullptr) {
    return;
  }
  PsGpuCachedBuffer entry;
  entry.mtlBuffer = mtlBuf;
  entry.byteLen = byteLen;
  entry.count = count;
  entry.elemKind = 0u;
  entry.syncedToGpu = true;
  entry.dirtyOnGpu = true;
  entry.accelNeedsRebuild = true;
  s.totalAllocatedBytes += byteLen;
  s.buffers.insert_or_assign(bufAddr, entry);
}

void ps_gpu_invalidate_buffer(Rt &, uint64_t bufAddr) {
  PsGpuMetalState &s = ps_gpu_state();
  auto it = s.buffers.find(bufAddr);
  if (it != s.buffers.end()) {
    it->second.syncedToGpu = false;
    it->second.dirtyOnGpu = false;
    it->second.accelNeedsRebuild = true;
  }
}

void ps_gpu_invalidate_all_buffers(Rt &) {
  PsGpuMetalState &s = ps_gpu_state();
  for (auto &[bufAddr, entry] : s.buffers) {
    (void)bufAddr;
    entry.syncedToGpu = false;
    entry.accelNeedsRebuild = true;
  }
}

bool ps_gpu_has_raytracing() {
  PsGpuMetalState &s = ps_gpu_state();
  s.ensureInit();
  return s.hasRaytracing();
}
#else
void ps_gpu_sync(Rt &) {}
void ps_gpu_sync_buffer(Rt &, uint64_t) {}
void ps_gpu_init_zero_buffer(Rt &, uint64_t) {}
void ps_gpu_invalidate_buffer(Rt &, uint64_t) {}
void ps_gpu_invalidate_all_buffers(Rt &) {}
bool ps_gpu_has_raytracing() { return false; }
#endif
)CPP";

  // Emit per-kernel Metal dispatch helpers.
  for (size_t i = 0; i < module.functions.size(); ++i) {
    const SsaFunction &fn = module.functions[i];
    if (!fn.computeInfo.isCompute) {
      continue;
    }
    const IrComputeInfo &info = fn.computeInfo;
    std::string msl;
    ComputeMslInfo mslInfo;
    const bool hasMsl = tryEmitComputeMslSource(module, i, msl, &mslInfo);

    source << "bool " << kernelDispatchFnSymbol(i)
           << "(Rt &rt, uint64_t gx, uint64_t gy, uint64_t gz";
    for (size_t p = 0; p < info.params.size(); ++p) {
      source << ", uint64_t p" << p;
    }
    source << ") {\n";
    if (!hasMsl) {
      source << "#if defined(__APPLE__)\n"
             << "  PsGpuMetalState &s = ps_gpu_state();\n"
             << "  s.ensureInit();\n"
             << "  s.cpuFallbacks++;\n"
             << "#endif\n"
             << "  return false;\n"
             << "}\n\n";
      continue;
    }
    source << "#if defined(__APPLE__)\n"
           << "  PsGpuMetalState &s = ps_gpu_state();\n"
           << "  s.ensureInit();\n"
           << "  if (!s.available) {\n"
           << "    s.cpuFallbacks++;\n"
           << "    return false;\n"
           << "  }\n";
    if (mslInfo.usesHardwareRaytracing) {
      source << "  if (!s.hasRaytracing()) {\n"
             << "    s.cpuFallbacks++;\n"
             << "    return false;\n"
             << "  }\n";
    }
    source << "  const int32_t gxi = static_cast<int32_t>(static_cast<uint32_t>(gx));\n"
           << "  const int32_t gyi = static_cast<int32_t>(static_cast<uint32_t>(gy));\n"
           << "  const int32_t gzi = static_cast<int32_t>(static_cast<uint32_t>(gz));\n"
           << "  if (gxi <= 0 || gyi <= 0 || gzi <= 0) {\n"
           << "    return true;\n"
           << "  }\n"
           << "  static const char *const kMslSrc = " << cStringLiteral(msl) << ";\n"
           << "  id pipeline = s.getOrCompilePipeline(" << i << "ull, kMslSrc);\n"
           << "  if (pipeline == nullptr) {\n"
           << "    s.cpuFallbacks++;\n"
           << "    return false;\n"
           << "  }\n"
           << "  struct " << mslParamStructType(i) << " {\n";
    for (size_t p = 0; p < info.params.size(); ++p) {
      if (info.params[p].kind == IrComputeParamKind::Buffer) {
        source << "    uint32_t count_" << p << ";\n";
      } else {
        source << "    " << cppTypeForComputeIrType(info.params[p].elemType) << " scalar_" << p
               << ";\n";
      }
    }
    if (info.params.empty()) {
      source << "    uint32_t _unused;\n";
    }
    source << "  } params{};\n"
           << "  s.maybeEvictCleanBuffers();\n";

    std::vector<size_t> bufferParamIndices;
    for (size_t p = 0; p < info.params.size(); ++p) {
      if (info.params[p].kind == IrComputeParamKind::Buffer) {
        const uint32_t ek = elemKindCode(info.params[p].elemType);
        source << "  id buf_" << p << " = s.acquireBuffer(rt, p" << p << ", " << ek
               << "u, params.count_" << p << ");\n"
               << "  if (buf_" << p << " == nullptr) { s.cpuFallbacks++; return false; }\n";
        bufferParamIndices.push_back(p);
      } else if (info.params[p].elemType == IrValueType::F32) {
        source << "  params.scalar_" << p << " = ps_f32(p" << p << ");\n";
      } else {
        source << "  params.scalar_" << p << " = static_cast<int32_t>(static_cast<uint32_t>(p" << p
               << "));\n";
      }
    }
    for (const uint32_t bi : mslInfo.accelBufferParamIndices) {
      source << "  id accel_" << bi << " = s.acquireTriangleAccelStruct(rt, p" << bi << ", buf_"
             << bi << ", params.count_" << bi << ");\n"
             << "  if (accel_" << bi << " == nullptr) { s.cpuFallbacks++; return false; }\n";
    }
    source << "  void *psPool = objc_autoreleasePoolPush();\n"
           << "  id cmdBuf = s.ensureCommandBuffer();\n"
           << "  id encoder = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(\n"
           << "      cmdBuf, sel_registerName(\"computeCommandEncoder\"));\n"
           << "  reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend)(\n"
           << "      encoder, sel_registerName(\"setComputePipelineState:\"), pipeline);\n";
    uint32_t bindIdx = 0;
    for (const size_t p : bufferParamIndices) {
      source << "  reinterpret_cast<void (*)(id, SEL, id, unsigned long, unsigned long)>("
                "objc_msgSend)(\n"
             << "      encoder, sel_registerName(\"setBuffer:offset:atIndex:\"), buf_" << p
             << ", 0ul, " << bindIdx++ << "ul);\n";
    }
    source << "  reinterpret_cast<void (*)(id, SEL, const void *, unsigned long, unsigned long)>("
              "objc_msgSend)(\n"
           << "      encoder, sel_registerName(\"setBytes:length:atIndex:\"), &params, "
              "sizeof(params), "
           << bindIdx << "ul);\n";
    uint32_t accelBindIdx = bindIdx + 1;
    for (const uint32_t bi : mslInfo.accelBufferParamIndices) {
      source << "  reinterpret_cast<void (*)(id, SEL, id, unsigned long)>(objc_msgSend)(\n"
             << "      encoder, sel_registerName(\"setAccelerationStructure:atBufferIndex:\"), "
                "accel_"
             << bi << ", " << accelBindIdx++ << "ul);\n";
    }
    source << "  const unsigned long ugx = static_cast<unsigned long>(gxi);\n"
           << "  const unsigned long ugy = static_cast<unsigned long>(gyi);\n"
           << "  const unsigned long ugz = static_cast<unsigned long>(gzi);\n"
           << "  const unsigned long tw = ugx < " << info.workgroupX
           << "ul ? ugx : " << info.workgroupX << "ul;\n"
           << "  const unsigned long th = ugy < " << info.workgroupY
           << "ul ? ugy : " << info.workgroupY << "ul;\n"
           << "  const unsigned long td = ugz < " << info.workgroupZ
           << "ul ? ugz : " << info.workgroupZ << "ul;\n"
           << "  const PsMtlSize gridSize{ugx, ugy, ugz};\n"
           << "  const PsMtlSize groupSize{tw > 0ul ? tw : 1ul, th > 0ul ? th : 1ul, td > 0ul ? td "
              ": 1ul};\n"
           << "  reinterpret_cast<void (*)(id, SEL, PsMtlSize, PsMtlSize)>(objc_msgSend)(\n"
           << "      encoder, sel_registerName(\"dispatchThreads:threadsPerThreadgroup:\"), "
              "gridSize, groupSize);\n"
           << "  reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(\n"
           << "      encoder, sel_registerName(\"endEncoding\"));\n";
    for (const uint32_t p : mslInfo.writtenBufferParamIndices) {
      source << "  s.buffers[p" << p << "].dirtyOnGpu = true;\n";
    }
    source << "  s.stepCommandBufferChunk();\n"
           << "  objc_autoreleasePoolPop(psPool);\n"
           << "  s.metalDispatches++;\n";
    if (mslInfo.usesHardwareRaytracing) {
      source << "  s.hwRtDispatches++;\n";
    }
    source << "  return true;\n"
           << "#else\n"
           << "  (void)rt; (void)gx; (void)gy; (void)gz;\n";
    for (size_t p = 0; p < info.params.size(); ++p) {
      source << "  (void)p" << p << ";\n";
    }
    source << "  return false;\n"
           << "#endif\n"
           << "}\n\n";
  }
}

bool tryEmitComputeSyncOverride(std::ostringstream &source,
                                const SsaModule &module,
                                size_t fnIndex) {
  if (fnIndex >= module.functions.size()) {
    return false;
  }
  const SsaFunction &fn = module.functions[fnIndex];
  if (fn.name == kGpuSyncFnName && fn.parameterTypes.size() == 1) {
    source << "uint64_t " << functionSymbol(fnIndex) << "(Rt &rt, uint64_t a0) {\n"
           << "  ps_gpu_sync_buffer(rt, a0);\n"
           << "  return 0;\n"
           << "}\n\n";
    return true;
  }
  if (fn.name == kGpuInitZeroBufferFnName && fn.parameterTypes.size() == 1) {
    source << "uint64_t " << functionSymbol(fnIndex) << "(Rt &rt, uint64_t a0) {\n"
           << "  ps_gpu_init_zero_buffer(rt, a0);\n"
           << "  return 0;\n"
           << "}\n\n";
    return true;
  }
  if (fn.name == kGpuInvalidateBufferFnName && fn.parameterTypes.size() == 1) {
    source << "uint64_t " << functionSymbol(fnIndex) << "(Rt &rt, uint64_t a0) {\n"
           << "  ps_gpu_invalidate_buffer(rt, a0);\n"
           << "  return 0;\n"
           << "}\n\n";
    return true;
  }
  if (fn.name == kGpuHasRaytracingFnName && fn.parameterTypes.empty()) {
    source << "uint64_t " << functionSymbol(fnIndex) << "(Rt &rt) {\n"
           << "  (void)rt;\n"
           << "  return ps_gpu_has_raytracing() ? 1ull : 0ull;\n"
           << "}\n\n";
    return true;
  }
  return false;
}

std::string computeDispatchWrapperPrelude(const SsaModule &module, size_t fnIndex) {
  if (fnIndex >= module.functions.size()) {
    return {};
  }
  const SsaFunction &fn = module.functions[fnIndex];
  if (!fn.computeDispatchInfo.isDispatchWrapper) {
    return {};
  }
  const int kernelIndex = findKernelIndexByName(module, fn.computeDispatchInfo.kernelFunctionName);
  if (kernelIndex < 0) {
    return {};
  }
  std::ostringstream ss;
  ss << "  if (" << kernelDispatchFnSymbol(static_cast<size_t>(kernelIndex)) << "(rt";
  for (size_t p = 0; p < fn.parameterTypes.size(); ++p) {
    ss << ", a" << p;
  }
  ss << ")) {\n"
     << "    return 0;\n"
     << "  }\n"
     << "  ps_gpu_sync(rt);\n"
     << "  ps_gpu_invalidate_all_buffers(rt);\n";
  return ss.str();
}

} // namespace primec::optcpp
