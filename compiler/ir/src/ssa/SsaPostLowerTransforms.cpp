#include "primec/ir/ssa/SsaPostLowerTransforms.h"

#include "primec/ir/IrOperandTable.h"
#include "primec/ir/ssa/SsaBuilder.h"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace primec {

namespace {

constexpr uint64_t RuntimeErrorExitCode = 3;
constexpr uint64_t PackedResultShiftDivisor = 4294967296ull;

bool carriesFunctionIndex(IrOpcode op) {
  return irOperandClass(op) == IrOperandClass::Function;
}

bool isAddressOpcode(IrOpcode op) {
  return op == IrOpcode::FunctionAddress;
}

bool isIndirectCallOpcode(IrOpcode op) {
  return op == IrOpcode::CallIndirect || op == IrOpcode::CallIndirectVoid;
}

bool isAddressOrIndirectCall(const SsaInstruction &instruction) {
  return instruction.kind == SsaInstructionKind::Op &&
         (isAddressOpcode(instruction.op) || isIndirectCallOpcode(instruction.op));
}

std::vector<uint64_t> addressTakenFunctions(const SsaModule &module) {
  std::vector<bool> taken(module.functions.size(), false);
  for (const SsaFunction &function : module.functions) {
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        if (instruction.kind == SsaInstructionKind::Op && isAddressOpcode(instruction.op) &&
            instruction.imm < taken.size()) {
          taken[static_cast<size_t>(instruction.imm)] = true;
        }
      }
    }
  }
  std::vector<uint64_t> out;
  for (size_t i = 0; i < taken.size(); ++i) {
    if (taken[i]) {
      out.push_back(static_cast<uint64_t>(i));
    }
  }
  return out;
}

// Re-synchronizes SsaValue::index for every instruction result in `block`.
void refreshBlockInstructionValueIndices(SsaFunction &function, SsaBlockId blockId) {
  SsaBlock &block = function.blocks[blockId];
  for (uint32_t i = 0; i < block.instructions.size(); ++i) {
    const SsaValueId result = block.instructions[i].result;
    if (result != SsaNoValue) {
      function.values[result].isBlockParam = false;
      function.values[result].block = blockId;
      function.values[result].index = i;
    }
  }
}

SsaValueId castIfNeeded(SsaFunction &function,
                        SsaBlockId blockId,
                        SsaValueId value,
                        SsaType targetType) {
  if (function.values[value].type == targetType) {
    return value;
  }
  return ssaAppendCast(function, blockId, value, targetType);
}

