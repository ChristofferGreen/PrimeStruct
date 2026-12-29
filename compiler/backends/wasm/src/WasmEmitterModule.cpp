#include "primec/backend/WasmEmitter.h"

#include "WasmEmitterByteHeap.h"
#include "WasmEmitterHeap.h"
#include "WasmEmitterInternal.h"
#include "WasmEmitterSimd.h"
#include "WasmEmitterStructured.h"
#include "WasmEmitterTextHeap.h"
#include "primec/ir/IrSimd.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <string>
#include <vector>

namespace primec {

namespace {

constexpr uint8_t WasmMagic[] = {0x00, 0x61, 0x73, 0x6d};
constexpr uint8_t WasmVersion[] = {0x01, 0x00, 0x00, 0x00};
constexpr uint8_t WasmMemoryKind = 0x02;
constexpr uint8_t WasmValueTypeI32 = 0x7f;
constexpr uint8_t WasmValueTypeI64 = 0x7e;
constexpr uint8_t WasmValueTypeF32 = 0x7d;
constexpr uint8_t WasmValueTypeF64 = 0x7c;

std::string wasmExportName(const std::string &path) {
  std::string name;
  name.reserve(path.size());
  for (char c : path) {
    if (c == '/') {
      if (!name.empty()) {
        name.push_back('_');
      }
      continue;
    }
    const unsigned char uc = static_cast<unsigned char>(c);
    if (std::isalnum(uc) != 0 || c == '_' || c == '$' || c == '.') {
      name.push_back(c);
    } else {
      name.push_back('_');
    }
  }
  if (name.empty()) {
    return "main";
  }
  return name;
}

bool inferFunctionType(const IrFunction &function, WasmFunctionType &outType, std::string &error) {
  bool hasReturnI32 = false;
  bool hasReturnI64 = false;
  bool hasReturnF32 = false;
  bool hasReturnF64 = false;
  bool hasReturnVoid = false;
  for (const IrInstruction &inst : function.instructions) {
    if (inst.op == IrOpcode::ReturnI32) {
      hasReturnI32 = true;
    } else if (inst.op == IrOpcode::ReturnI64) {
      hasReturnI64 = true;
    } else if (inst.op == IrOpcode::ReturnF32) {
      hasReturnF32 = true;
    } else if (inst.op == IrOpcode::ReturnF64) {
      hasReturnF64 = true;
    } else if (inst.op == IrOpcode::ReturnVoid) {
      hasReturnVoid = true;
    }
  }
  const uint32_t returnKindCount = (hasReturnI32 ? 1u : 0u) + (hasReturnI64 ? 1u : 0u) +
                                   (hasReturnF32 ? 1u : 0u) + (hasReturnF64 ? 1u : 0u) +
                                   (hasReturnVoid ? 1u : 0u);
  if (returnKindCount > 1u) {
    error = "wasm emitter does not support mixed return kinds in function: " + function.name;
    return false;
  }
  outType.params.clear();
  outType.results.clear();
  // Leading locals populated from caller-pushed arguments become wasm params.
  // IR locals carry no per-slot type today (see computeLocalLayout, which
  // treats the general local-index space as i32), so parameters are typed
  // i32 for now until real call lowering threads per-parameter
  // types through IrFunction.
  outType.params.assign(function.parameterCount, WasmValueTypeI32);
  if (hasReturnI32) {
    outType.results.push_back(WasmValueTypeI32);
  } else if (hasReturnI64) {
    outType.results.push_back(WasmValueTypeI64);
  } else if (hasReturnF32) {
    outType.results.push_back(WasmValueTypeF32);
  } else if (hasReturnF64) {
    outType.results.push_back(WasmValueTypeF64);
  }
  return true;
}

} // namespace

bool WasmEmitter::emitModule(const IrModule &input,
                             std::vector<uint8_t> &out,
                             std::string &error) const {
  std::vector<std::string> structured;
  structured.reserve(input.functions.size());
  for (const IrFunction &function : input.functions) {
    structured.push_back(function.name);
  }
  return emitModuleWith(input, structured, nullptr, out, error);
}

bool WasmEmitter::emitModuleFromSsa(const IrModule &meta,
                                    const SsaModule &ssa,
                                    std::vector<uint8_t> &out,
                                    std::string &error) const {
  return emitModuleWith(meta, {}, &ssa, out, error);
}

bool WasmEmitter::emitModuleWith(const IrModule &input,
                                 const std::vector<std::string> &structured,
                                 const SsaModule *ssaInput,
                                 std::vector<uint8_t> &out,
                                 std::string &error) const {
  error.clear();
  out.clear();

  IrModule structuredModule;
  std::vector<WasmStructuredFunction> structuredFunctions;
  const IrModule *current = nullptr;
  if (ssaInput != nullptr) {
    structureWasmSsaModule(*ssaInput, structuredModule, structuredFunctions);
    current = &structuredModule;
  } else {
    // A function whose prologue stores its parameters to other locals than 0..n-1 is rewritten to the canonical one.
    IrModule shifted;
    bool needsShift = false;
    for (const IrFunction &function : input.functions) {
      needsShift = needsShift || wasmFunctionNeedsParameterShift(function);
    }
    if (needsShift) {
      shifted = input;
      for (IrFunction &function : shifted.functions) {
        if (wasmFunctionNeedsParameterShift(function) &&
            !shiftWasmParameterLocals(function, error)) {
          return false;
        }
      }
    }
    current = needsShift ? &shifted : &input;
    // The functions whose control flow the SSA CFG structures are rewritten to the PSIR of that structure.
    structuredModule = *current;
    structureWasmModule(structuredModule, structured, structuredFunctions);
    current = &structuredModule;
  }
  const IrModule &module = *current;

  if (!module.functions.empty() &&
      (module.entryIndex < 0 ||
       static_cast<size_t>(module.entryIndex) >= module.functions.size())) {
    error = "invalid IR entry index";
    return false;
  }
  if (module.functions.empty() && module.entryIndex != -1) {
    error = "invalid IR entry index";
    return false;
  }

  std::vector<WasmFunctionType> functionTypes;
  functionTypes.reserve(module.functions.size());
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    WasmFunctionType functionType;
    if (!inferFunctionType(module.functions[functionIndex], functionType, error)) {
      return false;
    }
    functionTypes.push_back(std::move(functionType));
  }

