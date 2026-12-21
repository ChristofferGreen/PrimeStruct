#include "WasmEmitterInternal.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace primec {

namespace {

constexpr uint8_t WasmValueTypeI32 = 0x7f;

constexpr uint8_t WasmOpUnreachable = 0x00;
constexpr uint8_t WasmOpIf = 0x04;
constexpr uint8_t WasmOpElse = 0x05;
constexpr uint8_t WasmOpEnd = 0x0b;
constexpr uint8_t WasmOpCall = 0x10;
constexpr uint8_t WasmOpReturn = 0x0f;
constexpr uint8_t WasmOpDrop = 0x1a;
constexpr uint8_t WasmOpLocalGet = 0x20;
constexpr uint8_t WasmOpLocalSet = 0x21;
constexpr uint8_t WasmOpI32Load = 0x28;
constexpr uint8_t WasmOpI32Const = 0x41;
constexpr uint8_t WasmOpI64Const = 0x42;
constexpr uint8_t WasmOpI64And = 0x83;
// Bitwise opcodes: and, or, xor, shl, shr_s and shr_u of i32 (0x71 to 0x76) and of i64 (0x83 to 0x88).
constexpr uint8_t WasmOpI32And = 0x71;
constexpr uint8_t WasmOpI32Or = 0x72;
constexpr uint8_t WasmOpI32Xor = 0x73;
constexpr uint8_t WasmOpI32Shl = 0x74;
constexpr uint8_t WasmOpI32ShrS = 0x75;
constexpr uint8_t WasmOpI64Or = 0x84;
constexpr uint8_t WasmOpI64Xor = 0x85;
constexpr uint8_t WasmOpI64Shl = 0x86;
constexpr uint8_t WasmOpI64ShrS = 0x87;
constexpr uint8_t WasmOpI64ShrU = 0x88;
constexpr uint8_t WasmOpI32Eqz = 0x45;
constexpr uint8_t WasmOpI32Eq = 0x46;
constexpr uint8_t WasmOpI32Ne = 0x47;
constexpr uint8_t WasmOpI32LtS = 0x48;
constexpr uint8_t WasmOpI32GtS = 0x4a;
constexpr uint8_t WasmOpI32LeS = 0x4c;
constexpr uint8_t WasmOpI32GeS = 0x4e;
constexpr uint8_t WasmOpI64Eq = 0x51;
constexpr uint8_t WasmOpI64Ne = 0x52;
constexpr uint8_t WasmOpI64LtS = 0x53;
constexpr uint8_t WasmOpI64LtU = 0x54;
constexpr uint8_t WasmOpI64GtS = 0x55;
constexpr uint8_t WasmOpI64GtU = 0x56;
constexpr uint8_t WasmOpI64LeS = 0x57;
constexpr uint8_t WasmOpI64LeU = 0x58;
constexpr uint8_t WasmOpI64GeS = 0x59;
constexpr uint8_t WasmOpI64GeU = 0x5a;
constexpr uint8_t WasmOpI32Add = 0x6a;
constexpr uint8_t WasmOpI32Sub = 0x6b;
constexpr uint8_t WasmOpI32Mul = 0x6c;
constexpr uint8_t WasmOpI32DivS = 0x6d;
constexpr uint8_t WasmOpI64Add = 0x7c;
constexpr uint8_t WasmOpI64Sub = 0x7d;
constexpr uint8_t WasmOpI64Mul = 0x7e;
constexpr uint8_t WasmOpI64DivS = 0x7f;
constexpr uint8_t WasmOpI64DivU = 0x80;
constexpr uint8_t WasmOpF32Const = 0x43;
constexpr uint8_t WasmOpF64Const = 0x44;
constexpr uint8_t WasmOpF32Eq = 0x5b;
constexpr uint8_t WasmOpF32Ne = 0x5c;
constexpr uint8_t WasmOpF32Lt = 0x5d;
constexpr uint8_t WasmOpF32Gt = 0x5e;
constexpr uint8_t WasmOpF32Le = 0x5f;
constexpr uint8_t WasmOpF32Ge = 0x60;
constexpr uint8_t WasmOpF64Eq = 0x61;
constexpr uint8_t WasmOpF64Ne = 0x62;
constexpr uint8_t WasmOpF64Lt = 0x63;
constexpr uint8_t WasmOpF64Gt = 0x64;
constexpr uint8_t WasmOpF64Le = 0x65;
constexpr uint8_t WasmOpF64Ge = 0x66;
constexpr uint8_t WasmOpF32Add = 0x92;
constexpr uint8_t WasmOpF32Sub = 0x93;
constexpr uint8_t WasmOpF32Mul = 0x94;
constexpr uint8_t WasmOpF32Div = 0x95;
constexpr uint8_t WasmOpF32Neg = 0x8c;
constexpr uint8_t WasmOpF64Add = 0xa0;
constexpr uint8_t WasmOpF64Sub = 0xa1;
constexpr uint8_t WasmOpF64Mul = 0xa2;
constexpr uint8_t WasmOpF64Div = 0xa3;
constexpr uint8_t WasmOpF64Neg = 0x9a;
// Float to integer conversions are the saturating truncations (prefix 0xfc, the non-trapping float-to-int feature of
// WebAssembly 2.0): they truncate toward zero, saturate at the target's limits and map NaN to 0, which is the
// conversion rule of every backend (docs/spec/type-system.md, Numeric Conversions). The trapping `trunc` opcodes
// would trap on NaN and out of range values.
constexpr uint8_t WasmOpMiscPrefix = 0xfc;
constexpr uint8_t WasmTruncSatI32F32S = 0x00;
constexpr uint8_t WasmTruncSatI32F64S = 0x02;
constexpr uint8_t WasmTruncSatI64F32S = 0x04;
constexpr uint8_t WasmTruncSatI64F32U = 0x05;
constexpr uint8_t WasmTruncSatI64F64S = 0x06;
constexpr uint8_t WasmTruncSatI64F64U = 0x07;
constexpr uint8_t WasmOpF32ConvertI32S = 0xb2;
constexpr uint8_t WasmOpF32ConvertI64S = 0xb4;
constexpr uint8_t WasmOpF32ConvertI64U = 0xb5;
constexpr uint8_t WasmOpF32DemoteF64 = 0xb6;
constexpr uint8_t WasmOpF64ConvertI32S = 0xb7;
constexpr uint8_t WasmOpF64ConvertI64S = 0xb9;
constexpr uint8_t WasmOpF64ConvertI64U = 0xba;
constexpr uint8_t WasmOpF64PromoteF32 = 0xbb;

void emitI32LoadAtAddress(uint32_t address, std::vector<uint8_t> &out) {
  out.push_back(WasmOpI32Const);
  appendS32Leb(static_cast<int32_t>(address), out);
  out.push_back(WasmOpI32Load);
  appendI32MemArg(0, out);
}

bool emitSimpleInstructionImpl(const IrInstruction &inst,
                               const WasmLocalLayout &localLayout,
                               const std::vector<WasmFunctionType> &functionTypes,
                               const WasmRuntimeContext &runtime,
                               std::vector<uint8_t> &out,
                               std::string &error,
                               const std::string &functionName) {
  switch (inst.op) {
    case IrOpcode::PushI32:
      out.push_back(WasmOpI32Const);
      appendS32Leb(static_cast<int32_t>(inst.imm), out);
      return true;
    case IrOpcode::PushI64:
      out.push_back(WasmOpI64Const);
      appendS64Leb(static_cast<int64_t>(inst.imm), out);
      return true;
    case IrOpcode::PushF32:
      out.push_back(WasmOpF32Const);
      appendFixedU32Le(static_cast<uint32_t>(inst.imm & 0xffffffffu), out);
      return true;
    case IrOpcode::PushF64:
      out.push_back(WasmOpF64Const);
      appendFixedU64Le(inst.imm, out);
      return true;
    case IrOpcode::LoadLocal:
      if (inst.imm >= localLayout.irLocalCount) {
        error = "wasm emitter local index out of range in function: " + functionName;
        return false;
      }
      out.push_back(WasmOpLocalGet);
      appendU32Leb(static_cast<uint32_t>(inst.imm), out);
      return true;
    case IrOpcode::StoreLocal:
      if (inst.imm >= localLayout.irLocalCount) {
        error = "wasm emitter local index out of range in function: " + functionName;
        return false;
      }
      out.push_back(WasmOpLocalSet);
      appendU32Leb(static_cast<uint32_t>(inst.imm), out);
      return true;
    case IrOpcode::Dup:
      error = "wasm emitter internal error: dup reached the untyped emitter";
      return false;
    case IrOpcode::Pop:
      out.push_back(WasmOpDrop);
      return true;
    case IrOpcode::AddI32:
      out.push_back(WasmOpI32Add);
      return true;
    case IrOpcode::SubI32:
      out.push_back(WasmOpI32Sub);
      return true;
    case IrOpcode::MulI32:
      out.push_back(WasmOpI32Mul);
      return true;
    case IrOpcode::DivI32:
      if (runtime.hasDivisionHelper[0]) {
        out.push_back(WasmOpCall);
        appendU32Leb(runtime.divisionHelperFunction[0], out);
        return true;
      }
      out.push_back(WasmOpI32DivS);
      return true;
    case IrOpcode::NegI32:
      out.push_back(WasmOpI32Const);
      appendS32Leb(-1, out);
      out.push_back(WasmOpI32Mul);
      return true;
    case IrOpcode::ConvertI64ToI32:
      // i32 values already wrap in wasm; nothing to emit.
      return true;
    case IrOpcode::ConvertI64ToU8:
      out.push_back(WasmOpI64Const);
      appendS64Leb(0xff, out);
      out.push_back(WasmOpI64And);
      return true;
    case IrOpcode::AddI64:
      out.push_back(WasmOpI64Add);
      return true;
    case IrOpcode::SubI64:
      out.push_back(WasmOpI64Sub);
      return true;
    case IrOpcode::MulI64:
      out.push_back(WasmOpI64Mul);
      return true;
    case IrOpcode::DivI64:
      if (runtime.hasDivisionHelper[1]) {
        out.push_back(WasmOpCall);
        appendU32Leb(runtime.divisionHelperFunction[1], out);
        return true;
      }
      out.push_back(WasmOpI64DivS);
      return true;
    case IrOpcode::DivU64:
      if (runtime.hasDivisionHelper[2]) {
        out.push_back(WasmOpCall);
        appendU32Leb(runtime.divisionHelperFunction[2], out);
        return true;
      }
      out.push_back(WasmOpI64DivU);
      return true;
    case IrOpcode::NegI64:
      out.push_back(WasmOpI64Const);
      appendS64Leb(-1, out);
      out.push_back(WasmOpI64Mul);
      return true;
    // wasm masks a shift count modulo the width, as the IR defines it.
    case IrOpcode::AndI32:
      out.push_back(WasmOpI32And);
      return true;
    case IrOpcode::OrI32:
      out.push_back(WasmOpI32Or);
      return true;
    case IrOpcode::XorI32:
      out.push_back(WasmOpI32Xor);
      return true;
    case IrOpcode::ShlI32:
      out.push_back(WasmOpI32Shl);
      return true;
    case IrOpcode::ShrI32:
      out.push_back(WasmOpI32ShrS);
      return true;
    case IrOpcode::AndI64:
      out.push_back(WasmOpI64And);
      return true;
    case IrOpcode::OrI64:
      out.push_back(WasmOpI64Or);
      return true;
    case IrOpcode::XorI64:
      out.push_back(WasmOpI64Xor);
      return true;
    case IrOpcode::ShlI64:
      out.push_back(WasmOpI64Shl);
      return true;
    case IrOpcode::ShrI64:
      out.push_back(WasmOpI64ShrS);
      return true;
    case IrOpcode::ShrU64:
      out.push_back(WasmOpI64ShrU);
      return true;
    case IrOpcode::CmpEqI32:
      out.push_back(WasmOpI32Eq);
      return true;
    case IrOpcode::CmpNeI32:
      out.push_back(WasmOpI32Ne);
      return true;
    case IrOpcode::CmpLtI32:
      out.push_back(WasmOpI32LtS);
      return true;
    case IrOpcode::CmpLeI32:
      out.push_back(WasmOpI32LeS);
      return true;
    case IrOpcode::CmpGtI32:
      out.push_back(WasmOpI32GtS);
      return true;
    case IrOpcode::CmpGeI32:
      out.push_back(WasmOpI32GeS);
      return true;
    case IrOpcode::CmpEqI64:
      out.push_back(WasmOpI64Eq);
      return true;
    case IrOpcode::CmpNeI64:
      out.push_back(WasmOpI64Ne);
      return true;
    case IrOpcode::CmpLtI64:
      out.push_back(WasmOpI64LtS);
      return true;
    case IrOpcode::CmpLeI64:
      out.push_back(WasmOpI64LeS);
      return true;
    case IrOpcode::CmpGtI64:
      out.push_back(WasmOpI64GtS);
      return true;
    case IrOpcode::CmpGeI64:
      out.push_back(WasmOpI64GeS);
      return true;
    case IrOpcode::CmpLtU64:
      out.push_back(WasmOpI64LtU);
      return true;
    case IrOpcode::CmpLeU64:
      out.push_back(WasmOpI64LeU);
      return true;
    case IrOpcode::CmpGtU64:
      out.push_back(WasmOpI64GtU);
      return true;
    case IrOpcode::CmpGeU64:
      out.push_back(WasmOpI64GeU);
      return true;
    case IrOpcode::AddF32:
      out.push_back(WasmOpF32Add);
      return true;
    case IrOpcode::SubF32:
      out.push_back(WasmOpF32Sub);
      return true;
    case IrOpcode::MulF32:
      out.push_back(WasmOpF32Mul);
      return true;
    case IrOpcode::DivF32:
      out.push_back(WasmOpF32Div);
      return true;
    case IrOpcode::NegF32:
      out.push_back(WasmOpF32Neg);
      return true;
    case IrOpcode::AddF64:
      out.push_back(WasmOpF64Add);
      return true;
    case IrOpcode::SubF64:
      out.push_back(WasmOpF64Sub);
      return true;
    case IrOpcode::MulF64:
      out.push_back(WasmOpF64Mul);
      return true;
    case IrOpcode::DivF64:
      out.push_back(WasmOpF64Div);
      return true;
    case IrOpcode::NegF64:
      out.push_back(WasmOpF64Neg);
      return true;
    case IrOpcode::FmaF32:
    case IrOpcode::FmaF64: {
      // WebAssembly has no fused multiply-add: a helper function of the module computes it with one rounding
      // (docs/spec/vm-design.md, Fused multiply-add).
      const bool isF64 = inst.op == IrOpcode::FmaF64;
      if (!(isF64 ? runtime.hasFma64 : runtime.hasFma32)) {
        error = "wasm emitter internal error: missing fma helper function";
        return false;
      }
      out.push_back(WasmOpCall);
      appendU32Leb(isF64 ? runtime.fma64Function : runtime.fma32Function, out);
      return true;
    }
    case IrOpcode::CmpEqF32:
      out.push_back(WasmOpF32Eq);
      return true;
    case IrOpcode::CmpNeF32:
      out.push_back(WasmOpF32Ne);
      return true;
    case IrOpcode::CmpLtF32:
      out.push_back(WasmOpF32Lt);
      return true;
    case IrOpcode::CmpLeF32:
      out.push_back(WasmOpF32Le);
      return true;
    case IrOpcode::CmpGtF32:
      out.push_back(WasmOpF32Gt);
      return true;
    case IrOpcode::CmpGeF32:
      out.push_back(WasmOpF32Ge);
      return true;
    case IrOpcode::CmpEqF64:
      out.push_back(WasmOpF64Eq);
      return true;
    case IrOpcode::CmpNeF64:
      out.push_back(WasmOpF64Ne);
      return true;
    case IrOpcode::CmpLtF64:
      out.push_back(WasmOpF64Lt);
      return true;
    case IrOpcode::CmpLeF64:
      out.push_back(WasmOpF64Le);
      return true;
    case IrOpcode::CmpGtF64:
      out.push_back(WasmOpF64Gt);
      return true;
    case IrOpcode::CmpGeF64:
      out.push_back(WasmOpF64Ge);
      return true;
    case IrOpcode::ConvertI32ToF32:
      out.push_back(WasmOpF32ConvertI32S);
      return true;
    case IrOpcode::ConvertI32ToF64:
      out.push_back(WasmOpF64ConvertI32S);
      return true;
    case IrOpcode::ConvertI64ToF32:
      out.push_back(WasmOpF32ConvertI64S);
      return true;
    case IrOpcode::ConvertI64ToF64:
      out.push_back(WasmOpF64ConvertI64S);
      return true;
    case IrOpcode::ConvertU64ToF32:
      out.push_back(WasmOpF32ConvertI64U);
      return true;
    case IrOpcode::ConvertU64ToF64:
      out.push_back(WasmOpF64ConvertI64U);
      return true;
    case IrOpcode::ConvertF32ToI32:
      out.push_back(WasmOpMiscPrefix);
      out.push_back(WasmTruncSatI32F32S);
      return true;
    case IrOpcode::ConvertF64ToI32:
      out.push_back(WasmOpMiscPrefix);
      out.push_back(WasmTruncSatI32F64S);
      return true;
    case IrOpcode::ConvertF32ToI64:
      out.push_back(WasmOpMiscPrefix);
      out.push_back(WasmTruncSatI64F32S);
      return true;
    case IrOpcode::ConvertF32ToU64:
      out.push_back(WasmOpMiscPrefix);
      out.push_back(WasmTruncSatI64F32U);
      return true;
    case IrOpcode::ConvertF64ToI64:
      out.push_back(WasmOpMiscPrefix);
      out.push_back(WasmTruncSatI64F64S);
      return true;
    case IrOpcode::ConvertF64ToU64:
      out.push_back(WasmOpMiscPrefix);
      out.push_back(WasmTruncSatI64F64U);
      return true;
    case IrOpcode::ConvertF32ToF64:
      out.push_back(WasmOpF64PromoteF32);
      return true;
    case IrOpcode::ConvertF64ToF32:
      out.push_back(WasmOpF32DemoteF64);
      return true;
    case IrOpcode::PushArgc:
      if (!runtime.enabled || !runtime.hasArgvOps) {
        error = "wasm emitter missing argv runtime support in function: " + functionName;
        return false;
      }
      out.push_back(WasmOpI32Const);
      appendS32Leb(static_cast<int32_t>(runtime.argcAddr), out);
      out.push_back(WasmOpI32Const);
      appendS32Leb(static_cast<int32_t>(runtime.argvBufSizeAddr), out);
      out.push_back(WasmOpCall);
      appendU32Leb(runtime.argsSizesGetImportIndex, out);
      out.push_back(WasmOpI32Eqz);
      out.push_back(WasmOpIf);
      out.push_back(WasmValueTypeI32);
      emitI32LoadAtAddress(runtime.argcAddr, out);
      out.push_back(WasmOpElse);
      out.push_back(WasmOpI32Const);
      appendS32Leb(0, out);
      out.push_back(WasmOpEnd);
      return true;
    case IrOpcode::PrintI32:
    case IrOpcode::PrintI64:
    case IrOpcode::PrintU64:
    case IrOpcode::PrintString:
    case IrOpcode::PrintStringDynamic:
    case IrOpcode::PrintArgv:
    case IrOpcode::PrintArgvUnsafe:
    case IrOpcode::FileOpenRead:
    case IrOpcode::FileOpenWrite:
    case IrOpcode::FileOpenAppend:
    case IrOpcode::FileOpenReadDynamic:
    case IrOpcode::FileOpenWriteDynamic:
    case IrOpcode::FileOpenAppendDynamic:
    case IrOpcode::FileClose:
    case IrOpcode::FileReadByte:
    case IrOpcode::FileFlush:
    case IrOpcode::FileWriteString:
    case IrOpcode::FileWriteStringDynamic:
    case IrOpcode::FileWriteByte:
    case IrOpcode::FileWriteNewline:
    case IrOpcode::FileWriteI32:
    case IrOpcode::FileWriteI64:
    case IrOpcode::FileWriteU64:
      return emitIoInstruction(inst, localLayout, runtime, out, error, functionName);
    case IrOpcode::Call:
    case IrOpcode::CallVoid: {
      if (inst.imm >= functionTypes.size()) {
        error = "wasm emitter invalid call target in function: " + functionName;
        return false;
      }
      out.push_back(WasmOpCall);
      appendU32Leb(runtime.functionIndexOffset + static_cast<uint32_t>(inst.imm), out);
      if (inst.op == IrOpcode::CallVoid && !functionTypes[static_cast<size_t>(inst.imm)].results.empty()) {
        out.push_back(WasmOpDrop);
      }
      if (localLayout.addressed && runtime.hasHeap) {
        // The callee may have moved the shadow stack to make room for its frame.
        emitWasmFramePointerReload(localLayout, runtime, out);
      }
      return true;
    }
    case IrOpcode::Trap:
      if (runtime.hasProcExit) {
        out.push_back(WasmOpI32Const);
        appendS32Leb(static_cast<int32_t>(inst.imm), out);
        out.push_back(WasmOpCall);
        appendU32Leb(runtime.procExitImportIndex, out);
      }
      out.push_back(WasmOpUnreachable);
      return true;
    case IrOpcode::ReturnI32:
    case IrOpcode::ReturnI64:
    case IrOpcode::ReturnF32:
    case IrOpcode::ReturnF64:
    case IrOpcode::ReturnVoid:
      if (localLayout.addressed) {
        // The frame's slots go back to the shadow stack; the result stays below.
        emitWasmFrameEpilogue(localLayout, out);
      }
      out.push_back(WasmOpReturn);
      return true;
    case IrOpcode::Jump:
    case IrOpcode::JumpIfZero:
      error = "wasm emitter internal error: control flow opcode escaped structured lowering";
      return false;
    default:
      error = "wasm emitter unsupported opcode in function " + functionName + ": " + std::to_string(static_cast<uint32_t>(inst.op));
      return false;
  }
}

} // namespace

bool emitSimpleInstruction(const IrInstruction &inst,
                           const WasmLocalLayout &localLayout,
                           const std::vector<WasmFunctionType> &functionTypes,
                           const WasmRuntimeContext &runtime,
                           std::vector<uint8_t> &out,
                           std::string &error,
                           const std::string &functionName) {
  return emitSimpleInstructionImpl(inst, localLayout, functionTypes, runtime, out, error, functionName);
}

} // namespace primec