bool expandFunctionIndirectCalls(const SsaModule &module,
                                 const std::vector<uint64_t> &taken,
                                 SsaFunction &function,
                                 std::string &error) {
  const auto candidatesFor = [&](uint64_t parameterCount, bool wantsValue) {
    std::vector<uint64_t> out;
    for (const uint64_t index : taken) {
      const SsaFunction &candidate = module.functions[static_cast<size_t>(index)];
      if (candidate.parameterTypes.size() == parameterCount &&
          (!wantsValue || candidate.returnType != SsaType::Void)) {
        out.push_back(index);
      }
    }
    return out;
  };

  // Snapshot original block count; newly created dispatch/join blocks do not contain indirect
  // calls, and scanning by index handles split blocks naturally (each join block is appended and
  // processed on a later iteration so multiple indirect calls in the same original block expand).
  for (size_t blockIndex = 0; blockIndex < function.blocks.size(); ++blockIndex) {
    const SsaBlockId blockId = static_cast<SsaBlockId>(blockIndex);
    bool modifiedInstructions = false;

    for (size_t instIndex = 0; instIndex < function.blocks[blockId].instructions.size();
         ++instIndex) {
      const SsaInstruction &inst = function.blocks[blockId].instructions[instIndex];
      if (inst.kind != SsaInstructionKind::Op) {
        continue;
      }

      if (isAddressOpcode(inst.op)) {
        if (inst.imm >= module.functions.size()) {
          error = "internal error: FunctionAddress immediate out of range in SSA module";
          return false;
        }
        const uint64_t targetFunc = inst.imm;
        const uint32_t debugId = inst.debugId;
        const SsaValueId originalResult = inst.result;

        // Replace `FunctionAddress f` with:
        //   %tmp = PushI64 (f + 1)
        //   %originalResult = Cast %tmp -> Ptr
        SsaInstruction pushInst;
        pushInst.kind = SsaInstructionKind::Op;
        pushInst.op = IrOpcode::PushI64;
        pushInst.imm = targetFunc + 1;
        pushInst.debugId = debugId;
        pushInst.result = function.addValue(SsaType::I64, false, blockId, 0);

        SsaInstruction castInst;
        castInst.kind = SsaInstructionKind::Cast;
        castInst.debugId = debugId;
        castInst.operands = {pushInst.result};
        castInst.result = originalResult;

        auto &instructions = function.blocks[blockId].instructions;
        instructions[instIndex] = std::move(pushInst);
        instructions.insert(instructions.begin() + static_cast<std::ptrdiff_t>(instIndex + 1),
                            std::move(castInst));
        modifiedInstructions = true;
        ++instIndex;
        continue;
      }

      if (!isIndirectCallOpcode(inst.op)) {
        continue;
      }

      const uint64_t parameterCount = inst.imm;
      const bool hasResult = inst.op == IrOpcode::CallIndirect;
      const uint32_t debugId = inst.debugId;
      const SsaValueId originalResult = inst.result;
      if (inst.operands.size() != parameterCount + 1) {
        error = "internal error: indirect call operand count mismatch in SSA module";
        return false;
      }
      if (hasResult && originalResult == SsaNoValue) {
        error = "internal error: CallIndirect has no result value in SSA module";
        return false;
      }

      const SsaValueId addrValue = inst.operands[0];
      std::vector<SsaValueId> callArgs(inst.operands.begin() + 1, inst.operands.end());
      const SsaType targetResultType =
          hasResult ? function.values[originalResult].type : SsaType::Void;

      // Split the block: prefix stays in `blockId`, suffix moves to `joinBlock`.
      const SsaBlockId joinBlock = ssaAddBlock(function, {});
      {
        SsaBlock &cur = function.blocks[blockId];
        SsaBlock &join = function.blocks[joinBlock];
        join.instructions.assign(
            std::make_move_iterator(cur.instructions.begin() +
                                    static_cast<std::ptrdiff_t>(instIndex + 1)),
            std::make_move_iterator(cur.instructions.end()));
        cur.instructions.erase(cur.instructions.begin() + static_cast<std::ptrdiff_t>(instIndex),
                               cur.instructions.end());
        join.terminator = std::move(cur.terminator);
        cur.terminator = {};

        if (hasResult) {
          // Reuse `originalResult` as the join block parameter so all downstream uses stay valid.
          function.values[originalResult].type = targetResultType;
          function.values[originalResult].isBlockParam = true;
          function.values[originalResult].block = joinBlock;
          function.values[originalResult].index = 0;
          join.params.push_back(originalResult);
        }
      }
      refreshBlockInstructionValueIndices(function, blockId);
      refreshBlockInstructionValueIndices(function, joinBlock);

      // Build the dispatch chain from `blockId` to `joinBlock`.
      const std::vector<uint64_t> candidates = candidatesFor(parameterCount, hasResult);
      SsaBlockId curDispatch = blockId;
      SsaValueId addrI64 = SsaNoValue;
      if (!candidates.empty()) {
        addrI64 = castIfNeeded(function, curDispatch, addrValue, SsaType::I64);
      }

      for (const uint64_t candidateIndex : candidates) {
        const SsaFunction &callee = module.functions[static_cast<size_t>(candidateIndex)];
        const SsaBlockId callBlock = ssaAddBlock(function, {});
        const SsaBlockId nextBlock = ssaAddBlock(function, {});

        const SsaValueId expectedAddr =
            ssaAppend(function, curDispatch, IrOpcode::PushI64, candidateIndex + 1, {}, SsaType::I64, debugId);
        const SsaValueId matches = ssaAppend(
            function, curDispatch, IrOpcode::CmpEqI64, 0, {addrI64, expectedAddr}, SsaType::Bool, debugId);
        ssaSetCondBr(function,
                     curDispatch,
                     matches,
                     SsaBranchTarget{callBlock, {}},
                     SsaBranchTarget{nextBlock, {}});

        std::vector<SsaValueId> adaptedArgs;
        adaptedArgs.reserve(callArgs.size());
        for (size_t argIndex = 0; argIndex < callArgs.size(); ++argIndex) {
          adaptedArgs.push_back(
              castIfNeeded(function, callBlock, callArgs[argIndex], callee.parameterTypes[argIndex]));
        }

        if (hasResult) {
          SsaValueId callRes = ssaAppend(function,
                                         callBlock,
                                         IrOpcode::Call,
                                         candidateIndex,
                                         std::move(adaptedArgs),
                                         callee.returnType,
                                         debugId);
          callRes = castIfNeeded(function, callBlock, callRes, targetResultType);
          ssaSetBr(function, callBlock, SsaBranchTarget{joinBlock, {callRes}});
        } else {
          ssaAppend(function,
                    callBlock,
                    IrOpcode::CallVoid,
                    candidateIndex,
                    std::move(adaptedArgs),
                    SsaType::Void,
                    debugId);
          ssaSetBr(function, callBlock, SsaBranchTarget{joinBlock, {}});
        }

        curDispatch = nextBlock;
      }

      ssaSetTrap(function, curDispatch, RuntimeErrorExitCode);
      modifiedInstructions = false;
      break;
    }

    if (modifiedInstructions) {
      refreshBlockInstructionValueIndices(function, blockId);
    }
  }

  return true;
}