  std::vector<WasmImport> imports;
  std::vector<WasmFunctionType> types;
  WasmRuntimeContext runtime;
  if (!buildWasiRuntimeContext(module, !browserProfile, imports, types, runtime, error)) {
    return false;
  }

  // A fused multiply-add is a helper function after the IR functions.
  for (const IrFunction &function : module.functions) {
    for (const IrInstruction &inst : function.instructions) {
      runtime.hasFma32 =
          runtime.hasFma32 || inst.op == IrOpcode::FmaF32 || inst.op == IrOpcode::SimdTernary;
      runtime.hasFma64 = runtime.hasFma64 || inst.op == IrOpcode::FmaF64;
      // Signed division always goes through a helper (`INT_MIN / -1` wraps); `DivU64` only has the zero check.
      runtime.hasDivisionHelper[0] = runtime.hasDivisionHelper[0] || inst.op == IrOpcode::DivI32;
      runtime.hasDivisionHelper[1] = runtime.hasDivisionHelper[1] || inst.op == IrOpcode::DivI64;
      if (runtime.hasDivisionFault) {
        runtime.hasDivisionHelper[2] = runtime.hasDivisionHelper[2] || inst.op == IrOpcode::DivU64;
      }
    }
  }
  uint32_t nextHelperFunction =
      runtime.functionIndexOffset + static_cast<uint32_t>(module.functions.size());
  if (runtime.hasFma32) {
    runtime.fma32Function = nextHelperFunction++;
  }
  if (runtime.hasFma64) {
    runtime.fma64Function = nextHelperFunction++;
  }
  for (size_t op = 0; op < WasmDivisionOpCount; ++op) {
    if (runtime.hasDivisionHelper[op]) {
      runtime.divisionHelperFunction[op] = nextHelperFunction++;
    }
  }

