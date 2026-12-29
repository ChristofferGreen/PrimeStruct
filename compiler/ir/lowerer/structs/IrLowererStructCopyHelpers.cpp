#include "core/IrLowererFunctionEmitter.h"
#include "flow/IrLowererFlowHelpers.h"

namespace primec::ir_lowerer {

bool emitStructCopyFromPtrs(std::vector<IrInstruction> &instructions,
                            int32_t destPtrLocal,
                            int32_t srcPtrLocal,
                            int32_t slotCount,
                            const Int32ProviderFn &allocTempLocal) {
  if (slotCount <= 0) {
    return true;
  }
  const auto emitSlots = [&](int32_t destLocal, int32_t srcLocal, int32_t count) {
    for (int32_t i = 0; i < count; ++i) {
      const uint64_t offsetBytes = static_cast<uint64_t>(i) * IrSlotBytes;
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destLocal));
      if (offsetBytes != 0) {
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, offsetBytes);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      }
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcLocal));
      if (offsetBytes != 0) {
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, offsetBytes);
        IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      }
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    }
  };
  if (allocTempLocal == nullptr || slotCount < StructCopyLoopMinSlots) {
    emitSlots(destPtrLocal, srcPtrLocal, slotCount);
    return true;
  }
  // A loop over whole chunks of slots through advancing copies of the two pointers, then the remainder.
  const int32_t chunkCount = slotCount / StructCopyLoopUnrollSlots;
  const int32_t destCursor = allocTempLocal();
  const int32_t srcCursor = allocTempLocal();
  const int32_t endCursor = allocTempLocal();
  const uint64_t chunkBytes = static_cast<uint64_t>(StructCopyLoopUnrollSlots) * IrSlotBytes;
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destPtrLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destCursor));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcPtrLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcCursor));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destPtrLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::PushI64, static_cast<uint64_t>(chunkCount) * chunkBytes);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(endCursor));
  const size_t loopStart = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destCursor));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(endCursor));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpNeI64, 0);
  const size_t exitJump = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
  emitSlots(destCursor, srcCursor, StructCopyLoopUnrollSlots);
  for (const int32_t cursor : {destCursor, srcCursor}) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(cursor));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, chunkBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(cursor));
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, static_cast<uint64_t>(loopStart));
  patchJumpToHere(instructions, exitJump);
  emitSlots(destCursor, srcCursor, slotCount - chunkCount * StructCopyLoopUnrollSlots);
  return true;
}

bool emitStructCopySlots(std::vector<IrInstruction> &instructions,
                         int32_t destBaseLocal,
                         int32_t srcPtrLocal,
                         int32_t slotCount,
                         const std::function<int32_t()> &allocTempLocal) {
  const int32_t destPtrLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(destBaseLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
  return emitStructCopyFromPtrs(instructions, destPtrLocal, srcPtrLocal, slotCount, allocTempLocal);
}

} // namespace primec::ir_lowerer