// Emits a decode diamond in `blockId` for an error code in `codeI64`:
// returns `codeI64` as `i32` when 1..255, otherwise returns `1i32`.
void emitExitWithErrorCode(SsaFunction &function, SsaBlockId blockId, SsaValueId codeI64) {
  const SsaValueId oneI64 = ssaAppend(function, blockId, IrOpcode::PushI64, 1, {}, SsaType::I64);
  const SsaValueId shifted =
      ssaAppend(function, blockId, IrOpcode::SubI64, 0, {codeI64, oneI64}, SsaType::I64);
  const SsaValueId shiftedU64 = castIfNeeded(function, blockId, shifted, SsaType::U64);
  const SsaValueId limitI64 =
      ssaAppend(function, blockId, IrOpcode::PushI64, 255, {}, SsaType::I64);
  const SsaValueId limitU64 = castIfNeeded(function, blockId, limitI64, SsaType::U64);
  const SsaValueId inRange =
      ssaAppend(function, blockId, IrOpcode::CmpLtU64, 0, {shiftedU64, limitU64}, SsaType::Bool);

  const SsaBlockId retCodeBlock = ssaAddBlock(function, {});
  const SsaBlockId retOneBlock = ssaAddBlock(function, {});
  ssaSetCondBr(function,
               blockId,
               inRange,
               SsaBranchTarget{retCodeBlock, {}},
               SsaBranchTarget{retOneBlock, {}});

  const SsaValueId codeI32 = castIfNeeded(function, retCodeBlock, codeI64, SsaType::I32);
  ssaSetRet(function, retCodeBlock, codeI32);

  const SsaValueId oneI32 =
      ssaAppend(function, retOneBlock, IrOpcode::PushI32, 1, {}, SsaType::I32);
  ssaSetRet(function, retOneBlock, oneI32);
}