  if (runtime.hasStatFault) {
    runtime.statFaultFunction = nextHelperFunction++;
  }
  if (runtime.hasLocalMemory) {
    runtime.slotAddressFunction = nextHelperFunction++;
    runtime.growShadowStackFunction = nextHelperFunction++;
  }
  if (runtime.hasHeap) {
    for (size_t helper = 0; helper < WasmHeapHelperCount; ++helper) {
      runtime.heapFunction[helper] = nextHelperFunction++;
    }
  }
  if (runtime.hasBytes) {
    for (size_t helper = 0; helper < WasmByteHelperCount; ++helper) {
      runtime.byteFunction[helper] = nextHelperFunction++;
    }
  }
  if (runtime.hasSync) {
    runtime.syncFaultFunction = nextHelperFunction++;
  }
  if (runtime.hasAtomics && runtime.hasBytes) {
    runtime.atomicCellFunction = nextHelperFunction++;
  }
  if (runtime.hasText) {
    for (size_t helper = 0; helper < WasmTextHelperCount; ++helper) {
      runtime.textFunction[helper] = nextHelperFunction++;
    }
  }
  if (runtime.hasFloatText) {
    for (size_t helper = 0; helper < WasmFloatHelperCount; ++helper) {
      runtime.floatFunction[helper] = nextHelperFunction++;
    }
  }

  // Calls through function addresses: a table with a thunk for every function whose address is taken, and the type of
  // `call_indirect` per parameter count.
  runtime.addressTaken = wasmAddressTakenFunctions(module);
  const std::vector<uint32_t> indirectCounts =
      wasmIndirectParameterCounts(module, runtime.addressTaken);
  if (!indirectCounts.empty()) {
    runtime.indirectTypeIndex.assign(indirectCounts.back() + 1, UINT32_MAX);
    for (const uint32_t count : indirectCounts) {
      runtime.indirectTypeIndex[count] = static_cast<uint32_t>(types.size());
      types.push_back(wasmIndirectSignature(count));
    }
  }
  std::vector<std::pair<uint32_t, uint32_t>> tableElements;
  for (size_t f = 0; f < module.functions.size(); ++f) {
    if (runtime.addressTaken[f]) {
      tableElements.emplace_back(static_cast<uint32_t>(f), nextHelperFunction++);
    }
  }

  // The parameter types come from what the calls pass, the IR local types from what the functions store.
  std::vector<std::vector<uint8_t>> irLocalTypes;
  if (!inferWasmLocalTypes(
          module, functionTypes, runtime, structuredFunctions, irLocalTypes, error)) {
    return false;
  }

  for (size_t f = 0; f < structuredFunctions.size(); ++f) {
    if (structuredFunctions[f].structured) {
      groupStructuredLocalsByType(
          structuredModule.functions[f], structuredFunctions[f].ssa, irLocalTypes[f]);
    }
  }

  std::vector<uint32_t> functionTypeIndexes;
  std::vector<WasmCodeBody> codeBodies;
  types.reserve(types.size() + module.functions.size());
  functionTypeIndexes.reserve(module.functions.size());
  codeBodies.reserve(module.functions.size());

