#include "primec/ir/ssa/SsaOpSignature.h"

#include "primec/ir/IrSimd.h"

#include <utility>

namespace primec {
namespace {

constexpr SsaTypeMask MaskI32 = ssaMaskOf(SsaType::I32);
constexpr SsaTypeMask MaskI64 = ssaMaskOf(SsaType::I64);
constexpr SsaTypeMask MaskU64 = ssaMaskOf(SsaType::U64);
constexpr SsaTypeMask MaskF32 = ssaMaskOf(SsaType::F32);
constexpr SsaTypeMask MaskF64 = ssaMaskOf(SsaType::F64);
constexpr SsaTypeMask MaskPtr = ssaMaskOf(SsaType::Ptr);

// Builds the signature of one opcode; each helper fills `out` and reports Ok.
struct SignatureBuilder {
  SsaOpSignature &out;

  SsaSignatureStatus none(std::vector<SsaTypeMask> operands) const {
    out.operands = std::move(operands);
    out.resultKind = SsaResultKind::None;
    return SsaSignatureStatus::Ok;
  }
  SsaSignatureStatus fixed(std::vector<SsaTypeMask> operands, SsaType result) const {
    out.operands = std::move(operands);
    out.resultKind = SsaResultKind::Fixed;
    out.result = result;
    return SsaSignatureStatus::Ok;
  }
  SsaSignatureStatus free(std::vector<SsaTypeMask> operands) const {
    out.operands = std::move(operands);
    out.resultKind = SsaResultKind::Free;
    return SsaSignatureStatus::Ok;
  }
  SsaSignatureStatus sameAs(std::vector<SsaTypeMask> operands, uint32_t operand) const {
    out.operands = std::move(operands);
    out.resultKind = SsaResultKind::SameAsOperand;
    out.resultOperand = operand;
    return SsaSignatureStatus::Ok;
  }
};

SsaType atomicWidthType(uint64_t imm) {
  return imm == 32 ? SsaType::I32 : SsaType::I64;
}

SsaSignatureStatus callSignature(const SsaModule &module,
                                 const SignatureBuilder &build,
                                 uint64_t imm,
                                 bool hasResult,
                                 SsaType taskResult) {
  if (imm >= module.functions.size()) {
    return SsaSignatureStatus::BadImmediate;
  }
  const SsaFunction &callee = module.functions[static_cast<size_t>(imm)];
  std::vector<SsaTypeMask> operands;
  operands.reserve(callee.parameterTypes.size());
  for (const SsaType type : callee.parameterTypes) {
    operands.push_back(ssaMaskOf(type));
  }
  if (taskResult != SsaType::Void) {
    return build.fixed(std::move(operands), taskResult);
  }
  if (!hasResult) {
    return build.none(std::move(operands));
  }
  if (callee.returnType == SsaType::Void) {
    // A Call of a function that returns nothing has no result to type.
    return SsaSignatureStatus::BadImmediate;
  }
  return build.fixed(std::move(operands), callee.returnType);
}

SsaSignatureStatus
hostCallSignature(const SsaModule &module, const SignatureBuilder &build, uint64_t imm) {
  if (imm >= module.hostImports.size()) {
    return SsaSignatureStatus::BadImmediate;
  }
  const IrHostImport &import = module.hostImports[static_cast<size_t>(imm)];
  std::vector<SsaTypeMask> operands;
  operands.reserve(import.parameters.size());
  for (const IrHostValueKind kind : import.parameters) {
    operands.push_back(ssaMaskOf(ssaTypeOfHostKind(kind)));
  }
  if (import.returnKind == IrHostValueKind::Void) {
    return build.none(std::move(operands));
  }
  return build.fixed(std::move(operands), ssaTypeOfHostKind(import.returnKind));
}

SsaType ssaTypeOfForeignKind(IrForeignValueKind kind) {
  switch (kind) {
  case IrForeignValueKind::F32:
    return SsaType::F32;
  case IrForeignValueKind::F64:
    return SsaType::F64;
  case IrForeignValueKind::Bool:
    return SsaType::Bool;
  case IrForeignValueKind::I8:
  case IrForeignValueKind::I16:
  case IrForeignValueKind::I32:
  case IrForeignValueKind::U16:
    return SsaType::I32;
  case IrForeignValueKind::U8:
    return SsaType::U8;
  case IrForeignValueKind::U32:
    return SsaType::I64;
  case IrForeignValueKind::Pointer:
    return SsaType::U64;
  case IrForeignValueKind::I64:
    return SsaType::I64;
  case IrForeignValueKind::U64:
    return SsaType::U64;
  case IrForeignValueKind::Void:
    break;
  }
  return SsaType::Void;
}

SsaSignatureStatus
foreignCallSignature(const SsaModule &module, const SignatureBuilder &build, uint64_t imm) {
  if (imm >= module.foreignImports.size()) {
    return SsaSignatureStatus::BadImmediate;
  }
  const IrForeignImport &import = module.foreignImports[static_cast<size_t>(imm)];
  std::vector<SsaTypeMask> operands;
  operands.reserve(import.parameters.size());
  for (const IrForeignValueKind kind : import.parameters) {
    operands.push_back(ssaMaskOf(ssaTypeOfForeignKind(kind)));
  }
  if (import.returnKind == IrForeignValueKind::Void) {
    return build.none(std::move(operands));
  }
  return build.fixed(std::move(operands), ssaTypeOfForeignKind(import.returnKind));
}

SsaSignatureStatus
indirectCallSignature(const SignatureBuilder &build, uint64_t imm, bool hasResult) {
  if (imm > 0xFFFFu) {
    return SsaSignatureStatus::BadImmediate;
  }
  std::vector<SsaTypeMask> operands;
  operands.push_back(MaskPtr);
  for (uint64_t index = 0; index < imm; ++index) {
    operands.push_back(SsaMaskAnyValue);
  }
  return hasResult ? build.free(std::move(operands)) : build.none(std::move(operands));
}

SsaType simdVectorSsaType(SimdLaneType laneType) {
  return static_cast<SsaType>(simdLaneVectorValueType(laneType));
}

SsaType simdScalarSsaType(SimdLaneType laneType) {
  return static_cast<SsaType>(simdLaneScalarValueType(laneType));
}

} // namespace

SsaType ssaTypeOfHostKind(IrHostValueKind kind) {
  switch (kind) {
  case IrHostValueKind::Void:
    return SsaType::Void;
  case IrHostValueKind::I32:
    return SsaType::I32;
  case IrHostValueKind::I64:
    return SsaType::I64;
  case IrHostValueKind::U64:
  case IrHostValueKind::String:
    return SsaType::U64;
  case IrHostValueKind::F32:
    return SsaType::F32;
  case IrHostValueKind::F64:
    return SsaType::F64;
  case IrHostValueKind::Bool:
    return SsaType::Bool;
  case IrHostValueKind::U8:
    return SsaType::U8;
  case IrHostValueKind::Text:
  case IrHostValueKind::BytePointer:
    return SsaType::Ptr;
  }
  return SsaType::Void;
}

SsaSignatureStatus
ssaOpSignature(const SsaModule &module, IrOpcode op, uint64_t imm, SsaOpSignature &out) {
  out = {};
  const SignatureBuilder build{out};
  constexpr SsaTypeMask Int = SsaMaskIntLike;
  switch (op) {
  // The operand stack and control flow have no instruction form.
  case IrOpcode::Dup:
  case IrOpcode::Pop:
  case IrOpcode::Jump:
  case IrOpcode::JumpIfZero:
  case IrOpcode::ReturnVoid:
  case IrOpcode::ReturnI32:
  case IrOpcode::ReturnI64:
  case IrOpcode::ReturnF32:
  case IrOpcode::ReturnF64:
  case IrOpcode::Trap:
    return SsaSignatureStatus::NoInstructionForm;

  // Constants.
  case IrOpcode::PushI32:
    return build.fixed({}, SsaType::I32);
  case IrOpcode::PushI64:
    return build.fixed({}, SsaType::I64);
  case IrOpcode::PushF32:
    return build.fixed({}, SsaType::F32);
  case IrOpcode::PushF64:
    return build.fixed({}, SsaType::F64);
  case IrOpcode::PushArgc:
    return build.fixed({}, SsaType::I32);
  case IrOpcode::FunctionAddress:
    if (imm >= module.functions.size()) {
      return SsaSignatureStatus::BadImmediate;
    }
    return build.fixed({}, SsaType::Ptr);

  // Locals and memory.
  case IrOpcode::LoadLocal:
    return build.free({});
  case IrOpcode::StoreLocal:
    return build.none({SsaMaskAnyValue});
  case IrOpcode::AddressOfLocal:
  case IrOpcode::AddressOfLocalBytes:
    return build.fixed({}, SsaType::Ptr);
  case IrOpcode::LoadIndirect:
    return build.free({MaskPtr});
  case IrOpcode::StoreIndirect:
    return build.sameAs({MaskPtr, SsaMaskAnyValue}, 1);
  case IrOpcode::LoadWidth:
    if (imm == 0 || imm > IrForeignValueKindMax) {
      return SsaSignatureStatus::BadImmediate;
    }
    return build.fixed({MaskPtr}, ssaTypeOfForeignKind(static_cast<IrForeignValueKind>(imm)));
  case IrOpcode::StoreWidth:
    if (imm == 0 || imm > IrForeignValueKindMax) {
      return SsaSignatureStatus::BadImmediate;
    }
    return build.sameAs({MaskPtr, SsaMaskAnyValue}, 1);
  case IrOpcode::LoadU8:
    return build.fixed({MaskPtr}, SsaType::U8);
  case IrOpcode::StoreU8:
    return build.fixed({MaskPtr, Int}, SsaType::U8);
  case IrOpcode::HeapAlloc:
  case IrOpcode::HeapAllocBytes:
    return build.fixed({Int}, SsaType::Ptr);
  case IrOpcode::HeapFree:
    return build.none({MaskPtr});
  case IrOpcode::HeapRealloc:
    return build.fixed({MaskPtr, Int}, SsaType::Ptr);

  // 32-bit integer arithmetic.
  case IrOpcode::AddI32:
  case IrOpcode::SubI32:
  case IrOpcode::MulI32:
  case IrOpcode::DivI32:
  case IrOpcode::AndI32:
  case IrOpcode::OrI32:
  case IrOpcode::XorI32:
    return build.fixed({MaskI32, MaskI32}, SsaType::I32);
  case IrOpcode::NegI32:
    return build.fixed({MaskI32}, SsaType::I32);
  case IrOpcode::ShlI32:
  case IrOpcode::ShrI32:
    return build.fixed({MaskI32, Int}, SsaType::I32);
  case IrOpcode::SextI32:
    return build.fixed({Int}, SsaType::I32);
  case IrOpcode::ZextU8:
    return build.fixed({Int}, SsaType::U8);

  // 64-bit integer arithmetic.
  case IrOpcode::AddI64:
  case IrOpcode::SubI64:
  case IrOpcode::MulI64:
  case IrOpcode::DivI64:
  case IrOpcode::AndI64:
  case IrOpcode::OrI64:
  case IrOpcode::XorI64:
    return build.fixed({MaskI64, MaskI64}, SsaType::I64);
  case IrOpcode::NegI64:
    return build.fixed({MaskI64}, SsaType::I64);
  case IrOpcode::ShlI64:
  case IrOpcode::ShrI64:
    return build.fixed({MaskI64, Int}, SsaType::I64);
  case IrOpcode::DivU64:
    return build.fixed({MaskU64, MaskU64}, SsaType::U64);
  case IrOpcode::ShrU64:
    return build.fixed({MaskU64, Int}, SsaType::U64);

  // Floating-point arithmetic.
  case IrOpcode::AddF32:
  case IrOpcode::SubF32:
  case IrOpcode::MulF32:
  case IrOpcode::DivF32:
    return build.fixed({MaskF32, MaskF32}, SsaType::F32);
  case IrOpcode::NegF32:
    return build.fixed({MaskF32}, SsaType::F32);
  case IrOpcode::FmaF32:
    return build.fixed({MaskF32, MaskF32, MaskF32}, SsaType::F32);
  case IrOpcode::AddF64:
  case IrOpcode::SubF64:
  case IrOpcode::MulF64:
  case IrOpcode::DivF64:
    return build.fixed({MaskF64, MaskF64}, SsaType::F64);
  case IrOpcode::NegF64:
    return build.fixed({MaskF64}, SsaType::F64);
  case IrOpcode::FmaF64:
    return build.fixed({MaskF64, MaskF64, MaskF64}, SsaType::F64);

  // Comparisons.
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGeI32:
    return build.fixed({MaskI32, MaskI32}, SsaType::Bool);
  case IrOpcode::CmpEqI64:
  case IrOpcode::CmpNeI64:
  case IrOpcode::CmpLtI64:
  case IrOpcode::CmpLeI64:
  case IrOpcode::CmpGtI64:
  case IrOpcode::CmpGeI64:
    return build.fixed({MaskI64, MaskI64}, SsaType::Bool);
  case IrOpcode::CmpLtU64:
  case IrOpcode::CmpLeU64:
  case IrOpcode::CmpGtU64:
  case IrOpcode::CmpGeU64:
    return build.fixed({MaskU64, MaskU64}, SsaType::Bool);
  case IrOpcode::CmpEqF32:
  case IrOpcode::CmpNeF32:
  case IrOpcode::CmpLtF32:
  case IrOpcode::CmpLeF32:
  case IrOpcode::CmpGtF32:
  case IrOpcode::CmpGeF32:
    return build.fixed({MaskF32, MaskF32}, SsaType::Bool);
  case IrOpcode::CmpEqF64:
  case IrOpcode::CmpNeF64:
  case IrOpcode::CmpLtF64:
  case IrOpcode::CmpLeF64:
  case IrOpcode::CmpGtF64:
  case IrOpcode::CmpGeF64:
    return build.fixed({MaskF64, MaskF64}, SsaType::Bool);

  // Conversions.
  case IrOpcode::ConvertI32ToF32:
    return build.fixed({MaskI32}, SsaType::F32);
  case IrOpcode::ConvertI32ToF64:
    return build.fixed({MaskI32}, SsaType::F64);
  case IrOpcode::ConvertI64ToF32:
    return build.fixed({MaskI64}, SsaType::F32);
  case IrOpcode::ConvertI64ToF64:
    return build.fixed({MaskI64}, SsaType::F64);
  case IrOpcode::ConvertU64ToF32:
    return build.fixed({MaskU64}, SsaType::F32);
  case IrOpcode::ConvertU64ToF64:
    return build.fixed({MaskU64}, SsaType::F64);
  case IrOpcode::ConvertF32ToI32:
    return build.fixed({MaskF32}, SsaType::I32);
  case IrOpcode::ConvertF32ToI64:
    return build.fixed({MaskF32}, SsaType::I64);
  case IrOpcode::ConvertF32ToU64:
    return build.fixed({MaskF32}, SsaType::U64);
  case IrOpcode::ConvertF64ToI32:
    return build.fixed({MaskF64}, SsaType::I32);
  case IrOpcode::ConvertF64ToI64:
    return build.fixed({MaskF64}, SsaType::I64);
  case IrOpcode::ConvertF64ToU64:
    return build.fixed({MaskF64}, SsaType::U64);
  case IrOpcode::ConvertF32ToF64:
    return build.fixed({MaskF32}, SsaType::F64);
  case IrOpcode::ConvertF64ToF32:
    return build.fixed({MaskF64}, SsaType::F32);

  // Printing and files.
  case IrOpcode::PrintI32:
    return build.none({MaskI32});
  case IrOpcode::PrintI64:
    return build.none({MaskI64});
  case IrOpcode::PrintU64:
    return build.none({MaskU64});
  case IrOpcode::PrintString:
    return build.none({});
  case IrOpcode::PrintStringDynamic:
  case IrOpcode::PrintArgv:
  case IrOpcode::PrintArgvUnsafe:
    return build.none({Int});
  case IrOpcode::LoadStringByte:
    return build.fixed({Int}, SsaType::I32);
  case IrOpcode::LoadStringLength:
    return build.fixed({Int}, SsaType::I64);
  case IrOpcode::LoadStringByteDynamic:
    return build.fixed({Int, Int}, SsaType::I32);
  case IrOpcode::FileOpenRead:
  case IrOpcode::FileOpenWrite:
  case IrOpcode::FileOpenAppend:
    return build.fixed({}, SsaType::I64);
  case IrOpcode::FileOpenReadDynamic:
  case IrOpcode::FileOpenWriteDynamic:
  case IrOpcode::FileOpenAppendDynamic:
    return build.fixed({Int}, SsaType::I64);
  case IrOpcode::FileReadByte:
  case IrOpcode::FileClose:
  case IrOpcode::FileFlush:
  case IrOpcode::FileWriteString:
  case IrOpcode::FileWriteNewline:
    return build.fixed({Int}, SsaType::I32);
  case IrOpcode::FileWriteI32:
    return build.fixed({Int, MaskI32}, SsaType::I32);
  case IrOpcode::FileWriteI64:
    return build.fixed({Int, MaskI64}, SsaType::I32);
  case IrOpcode::FileWriteU64:
    return build.fixed({Int, MaskU64}, SsaType::I32);
  case IrOpcode::FileWriteStringDynamic:
  case IrOpcode::FileWriteByte:
    return build.fixed({Int, Int}, SsaType::I32);

  // Calls.
  case IrOpcode::Call:
    return callSignature(module, build, imm, true, SsaType::Void);
  case IrOpcode::CallVoid:
    return callSignature(module, build, imm, false, SsaType::Void);
  case IrOpcode::CallHost:
    return hostCallSignature(module, build, imm);
  case IrOpcode::CallForeign:
    return foreignCallSignature(module, build, imm);
  case IrOpcode::CallIndirect:
    return indirectCallSignature(build, imm, true);
  case IrOpcode::CallIndirectVoid:
    return indirectCallSignature(build, imm, false);

  // Tasks and synchronization.
  case IrOpcode::TaskSpawn:
    return callSignature(module, build, imm, true, SsaType::I64);
  case IrOpcode::TaskWait:
    return build.fixed({Int}, SsaType::I64);
  case IrOpcode::AtomicLoad:
    return build.fixed({MaskPtr}, atomicWidthType(imm));
  case IrOpcode::AtomicStore:
    return build.none({MaskPtr, Int});
  case IrOpcode::AtomicAdd:
  case IrOpcode::AtomicExchange:
    return build.fixed({MaskPtr, Int}, atomicWidthType(imm));
  case IrOpcode::AtomicCompareExchange:
    return build.fixed({MaskPtr, Int, Int}, SsaType::Bool);
  case IrOpcode::MutexLock:
  case IrOpcode::MutexUnlock:
  case IrOpcode::ConditionNotify:
    return build.none({MaskPtr});
  case IrOpcode::ConditionWait:
    return build.none({MaskPtr, MaskPtr});

  // Portable 128-bit SIMD operations.
  case IrOpcode::SimdSplat: {
    SimdLaneType laneType = SimdLaneType::F32x4;
    if (!unpackSimdLaneTypeImm(imm, laneType)) {
      return SsaSignatureStatus::BadImmediate;
    }
    return build.fixed({ssaMaskOf(simdScalarSsaType(laneType))}, simdVectorSsaType(laneType));
  }
  case IrOpcode::SimdExtractLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(imm, decoded)) {
      return SsaSignatureStatus::BadImmediate;
    }
    return build.fixed({ssaMaskOf(simdVectorSsaType(decoded.laneType))},
                       simdScalarSsaType(decoded.laneType));
  }
  case IrOpcode::SimdReplaceLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(imm, decoded)) {
      return SsaSignatureStatus::BadImmediate;
    }
    const SsaType vecType = simdVectorSsaType(decoded.laneType);
    return build.fixed({ssaMaskOf(vecType), ssaMaskOf(simdScalarSsaType(decoded.laneType))},
                       vecType);
  }
  case IrOpcode::SimdLoad: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(imm, decoded)) {
      return SsaSignatureStatus::BadImmediate;
    }
    return build.fixed({MaskPtr}, simdVectorSsaType(decoded.laneType));
  }
  case IrOpcode::SimdStore: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(imm, decoded)) {
      return SsaSignatureStatus::BadImmediate;
    }
    return build.none({MaskPtr, ssaMaskOf(simdVectorSsaType(decoded.laneType))});
  }
  case IrOpcode::SimdUnary: {
    SimdOpImm<SimdUnaryOp> decoded{};
    if (!unpackSimdUnaryImm(imm, decoded)) {
      return SsaSignatureStatus::BadImmediate;
    }
    const SsaType vecType = simdVectorSsaType(decoded.laneType);
    return build.fixed({ssaMaskOf(vecType)}, vecType);
  }
  case IrOpcode::SimdBinary: {
    SimdOpImm<SimdBinaryOp> decoded{};
    if (!unpackSimdBinaryImm(imm, decoded)) {
      return SsaSignatureStatus::BadImmediate;
    }
    const SsaType vecType = simdVectorSsaType(decoded.laneType);
    const SsaTypeMask mask = ssaMaskOf(vecType);
    return build.fixed({mask, mask}, vecType);
  }
  case IrOpcode::SimdTernary: {
    SimdOpImm<SimdTernaryOp> decoded{};
    if (!unpackSimdTernaryImm(imm, decoded)) {
      return SsaSignatureStatus::BadImmediate;
    }
    const SsaType vecType = simdVectorSsaType(decoded.laneType);
    const SsaTypeMask mask = ssaMaskOf(vecType);
    return build.fixed({mask, mask, mask}, vecType);
  }
  case IrOpcode::SimdCmp: {
    SimdOpImm<SimdCmpOp> decoded{};
    if (!unpackSimdCmpImm(imm, decoded)) {
      return SsaSignatureStatus::BadImmediate;
    }
    const SsaType vecType = simdVectorSsaType(decoded.laneType);
    const SsaTypeMask mask = ssaMaskOf(vecType);
    return build.fixed({mask, mask}, vecType);
  }
  case IrOpcode::SimdShuffle:
    return build.sameAs({SsaMaskSimd}, 0);
  case IrOpcode::SimdSelect: {
    SimdLaneType laneType = SimdLaneType::F32x4;
    if (!unpackSimdLaneTypeImm(imm, laneType)) {
      return SsaSignatureStatus::BadImmediate;
    }
    const SsaType vecType = simdVectorSsaType(laneType);
    const SsaTypeMask mask = ssaMaskOf(vecType);
    return build.fixed({mask, mask, mask}, vecType);
  }
  }
  return SsaSignatureStatus::NoInstructionForm;
}

} // namespace primec