void emitExitDecodeBlock(SsaFunction &function,
                         SsaBlockId decodeBlock,
                         SsaValueId retValue,
                         const SsaEntryResultShape &shape) {
  switch (shape.form) {
  case SsaEntryResultForm::PackedStatus: {
    const SsaValueId codeI64 = castIfNeeded(function, decodeBlock, retValue, SsaType::I64);
    const SsaValueId zeroI64 =
        ssaAppend(function, decodeBlock, IrOpcode::PushI64, 0, {}, SsaType::I64);
    const SsaValueId isOk =
        ssaAppend(function, decodeBlock, IrOpcode::CmpEqI64, 0, {codeI64, zeroI64}, SsaType::Bool);
    const SsaBlockId okBlock = ssaAddBlock(function, {});
    const SsaBlockId errBlock = ssaAddBlock(function, {});
    ssaSetCondBr(function,
                 decodeBlock,
                 isOk,
                 SsaBranchTarget{okBlock, {}},
                 SsaBranchTarget{errBlock, {}});

    const SsaValueId zeroI32 =
        ssaAppend(function, okBlock, IrOpcode::PushI32, 0, {}, SsaType::I32);
    ssaSetRet(function, okBlock, zeroI32);

    emitExitWithErrorCode(function, errBlock, codeI64);
    return;
  }
  case SsaEntryResultForm::PackedValue: {
    const SsaValueId valI64 = castIfNeeded(function, decodeBlock, retValue, SsaType::I64);
    const SsaValueId divisor = ssaAppend(
        function, decodeBlock, IrOpcode::PushI64, PackedResultShiftDivisor, {}, SsaType::I64);
    const SsaValueId errCode =
        ssaAppend(function, decodeBlock, IrOpcode::DivI64, 0, {valI64, divisor}, SsaType::I64);
    const SsaValueId zeroI64 =
        ssaAppend(function, decodeBlock, IrOpcode::PushI64, 0, {}, SsaType::I64);
    const SsaValueId isOk =
        ssaAppend(function, decodeBlock, IrOpcode::CmpEqI64, 0, {errCode, zeroI64}, SsaType::Bool);
    const SsaBlockId okBlock = ssaAddBlock(function, {});
    const SsaBlockId errBlock = ssaAddBlock(function, {});
    ssaSetCondBr(function,
                 decodeBlock,
                 isOk,
                 SsaBranchTarget{okBlock, {}},
                 SsaBranchTarget{errBlock, {}});

    if (shape.okPayloadIsInteger) {
      const SsaValueId okI32 = castIfNeeded(function, okBlock, valI64, SsaType::I32);
      ssaSetRet(function, okBlock, okI32);
    } else {
      const SsaValueId zeroI32 =
          ssaAppend(function, okBlock, IrOpcode::PushI32, 0, {}, SsaType::I32);
      ssaSetRet(function, okBlock, zeroI32);
    }

    emitExitWithErrorCode(function, errBlock, errCode);
    return;
  }
  case SsaEntryResultForm::StdlibSum: {
    const SsaValueId addrI64 = castIfNeeded(function, decodeBlock, retValue, SsaType::I64);
    const SsaValueId tagOffset =
        ssaAppend(function, decodeBlock, IrOpcode::PushI64, IrSlotBytes, {}, SsaType::I64);
    const SsaValueId tagAddrI64 =
        ssaAppend(function, decodeBlock, IrOpcode::AddI64, 0, {addrI64, tagOffset}, SsaType::I64);
    const SsaValueId tagAddrPtr = castIfNeeded(function, decodeBlock, tagAddrI64, SsaType::Ptr);
    const SsaValueId tag =
        ssaAppend(function, decodeBlock, IrOpcode::LoadIndirect, 0, {tagAddrPtr}, SsaType::I64);
    const SsaValueId errVariant = ssaAppend(
        function, decodeBlock, IrOpcode::PushI64, shape.errorVariantIndex, {}, SsaType::I64);
    const SsaValueId isErr =
        ssaAppend(function, decodeBlock, IrOpcode::CmpEqI64, 0, {tag, errVariant}, SsaType::Bool);
    const SsaBlockId errBlock = ssaAddBlock(function, {});
    const SsaBlockId okBlock = ssaAddBlock(function, {});
    ssaSetCondBr(function,
                 decodeBlock,
                 isErr,
                 SsaBranchTarget{errBlock, {}},
                 SsaBranchTarget{okBlock, {}});

    if (shape.errorPayloadIsInteger) {
      const SsaValueId payOffset = ssaAppend(
          function, errBlock, IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes, {}, SsaType::I64);
      const SsaValueId payAddrI64 =
          ssaAppend(function, errBlock, IrOpcode::AddI64, 0, {addrI64, payOffset}, SsaType::I64);
      const SsaValueId payAddrPtr = castIfNeeded(function, errBlock, payAddrI64, SsaType::Ptr);
      const SsaValueId errCode =
          ssaAppend(function, errBlock, IrOpcode::LoadIndirect, 0, {payAddrPtr}, SsaType::I64);
      emitExitWithErrorCode(function, errBlock, errCode);
    } else {
      const SsaValueId oneI32 =
          ssaAppend(function, errBlock, IrOpcode::PushI32, 1, {}, SsaType::I32);
      ssaSetRet(function, errBlock, oneI32);
    }

    if (shape.okPayloadIsInteger) {
      const SsaValueId payOffset = ssaAppend(
          function, okBlock, IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes, {}, SsaType::I64);
      const SsaValueId payAddrI64 =
          ssaAppend(function, okBlock, IrOpcode::AddI64, 0, {addrI64, payOffset}, SsaType::I64);
      const SsaValueId payAddrPtr = castIfNeeded(function, okBlock, payAddrI64, SsaType::Ptr);
      const SsaValueId okVal =
          ssaAppend(function, okBlock, IrOpcode::LoadIndirect, 0, {payAddrPtr}, SsaType::I32);
      ssaSetRet(function, okBlock, okVal);
    } else {
      const SsaValueId zeroI32 =
          ssaAppend(function, okBlock, IrOpcode::PushI32, 0, {}, SsaType::I32);
      ssaSetRet(function, okBlock, zeroI32);
    }
    return;
  }
  }
}

} // namespace

