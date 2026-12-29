#include "core/IrLowererFunctionEmitter.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererHelpers.h"

#include <cstdlib>
#include <cstring>
#include <utility>

namespace primec::ir_lowerer {

OnErrorScope::OnErrorScope(std::optional<OnErrorHandler> &targetIn,
                           std::optional<OnErrorHandler> next)
    : target(targetIn), previous(targetIn) {
  target = std::move(next);
}

OnErrorScope::~OnErrorScope() {
  target = std::move(previous);
}

ResultReturnScope::ResultReturnScope(std::optional<ResultReturnInfo> &targetIn,
                                     std::optional<ResultReturnInfo> next)
    : target(targetIn), previous(targetIn) {
  target = std::move(next);
}

ResultReturnScope::~ResultReturnScope() {
  target = std::move(previous);
}

bool emitCompareToZero(std::vector<IrInstruction> &instructions,
                       LocalInfo::ValueKind kind,
                       bool equals,
                       std::string &error) {
  if (kind == LocalInfo::ValueKind::Int64 ||
      (kind == LocalInfo::ValueKind::UInt64 || kind == LocalInfo::ValueKind::UInt8)) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(equals ? IrOpcode::CmpEqI64 : IrOpcode::CmpNeI64, 0);
    return true;
  }
  if (kind == LocalInfo::ValueKind::Float64) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushF64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(equals ? IrOpcode::CmpEqF64 : IrOpcode::CmpNeF64, 0);
    return true;
  }
  if (kind == LocalInfo::ValueKind::Int32 ||
      kind == LocalInfo::ValueKind::Bool) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(equals ? IrOpcode::CmpEqI32 : IrOpcode::CmpNeI32, 0);
    return true;
  }
  if (kind == LocalInfo::ValueKind::Float32) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushF32, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(equals ? IrOpcode::CmpEqF32 : IrOpcode::CmpNeF32, 0);
    return true;
  }
  error = "boolean conversion requires numeric operand";
  return false;
}

bool emitFloatLiteral(std::vector<IrInstruction> &instructions,
                      const HirExprView &expr,
                      std::string &error) {
  char *end = nullptr;
  const char *text = expr.floatValue().c_str();
  double value = std::strtod(text, &end);
  if (end == text || (end && *end != '\0')) {
    error = "invalid float literal";
    return false;
  }
  if (expr.floatWidth == 64) {
    uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushF64, bits);
    return true;
  }
  float f32 = static_cast<float>(value);
  uint32_t bits = 0;
  std::memcpy(&bits, &f32, sizeof(bits));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushF32, static_cast<uint64_t>(bits));
  return true;
}

bool emitReturnForDefinition(std::vector<IrInstruction> &instructions,
                             const std::string &defPath,
                             const ReturnInfo &returnInfo,
                             std::string &error) {
  if (returnInfo.returnsVoid) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::ReturnVoid, 0);
    return true;
  }
  if (returnInfo.returnsArray ||
      returnInfo.kind == LocalInfo::ValueKind::Int64 ||
      (returnInfo.kind == LocalInfo::ValueKind::UInt64 || returnInfo.kind == LocalInfo::ValueKind::UInt8) ||
      returnInfo.kind == LocalInfo::ValueKind::String) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::ReturnI64, 0);
    return true;
  }
  if (returnInfo.kind == LocalInfo::ValueKind::Int32 ||
      returnInfo.kind == LocalInfo::ValueKind::Bool) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::ReturnI32, 0);
    return true;
  }
  if (returnInfo.kind == LocalInfo::ValueKind::Float32) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::ReturnF32, 0);
    return true;
  }
  if (returnInfo.kind == LocalInfo::ValueKind::Float64) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::ReturnF64, 0);
    return true;
  }
  error = "native backend does not support return type on " + defPath;
  return false;
}

UnaryPassthroughCallResult
tryEmitUnaryPassthroughCall(const HirExprView &expr,
                            const char *callName,
                            const std::function<bool(const HirExprView &)> &emitExpr,
                            std::string &error) {
  if (!isSimpleCallName(expr, callName)) {
    return UnaryPassthroughCallResult::NotMatched;
  }
  if (expr.args().size() != 1) {
    error = std::string(callName) + " requires exactly one argument";
    return UnaryPassthroughCallResult::Error;
  }
  if (!emitExpr(expr.args().front())) {
    return UnaryPassthroughCallResult::Error;
  }
  return UnaryPassthroughCallResult::Emitted;
}

} // namespace primec::ir_lowerer
