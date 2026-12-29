#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererLowerInlineCallContextSetupStep.h"

#include "collections/IrLowererReturnedArray.h"

namespace primec::ir_lowerer {

bool runLowerInlineCallContextSetupStep(const LowerInlineCallContextSetupStepInput &input,
                                        LowerInlineCallContextSetupStepOutput &output,
                                        std::string &errorOut) {
  if (input.function == nullptr) {
    errorOut = "native backend missing inline-call context-setup step dependency: function";
    return false;
  }
  if (input.returnInfo == nullptr) {
    errorOut = "native backend missing inline-call context-setup step dependency: returnInfo";
    return false;
  }
  if (!input.returnInfo->returnsVoid && !input.allocTempLocal) {
    errorOut = "native backend missing inline-call context-setup step dependency: allocTempLocal";
    return false;
  }

  output.returnsVoid = input.returnInfo->returnsVoid;
  output.returnsArray = input.returnInfo->returnsArray;
  output.returnKind = input.returnInfo->kind;
  output.returnLocal = -1;

  if (!output.returnsVoid) {
    output.returnLocal = input.allocTempLocal();
    IrOpcode zeroOp = IrOpcode::PushI64;
    if (output.returnsArray || output.returnKind == LocalInfo::ValueKind::Int64 ||
        (output.returnKind == LocalInfo::ValueKind::UInt64 || output.returnKind == LocalInfo::ValueKind::UInt8) || output.returnKind == LocalInfo::ValueKind::String) {
      zeroOp = IrOpcode::PushI64;
    } else if (output.returnKind == LocalInfo::ValueKind::Int32 || output.returnKind == LocalInfo::ValueKind::Bool) {
      zeroOp = IrOpcode::PushI32;
    } else if (output.returnKind == LocalInfo::ValueKind::Float64) {
      zeroOp = IrOpcode::PushF64;
    } else if (output.returnKind == LocalInfo::ValueKind::Float32) {
      zeroOp = IrOpcode::PushF32;
    }
    IrLowererFunctionEmitter(input.function->instructions).emit(zeroOp, 0);
    IrLowererFunctionEmitter(input.function->instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(output.returnLocal));
    if (output.returnsArray && input.allocateOwnedResultFlag) {
      output.ownedResultFlagLocal =
          emitReturnedArrayFlagInit(input.function->instructions, input.allocTempLocal);
    }
  }
  return true;
}

} // namespace primec::ir_lowerer