bool removeLibraryEntryStubSsa(SsaModule &module, std::string &error) {
  if (module.entryIndex < 0 || static_cast<size_t>(module.entryIndex) >= module.functions.size()) {
    error = "internal error: the library lowering produced no entry stub";
    return false;
  }
  const uint64_t removed = static_cast<uint64_t>(module.entryIndex);
  for (const SsaFunction &function : module.functions) {
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        if (instruction.kind == SsaInstructionKind::Op && carriesFunctionIndex(instruction.op) &&
            instruction.imm == removed) {
          error = "internal error: a library function calls the entry stub";
          return false;
        }
      }
    }
  }
  module.functions.erase(module.functions.begin() + static_cast<std::ptrdiff_t>(removed));
  for (SsaFunction &function : module.functions) {
    for (SsaBlock &block : function.blocks) {
      for (SsaInstruction &instruction : block.instructions) {
        if (instruction.kind == SsaInstructionKind::Op && carriesFunctionIndex(instruction.op) &&
            instruction.imm > removed) {
          instruction.imm -= 1;
        }
      }
    }
  }
  module.entryIndex = -1;
  return true;
}

bool ssaModuleHasIndirectCalls(const SsaModule &module) {
  for (const SsaFunction &function : module.functions) {
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        if (isAddressOrIndirectCall(instruction)) {
          return true;
        }
      }
    }
  }
  return false;
}

bool expandIndirectCallsSsa(SsaModule &module, std::string &error) {
  const std::vector<uint64_t> taken = addressTakenFunctions(module);
  for (SsaFunction &function : module.functions) {
    bool hasOpcode = false;
    for (const SsaBlock &block : function.blocks) {
      if (std::any_of(block.instructions.begin(),
                      block.instructions.end(),
                      isAddressOrIndirectCall)) {
        hasOpcode = true;
        break;
      }
    }
    if (hasOpcode && !expandFunctionIndirectCalls(module, taken, function, error)) {
      return false;
    }
  }
  return true;
}

void applyEntryResultExitCodeSsa(SsaFunction &entryFunction, const SsaEntryResultShape &shape) {
  std::vector<std::pair<SsaBlockId, SsaValueId>> returns;
  for (size_t blockIndex = 0; blockIndex < entryFunction.blocks.size(); ++blockIndex) {
    const SsaTerminator &terminator = entryFunction.blocks[blockIndex].terminator;
    if (terminator.kind != SsaTerminatorKind::Ret ||
        terminator.value >= entryFunction.values.size()) {
      continue;
    }
    const SsaType type = entryFunction.values[terminator.value].type;
    if (type == SsaType::I64 || type == SsaType::I32) {
      returns.emplace_back(static_cast<SsaBlockId>(blockIndex), terminator.value);
    }
  }
  if (returns.empty()) {
    return;
  }
  for (const auto &[blockId, retValue] : returns) {
    const SsaBlockId decodeBlock = ssaAddBlock(entryFunction, {});
    ssaSetBr(entryFunction, blockId, SsaBranchTarget{decodeBlock, {}});
    emitExitDecodeBlock(entryFunction, decodeBlock, retValue, shape);
  }
  entryFunction.returnType = SsaType::I32;
}

void applyEntryResultExitCodeStructuredSsa(SsaFunction &entryFunction,
                                           const SsaEntryResultShape &shape) {
  if (shape.form == SsaEntryResultForm::StdlibSum) {
    // A stdlib sum is read through its address, which a structured-only target cannot do.
    return;
  }
  applyEntryResultExitCodeSsa(entryFunction, shape);
}

} // namespace primec
