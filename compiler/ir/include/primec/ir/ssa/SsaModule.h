#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"

namespace primec {

// Typed SSA/CFG form of an IrModule.
//
// PSIR is a stack bytecode: a value is an anonymous slot on an operand stack, jumps are instruction indices, and no
// instruction says what type its operands have beyond its own name. SsaModule names every value, gives it one type, and
// moves control flow into basic blocks with block parameters (the SSA join: a branch passes its arguments, the target
// block receives them as parameters, so there is no phi node and no stack depth to reconstruct).
//
// The instruction set is the PSIR opcode set in value form: an SsaInstruction is an IrOpcode, the opcode's immediate
// and the SSA values it reads, so a pass or a backend that knows PSIR knows the operations. What disappears is the
// operand stack (Dup, Pop), the jumps and the returns (they are terminators), and what appears is `Cast`, an explicit
// bit-preserving reinterpretation of a 64-bit slot. Locals stay memory: LoadLocal, StoreLocal and AddressOfLocal are
// instructions with a slot immediate, and promoting a local to a value is a pass over this form, not part of it.
//
// The format is described by the signature table (SsaOpSignature.h), checked by the verifier (SsaVerifier.h), printed by
// SsaPrinter.h and converted from and to PSIR by SsaFromPsir.h and SsaToPsir.h.

// The type of an SSA value. A PSIR slot holds 64 bits; the type says how the instruction that reads it interprets them.
// Void is the type of nothing: an instruction without a result, and the return type of a function that returns nothing.
enum class SsaType : uint8_t {
  Void = 0,
  I32,
  I64,
  U64,
  U8,
  F32,
  F64,
  Bool,
  Ptr,
  F32x4,
  I32x4,
  I16x8,
  U8x16,
};

constexpr uint8_t SsaTypeCount = static_cast<uint8_t>(SsaType::U8x16) + 1;

// `i32`, `i64`, `u64`, `u8`, `f32`, `f64`, `bool`, `ptr`, `f32x4`, `i32x4`, `i16x8`, `u8x16`, or `void`.
const char *ssaTypeName(SsaType type);

using SsaValueId = uint32_t;
using SsaBlockId = uint32_t;
constexpr SsaValueId SsaNoValue = 0xFFFFFFFFu;
constexpr SsaBlockId SsaNoBlock = 0xFFFFFFFFu;

// Where a value is defined. `index` is the parameter position for a block parameter and the instruction position for an
// instruction result. The table is part of the function so a pass finds a value's type and definition without a scan;
// the verifier checks that it agrees with the blocks.
struct SsaValue {
  SsaType type = SsaType::I64;
  bool isBlockParam = false;
  SsaBlockId block = 0;
  uint32_t index = 0;
};

enum class SsaInstructionKind : uint8_t {
  // `op`, `imm` and the operands are those of an IrOpcode, see SsaOpSignature.h.
  Op = 0,
  // One operand; the result keeps the 64-bit slot of the operand and reads it as the result type. No value changes,
  // which makes it free in every backend; it is the place a PSIR slot that holds one type is used as another.
  Cast,
};

struct SsaInstruction {
  SsaInstructionKind kind = SsaInstructionKind::Op;
  IrOpcode op = IrOpcode::PushI32;
  uint64_t imm = 0;
  uint32_t debugId = 0;
  bool isStringLiteral = false;
  std::vector<SsaValueId> operands;
  // SsaNoValue for an instruction without a result.
  SsaValueId result = SsaNoValue;
};

enum class SsaTerminatorKind : uint8_t {
  // A block under construction; the verifier rejects it.
  None = 0,
  // Branch to `onTrue`.
  Br,
  // Branch to `onTrue` when `value` is not zero and to `onFalse` otherwise.
  CondBr,
  // Return `value`, which has the function's return type.
  Ret,
  // Return from a function whose return type is void.
  RetVoid,
  // End the whole program with exit code `imm`.
  Trap,
  // Control runs off the end of the function: the VM faults with a missing return. PSIR has jumps to the function end
  // and code that does not end in a return; this keeps them as they are.
  End,
};

struct SsaBranchTarget {
  SsaBlockId block = SsaNoBlock;
  std::vector<SsaValueId> args;
};

struct SsaTerminator {
  SsaTerminatorKind kind = SsaTerminatorKind::None;
  SsaValueId value = SsaNoValue;
  SsaBranchTarget onTrue;
  SsaBranchTarget onFalse;
  uint64_t imm = 0;
  uint32_t debugId = 0;
};

struct SsaBlock {
  std::vector<SsaValueId> params;
  std::vector<SsaInstruction> instructions;
  SsaTerminator terminator;
};

struct SsaFunction {
  std::string name;
  IrExecutionMetadata metadata;
  std::vector<IrLocalDebugSlot> localDebugSlots;
  // The types of the parameters; the entry block (blocks[0]) has one parameter of each, in order.
  std::vector<SsaType> parameterTypes;
  // Void, I32, I64, F32 or F64: the return types PSIR has.
  SsaType returnType = SsaType::Void;
  bool isImport = false;
  std::string importLibrary;
  std::vector<SsaValue> values;
  std::vector<SsaBlock> blocks;
  // True when the PSIR the function came from had unreachable instructions that were not converted, so the block
  // order no longer shows what followed what in the source layout.
  bool droppedUnreachableCode = false;
  // Optional in-memory shader descriptor info copied from IrFunction.
  IrShaderInfo shaderInfo;
  // Optional in-memory compute kernel / dispatch metadata copied from IrFunction.
  IrComputeInfo computeInfo;
  IrComputeDispatchInfo computeDispatchInfo;

  // Appends a value of `type` defined as parameter `index` of `block` or as the result of instruction `index`, and
  // returns its id.
  SsaValueId addValue(SsaType type, bool isBlockParam, SsaBlockId block, uint32_t index);
};

struct SsaModule {
  uint32_t schemaVersion = IrSchemaVersion;
  std::vector<SsaFunction> functions;
  int32_t entryIndex = -1;
  std::vector<std::string> stringTable;
  std::vector<IrStructLayout> structLayouts;
  std::vector<IrInstructionSourceMapEntry> instructionSourceMap;
  std::vector<IrHostImport> hostImports;
  std::vector<IrForeignImport> foreignImports;
  bool stringPushesMarked = true;
};

// The successor blocks of `block` in terminator order (the true target first), without duplicates removed: a CondBr
// with two edges to one block lists it twice.
std::vector<SsaBlockId> ssaSuccessors(const SsaBlock &block);

// True for a trivial non-string constant push (`PushI32`, `PushI64`, `PushF32`, `PushF64` without
// `isStringLiteral`). Excludes `PushArgc` and string literals.
bool ssaIsTrivialConstant(const SsaInstruction &instruction);

} // namespace primec