  const uint32_t firstFunctionTypeIndex = static_cast<uint32_t>(types.size());
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    types.push_back(functionTypes[functionIndex]);
    functionTypeIndexes.push_back(firstFunctionTypeIndex + static_cast<uint32_t>(functionIndex));
  }
  for (size_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
    WasmCodeBody codeBody;
    if (!lowerFunctionCode(module.functions[functionIndex],
                           functionTypes,
                           runtime,
                           irLocalTypes[functionIndex],
                           structuredFunctions[functionIndex].structured
                               ? &structuredFunctions[functionIndex]
                               : nullptr,
                           codeBody,
                           error)) {
      return false;
    }
    codeBodies.push_back(std::move(codeBody));
  }

  for (const bool isF64 : {false, true}) {
    if (!(isF64 ? runtime.hasFma64 : runtime.hasFma32)) {
      continue;
    }
    const uint8_t type = isF64 ? WasmValueTypeF64 : WasmValueTypeF32;
    WasmFunctionType helperType;
    helperType.params = {type, type, type};
    helperType.results = {type};
    functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
    types.push_back(std::move(helperType));
    codeBodies.push_back(buildWasmFmaHelperBody(isF64));
  }

  for (size_t op = 0; op < WasmDivisionOpCount; ++op) {
    if (!runtime.hasDivisionHelper[op]) {
      continue;
    }
    const uint8_t type = op == 0 ? WasmTypeI32 : WasmTypeI64;
    WasmFunctionType helperType;
    helperType.params = {type, type};
    helperType.results = {type};
    functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
    types.push_back(std::move(helperType));
    codeBodies.push_back(buildWasmDivisionHelperBody(static_cast<WasmDivisionOp>(op), runtime));
  }

  if (runtime.hasStatFault) {
    WasmFunctionType helperType;
    helperType.params = {WasmTypeI64};
    functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
    types.push_back(std::move(helperType));
    codeBodies.push_back(buildWasmStatFaultHelperBody(runtime));
  }

  if (runtime.hasLocalMemory) {
    WasmFunctionType helperType;
    helperType.params = {WasmTypeI64};
    helperType.results = {WasmTypeI32};
    functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
    types.push_back(std::move(helperType));
    codeBodies.push_back(buildWasmSlotAddressHelperBody(runtime));

    WasmFunctionType growType;
    growType.params = {WasmTypeI32};
    functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
    types.push_back(std::move(growType));
    codeBodies.push_back(buildWasmShadowGrowHelperBody(runtime));
  }
  if (runtime.hasHeap) {
    for (size_t helper = 0; helper < WasmHeapHelperCount; ++helper) {
      functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
      types.push_back(wasmHeapHelperType(static_cast<WasmHeapHelper>(helper)));
      codeBodies.push_back(buildWasmHeapHelperBody(static_cast<WasmHeapHelper>(helper), runtime));
    }
  }
  if (runtime.hasBytes) {
    for (size_t helper = 0; helper < WasmByteHelperCount; ++helper) {
      functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
      types.push_back(wasmByteHelperType(static_cast<WasmByteHelper>(helper)));
      codeBodies.push_back(buildWasmByteHelperBody(static_cast<WasmByteHelper>(helper), runtime));
    }
  }
  if (runtime.syncFaultFunction != 0) {
    WasmFunctionType helperType;
    helperType.params = {WasmTypeI32};
    functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
    types.push_back(std::move(helperType));
    codeBodies.push_back(buildWasmSyncFaultHelperBody(runtime));
  }
  if (runtime.atomicCellFunction != 0) {
    WasmFunctionType helperType;
    helperType.params = {WasmTypeI64};
    helperType.results = {WasmTypeI32};
    functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
    types.push_back(std::move(helperType));
    codeBodies.push_back(buildWasmAtomicCellHelperBody(runtime));
  }
  if (runtime.hasText) {
    for (size_t helper = 0; helper < WasmTextHelperCount; ++helper) {
      functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
      types.push_back(wasmTextHelperType(static_cast<WasmTextHelper>(helper)));
      codeBodies.push_back(buildWasmTextHelperBody(static_cast<WasmTextHelper>(helper), runtime));
    }
  }
  if (runtime.hasFloatText) {
    for (size_t helper = 0; helper < WasmFloatHelperCount; ++helper) {
      functionTypeIndexes.push_back(static_cast<uint32_t>(types.size()));
      types.push_back(wasmFloatHelperType(static_cast<WasmFloatHelper>(helper)));
      codeBodies.push_back(buildWasmFloatHelperBody(static_cast<WasmFloatHelper>(helper), runtime));
    }
  }

  for (const auto &[tableIndex, thunkFunction] : tableElements) {
    (void)thunkFunction;
    const IrFunction &callee = module.functions[tableIndex];
    functionTypeIndexes.push_back(runtime.indirectTypeIndex[callee.parameterCount]);
    codeBodies.push_back(buildWasmIndirectThunkBody(functionTypes[tableIndex],
                                                    runtime.functionIndexOffset + tableIndex));
  }

  std::vector<WasmExport> exports;
  if (module.entryIndex >= 0) {
    WasmExport exportEntry;
    exportEntry.name =
        wasmExportName(module.functions[static_cast<size_t>(module.entryIndex)].name);
    exportEntry.kind = WasmFunctionKind;
    exportEntry.index = runtime.functionIndexOffset + static_cast<uint32_t>(module.entryIndex);
    exports.push_back(std::move(exportEntry));
  }
  if (!runtime.memories.empty()) {
    // A WASI host reads and writes the module's memory by this name (the WASI ABI requires the export).
    WasmExport memoryExport;
    memoryExport.name = "memory";
    memoryExport.kind = WasmMemoryKind;
    memoryExport.index = 0;
    exports.push_back(std::move(memoryExport));
  }

  const std::vector<WasmMemoryLimit> &memories = runtime.memories;
  const std::vector<WasmDataSegment> &dataSegments = runtime.dataSegments;

  out.insert(out.end(), std::begin(WasmMagic), std::end(WasmMagic));
  out.insert(out.end(), std::begin(WasmVersion), std::end(WasmVersion));

  std::vector<uint8_t> payload;
  if (!encodeTypeSection(types, payload, error) ||
      !appendSection(WasmSectionType, payload, out, error)) {
    return false;
  }
  if (!encodeImportSection(imports, payload, error) ||
      !appendSection(WasmSectionImport, payload, out, error)) {
    return false;
  }
  if (!encodeFunctionSection(functionTypeIndexes, payload, error) ||
      !appendSection(WasmSectionFunction, payload, out, error)) {
    return false;
  }
  if (!indirectCounts.empty() &&
      (!encodeTableSection(static_cast<uint32_t>(module.functions.size()), payload, error) ||
       !appendSection(WasmSectionTable, payload, out, error))) {
    return false;
  }
  if (!memories.empty() && (!encodeMemorySection(memories, payload, error) ||
                            !appendSection(WasmSectionMemory, payload, out, error))) {
    return false;
  }
  std::vector<uint32_t> heapGlobalInitials;
  if (runtime.hasHeap) {
    // In the order of WasmGlobalHeapSize on: nothing handed out, no free runs, no live blocks; the regions and their
    // room; the shadow stack's base, which is the last region of the memory.
    heapGlobalInitials = {0u,
                          0u,
                          0u,
                          runtime.heapValues,
                          runtime.heapStates,
                          runtime.heapCounts,
                          runtime.heapRuns,
                          WasmHeapInitialSlots,
                          runtime.shadowBase,
                          1u};
    if (runtime.hasBytes) {
      // In the order of WasmGlobalByteSize on: nothing handed out, no free runs, generation 0, the room and the
      // regions' base addresses.
      heapGlobalInitials.insert(heapGlobalInitials.end(),
                                {0u,
                                 0u,
                                 0u,
                                 WasmByteInitialGranules,
                                 runtime.byteBase,
                                 runtime.byteOwner,
                                 runtime.byteCounts,
                                 runtime.byteGens,
                                 runtime.byteRuns});
    }
    if (runtime.hasText) {
      const std::vector<uint32_t> textInitials = wasmTextGlobalInitials(runtime);
      heapGlobalInitials.insert(heapGlobalInitials.end(), textInitials.begin(), textInitials.end());
    }
  }
  if (runtime.hasLocalMemory &&
      (!encodeShadowStackGlobalSection(runtime.shadowSlots, heapGlobalInitials, payload, error) ||
       !appendSection(WasmSectionGlobal, payload, out, error))) {
    return false;
  }
  if (!encodeExportSection(exports, payload, error) ||
      !appendSection(WasmSectionExport, payload, out, error)) {
    return false;
  }
  if (!tableElements.empty() && (!encodeElementSection(tableElements, payload, error) ||
                                 !appendSection(WasmSectionElement, payload, out, error))) {
    return false;
  }
  if (!encodeCodeSection(codeBodies, payload, error) ||
      !appendSection(WasmSectionCode, payload, out, error)) {
    return false;
  }
  if (!encodeDataSection(dataSegments, payload, error) ||
      !appendSection(WasmSectionData, payload, out, error)) {
    return false;
  }

  return true;
}

bool WasmEmitter::emitSsaModule(const SsaModule &ssaModule,
                                std::vector<uint8_t> &out,
                                std::string &error) const {
  return emitWasmSimdSsaModule(ssaModule, browserProfile, out, error);
}

} // namespace primec
