#include "WasmEmitterSimd.h"
#include "WasmEmitterSimdInternal.h"

namespace primec {

using namespace wasm_simd_detail;

namespace {

WasmCodeBody buildAllocBytesBody() {
  // (i64 size) -> i64 ptr
  // Align size up to 16 bytes; grow memory if needed; record (base, size) in AllocTable.
  WasmCodeBody body;
  encodeLocalDecls({WasmTypeI32, WasmTypeI32, WasmTypeI32, WasmTypeI32}, body.localDecls);
  auto &o = body.instructions;
  constexpr uint32_t ParamSize = 0, Base = 1, Aligned = 2, NeedPages = 3, CurPages = 4;

  // If size == 0 -> return 0
  emitLocalGet(ParamSize, o);
  o.push_back(WasmOpI64Eqz);
  o.push_back(WasmOpIf);
  o.push_back(WasmTypeI64);
  emitI64Const(0, o);
  o.push_back(WasmOpElse);

  o.push_back(WasmOpGlobalGet);
  appendU32Leb(GlobalHeapBump, o);
  emitLocalSet(Base, o);

  // Aligned = (size + 15) & ~15
  emitLocalGet(ParamSize, o);
  o.push_back(WasmOpI32WrapI64);
  emitI32Const(15, o);
  o.push_back(WasmOpI32Add);
  emitI32Const(-16, o);
  o.push_back(WasmOpI32And);
  emitLocalSet(Aligned, o);

  // Ensure linear memory covers Base + Aligned
  emitLocalGet(Base, o);
  emitLocalGet(Aligned, o);
  o.push_back(WasmOpI32Add);
  emitI32Const(65535, o);
  o.push_back(WasmOpI32Add);
  emitI32Const(16, o);
  o.push_back(WasmOpI32ShrU);
  emitLocalSet(NeedPages, o);

  o.push_back(WasmOpMemorySize);
  o.push_back(0x00);
  emitLocalSet(CurPages, o);

  emitLocalGet(NeedPages, o);
  emitLocalGet(CurPages, o);
  o.push_back(WasmOpI32GtU);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  emitLocalGet(NeedPages, o);
  emitLocalGet(CurPages, o);
  o.push_back(WasmOpI32Sub);
  o.push_back(WasmOpMemoryGrow);
  o.push_back(0x00);
  o.push_back(WasmOpDrop);
  o.push_back(WasmOpEnd);

  // Update heapBump
  emitLocalGet(Base, o);
  emitLocalGet(Aligned, o);
  o.push_back(WasmOpI32Add);
  o.push_back(WasmOpGlobalSet);
  appendU32Leb(GlobalHeapBump, o);

  // Record entry in AllocTable if allocCount < AllocTableMax
  o.push_back(WasmOpGlobalGet);
  appendU32Leb(GlobalAllocCount, o);
  emitI32Const(static_cast<int32_t>(AllocTableMax), o);
  o.push_back(WasmOpI32LtU);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  // slotAddr = AllocTableBase + allocCount * 16
  o.push_back(WasmOpGlobalGet);
  appendU32Leb(GlobalAllocCount, o);
  emitI32Const(4, o);
  o.push_back(WasmOpI32Shl);
  emitI32Const(static_cast<int32_t>(AllocTableBase), o);
  o.push_back(WasmOpI32Add);
  emitLocalSet(CurPages, o);

  emitLocalGet(CurPages, o);
  emitLocalGet(Base, o);
  o.push_back(WasmOpI64ExtendI32U);
  o.push_back(WasmOpI64Store);
  appendU32Leb(3, o);
  appendU32Leb(0, o);

  emitLocalGet(CurPages, o);
  emitLocalGet(ParamSize, o);
  o.push_back(WasmOpI64Store);
  appendU32Leb(3, o);
  appendU32Leb(8, o);

  o.push_back(WasmOpGlobalGet);
  appendU32Leb(GlobalAllocCount, o);
  emitI32Const(1, o);
  o.push_back(WasmOpI32Add);
  o.push_back(WasmOpGlobalSet);
  appendU32Leb(GlobalAllocCount, o);
  o.push_back(WasmOpEnd);

  emitLocalGet(Base, o);
  o.push_back(WasmOpI64ExtendI32U);
  o.push_back(WasmOpEnd);
  o.push_back(WasmOpEnd);
  return body;
}

WasmCodeBody buildCheckSimdAddrBody(uint32_t procExitFn, bool browserProfile) {
  // (i64 addr, i32 alignExp) -> i32 linearAddr
  // Checks NullPointer, Misaligned, OutOfBounds (including partial overhang < 16 bytes).
  WasmCodeBody body;
  encodeLocalDecls({WasmTypeI32, WasmTypeI32, WasmTypeI64, WasmTypeI64, WasmTypeI64},
                   body.localDecls);
  auto &o = body.instructions;
  constexpr uint32_t Addr = 0, AlignExp = 1, Idx = 2, Slot = 3, Base = 4, Size = 5, Off = 6;

  // NullPointer
  emitLocalGet(Addr, o);
  o.push_back(WasmOpI64Eqz);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  emitFault(procExitFn, browserProfile, o);
  o.push_back(WasmOpEnd);

  // Misaligned: (addr & ((1 << alignExp) - 1)) != 0
  emitLocalGet(Addr, o);
  emitI64Const(1, o);
  emitLocalGet(AlignExp, o);
  o.push_back(WasmOpI64ExtendI32U);
  o.push_back(WasmOpI64Shl);
  emitI64Const(1, o);
  o.push_back(WasmOpI64Sub);
  o.push_back(WasmOpI64And);
  o.push_back(WasmOpI64Eqz);
  o.push_back(WasmOpI32Eqz);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  emitFault(procExitFn, browserProfile, o);
  o.push_back(WasmOpEnd);

  // Scan AllocTable for entry covering [addr, addr + 16)
  emitI32Const(0, o);
  emitLocalSet(Idx, o);
  o.push_back(WasmOpBlock);
  o.push_back(0x40);
  o.push_back(WasmOpLoop);
  o.push_back(0x40);

  emitLocalGet(Idx, o);
  o.push_back(WasmOpGlobalGet);
  appendU32Leb(GlobalAllocCount, o);
  o.push_back(WasmOpI32GeU);
  o.push_back(WasmOpBrIf);
  appendU32Leb(1, o);

  emitLocalGet(Idx, o);
  emitI32Const(4, o);
  o.push_back(WasmOpI32Shl);
  emitI32Const(static_cast<int32_t>(AllocTableBase), o);
  o.push_back(WasmOpI32Add);
  emitLocalSet(Slot, o);

  emitLocalGet(Slot, o);
  o.push_back(WasmOpI64Load);
  appendU32Leb(3, o);
  appendU32Leb(0, o);
  emitLocalSet(Base, o);

  emitLocalGet(Slot, o);
  o.push_back(WasmOpI64Load);
  appendU32Leb(3, o);
  appendU32Leb(8, o);
  emitLocalSet(Size, o);

  // If base != 0 && addr >= base && (addr - base) <= size && (size - (addr - base)) >= 16
  emitLocalGet(Base, o);
  emitI64Const(0, o);
  o.push_back(WasmOpI64Ne);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  emitLocalGet(Addr, o);
  emitLocalGet(Base, o);
  o.push_back(WasmOpI64GeU);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  emitLocalGet(Addr, o);
  emitLocalGet(Base, o);
  o.push_back(WasmOpI64Sub);
  emitLocalSet(Off, o);
  emitLocalGet(Off, o);
  emitLocalGet(Size, o);
  o.push_back(WasmOpI64LeU);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  emitLocalGet(Size, o);
  emitLocalGet(Off, o);
  o.push_back(WasmOpI64Sub);
  emitI64Const(16, o);
  o.push_back(WasmOpI64GeU);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  emitLocalGet(Addr, o);
  o.push_back(WasmOpI32WrapI64);
  o.push_back(WasmOpReturn);
  o.push_back(WasmOpEnd);
  o.push_back(WasmOpEnd);
  o.push_back(WasmOpEnd);
  o.push_back(WasmOpEnd);

  emitLocalGet(Idx, o);
  emitI32Const(1, o);
  o.push_back(WasmOpI32Add);
  emitLocalSet(Idx, o);
  o.push_back(WasmOpBr);
  appendU32Leb(0, o);

  o.push_back(WasmOpEnd);
  o.push_back(WasmOpEnd);

  emitFault(procExitFn, browserProfile, o);
  emitI32Const(0, o);
  o.push_back(WasmOpEnd);
  return body;
}

WasmCodeBody buildPrintI64Body(uint32_t fdWriteFn) {
  // (i64 value, i32 isNewline) -> ()
  // Prints signed decimal i64 to stdout via WASI fd_write.
  WasmCodeBody body;
  encodeLocalDecls({WasmTypeI32, WasmTypeI32, WasmTypeI64, WasmTypeI32}, body.localDecls);
  auto &o = body.instructions;
  constexpr uint32_t Val = 0, Newline = 1, Pos = 2, Neg = 3, Rem = 4, Len = 5;

  emitI32Const(static_cast<int32_t>(IoScratchDigits + 31), o);
  emitLocalSet(Pos, o);

  emitLocalGet(Newline, o);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  emitLocalGet(Pos, o);
  emitI32Const(10, o);
  o.push_back(WasmOpI32Store8);
  appendU32Leb(0, o);
  appendU32Leb(0, o);
  emitLocalGet(Pos, o);
  emitI32Const(1, o);
  o.push_back(WasmOpI32Sub);
  emitLocalSet(Pos, o);
  o.push_back(WasmOpEnd);

  // Check sign
  emitLocalGet(Val, o);
  emitI64Const(0, o);
  o.push_back(WasmOpI64LtS);
  emitLocalSet(Neg, o);
  emitLocalGet(Neg, o);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  emitI64Const(0, o);
  emitLocalGet(Val, o);
  o.push_back(WasmOpI64Sub);
  emitLocalSet(Val, o);
  o.push_back(WasmOpEnd);

  // Emit digits in reverse (unsigned division handles INT64_MIN cleanly)
  o.push_back(WasmOpLoop);
  o.push_back(0x40);
  emitLocalGet(Val, o);
  emitI64Const(10, o);
  o.push_back(0x82); // i64.rem_u
  emitLocalSet(Rem, o);
  emitLocalGet(Pos, o);
  emitLocalGet(Rem, o);
  o.push_back(WasmOpI32WrapI64);
  emitI32Const('0', o);
  o.push_back(WasmOpI32Add);
  o.push_back(WasmOpI32Store8);
  appendU32Leb(0, o);
  appendU32Leb(0, o);
  emitLocalGet(Pos, o);
  emitI32Const(1, o);
  o.push_back(WasmOpI32Sub);
  emitLocalSet(Pos, o);
  emitLocalGet(Val, o);
  emitI64Const(10, o);
  o.push_back(0x80); // i64.div_u
  o.push_back(WasmOpLocalTee);
  appendU32Leb(Val, o);
  emitI64Const(0, o);
  o.push_back(WasmOpI64Ne);
  o.push_back(WasmOpBrIf);
  appendU32Leb(0, o);
  o.push_back(WasmOpEnd);

  emitLocalGet(Neg, o);
  o.push_back(WasmOpIf);
  o.push_back(0x40);
  emitLocalGet(Pos, o);
  emitI32Const('-', o);
  o.push_back(WasmOpI32Store8);
  appendU32Leb(0, o);
  appendU32Leb(0, o);
  emitLocalGet(Pos, o);
  emitI32Const(1, o);
  o.push_back(WasmOpI32Sub);
  emitLocalSet(Pos, o);
  o.push_back(WasmOpEnd);

  emitLocalGet(Pos, o);
  emitI32Const(1, o);
  o.push_back(WasmOpI32Add);
  emitLocalSet(Pos, o);

  emitI32Const(static_cast<int32_t>(IoScratchDigits + 32), o);
  emitLocalGet(Pos, o);
  o.push_back(WasmOpI32Sub);
  emitLocalSet(Len, o);

  // iov = { Pos, Len }
  emitI32Const(static_cast<int32_t>(IoScratchIov), o);
  emitLocalGet(Pos, o);
  o.push_back(WasmOpI32Store);
  appendU32Leb(2, o);
  appendU32Leb(0, o);
  emitI32Const(static_cast<int32_t>(IoScratchIov + 4), o);
  emitLocalGet(Len, o);
  o.push_back(WasmOpI32Store);
  appendU32Leb(2, o);
  appendU32Leb(0, o);

  emitI32Const(1, o); // stdout
  emitI32Const(static_cast<int32_t>(IoScratchIov), o);
  emitI32Const(1, o);
  emitI32Const(static_cast<int32_t>(IoScratchWritten), o);
  emitCall(fdWriteFn, o);
  o.push_back(WasmOpDrop);
  o.push_back(WasmOpEnd);
  return body;
}


} // namespace

bool validateWasmSimdAbi(const SsaModule &ssaModule, std::string &error) {
  for (const SsaFunction &fn : ssaModule.functions) {
    if (isSimdSsaType(fn.returnType)) {
      error = "wasm emitter does not support SIMD return types in " + fn.name;
      return false;
    }
    for (const SsaType paramType : fn.parameterTypes) {
      if (isSimdSsaType(paramType)) {
        error = "wasm emitter does not support SIMD parameters in " + fn.name;
        return false;
      }
    }
  }
  return true;
}

bool emitWasmSimdSsaModule(const SsaModule &ssaModule,
                           bool browserProfile,
                           std::vector<uint8_t> &out,
                           std::string &error) {
  error.clear();
  out.clear();
  if (!validateWasmSimdAbi(ssaModule, error)) {
    return false;
  }
  if (ssaModule.entryIndex < 0 ||
      static_cast<size_t>(ssaModule.entryIndex) >= ssaModule.functions.size()) {
    error = "wasm simd: invalid SSA entry index";
    return false;
  }

  std::vector<WasmFunctionType> types;
  std::vector<WasmImport> imports;
  std::vector<uint32_t> funcTypeIndices;
  std::vector<WasmCodeBody> bodies;

  uint32_t fdWriteFn = UINT32_MAX;
  uint32_t procExitFn = UINT32_MAX;
  uint32_t importCount = 0;

  if (!browserProfile) {
    // fd_write(i32, i32, i32, i32) -> i32
    types.push_back({{WasmTypeI32, WasmTypeI32, WasmTypeI32, WasmTypeI32}, {WasmTypeI32}});
    imports.push_back({"wasi_snapshot_preview1", "fd_write", WasmFunctionKind, 0});
    fdWriteFn = importCount++;
    // proc_exit(i32) -> ()
    types.push_back({{WasmTypeI32}, {}});
    imports.push_back({"wasi_snapshot_preview1", "proc_exit", WasmFunctionKind, 1});
    procExitFn = importCount++;
  }

  const uint32_t helperBase = importCount;
  const uint32_t fma32Fn = helperBase;
  const uint32_t allocBytesFn = helperBase + 1;
  const uint32_t checkAddrFn = helperBase + 2;
  const uint32_t printI64Fn = browserProfile ? UINT32_MAX : (helperBase + 3);
  const uint32_t userFnBase = helperBase + (browserProfile ? 3u : 4u);

  // fma32: (f32, f32, f32) -> f32
  funcTypeIndices.push_back(static_cast<uint32_t>(types.size()));
  types.push_back({{WasmTypeF32, WasmTypeF32, WasmTypeF32}, {WasmTypeF32}});
  bodies.push_back(buildWasmFmaHelperBody(false));

  // allocBytes: (i64) -> i64
  funcTypeIndices.push_back(static_cast<uint32_t>(types.size()));
  types.push_back({{WasmTypeI64}, {WasmTypeI64}});
  bodies.push_back(buildAllocBytesBody());

  // checkSimdAddr: (i64, i32) -> i32
  funcTypeIndices.push_back(static_cast<uint32_t>(types.size()));
  types.push_back({{WasmTypeI64, WasmTypeI32}, {WasmTypeI32}});
  bodies.push_back(buildCheckSimdAddrBody(procExitFn, browserProfile));

  if (!browserProfile) {
    funcTypeIndices.push_back(static_cast<uint32_t>(types.size()));
    types.push_back({{WasmTypeI64, WasmTypeI32}, {}});
    bodies.push_back(buildPrintI64Body(fdWriteFn));
  }

  for (const SsaFunction &fn : ssaModule.functions) {
    WasmFunctionType fnType;
    for (const SsaType pt : fn.parameterTypes) {
      fnType.params.push_back(ssaTypeToWasmType(pt));
    }
    if (fn.returnType != SsaType::Void) {
      fnType.results.push_back(ssaTypeToWasmType(fn.returnType));
    }
    funcTypeIndices.push_back(static_cast<uint32_t>(types.size()));
    types.push_back(std::move(fnType));

    WasmCodeBody body;
    if (!emitSimdSsaFunctionBody(fn,
                                 fma32Fn,
                                 allocBytesFn,
                                 checkAddrFn,
                                 printI64Fn,
                                 procExitFn,
                                 browserProfile,
                                 body,
                                 error)) {
      return false;
    }
    bodies.push_back(std::move(body));
  }

  // Emit module binary
  constexpr uint8_t WasmMagic[] = {0x00, 0x61, 0x73, 0x6d};
  constexpr uint8_t WasmVersion[] = {0x01, 0x00, 0x00, 0x00};
  out.insert(out.end(), std::begin(WasmMagic), std::end(WasmMagic));
  out.insert(out.end(), std::begin(WasmVersion), std::end(WasmVersion));

  std::vector<uint8_t> payload;
  if (!encodeTypeSection(types, payload, error) ||
      !appendSection(WasmSectionType, payload, out, error)) {
    return false;
  }
  if (!imports.empty()) {
    if (!encodeImportSection(imports, payload, error) ||
        !appendSection(WasmSectionImport, payload, out, error)) {
      return false;
    }
  }
  if (!encodeFunctionSection(funcTypeIndices, payload, error) ||
      !appendSection(WasmSectionFunction, payload, out, error)) {
    return false;
  }

  // Memory section: 1 memory, min 1 page (64 KiB)
  payload.clear();
  appendU32Leb(1, payload);
  payload.push_back(0x00);
  appendU32Leb(1, payload);
  if (!appendSection(WasmSectionMemory, payload, out, error)) {
    return false;
  }

  // Global section: heapBump = HeapInitialBase, allocCount = 0
  payload.clear();
  appendU32Leb(2, payload);
  payload.push_back(WasmTypeI32);
  payload.push_back(0x01);
  emitI32Const(static_cast<int32_t>(HeapInitialBase), payload);
  payload.push_back(WasmOpEnd);
  payload.push_back(WasmTypeI32);
  payload.push_back(0x01);
  emitI32Const(0, payload);
  payload.push_back(WasmOpEnd);
  if (!appendSection(WasmSectionGlobal, payload, out, error)) {
    return false;
  }

  // Export section: entry function (name stripped of leading '/') + memory
  std::string entryName = ssaModule.functions[static_cast<size_t>(ssaModule.entryIndex)].name;
  if (!entryName.empty() && entryName.front() == '/') {
    entryName.erase(entryName.begin());
  }
  payload.clear();
  appendU32Leb(2, payload);
  appendU32Leb(static_cast<uint32_t>(entryName.size()), payload);
  payload.insert(payload.end(), entryName.begin(), entryName.end());
  payload.push_back(WasmFunctionKind);
  appendU32Leb(userFnBase + static_cast<uint32_t>(ssaModule.entryIndex), payload);
  const std::string memName = "memory";
  appendU32Leb(static_cast<uint32_t>(memName.size()), payload);
  payload.insert(payload.end(), memName.begin(), memName.end());
  payload.push_back(0x02);
  appendU32Leb(0, payload);
  if (!appendSection(WasmSectionExport, payload, out, error)) {
    return false;
  }

  if (!encodeCodeSection(bodies, payload, error) ||
      !appendSection(WasmSectionCode, payload, out, error)) {
    return false;
  }
  return true;
}

} // namespace primec
